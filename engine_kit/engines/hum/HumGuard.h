// HEM CounterWave plugins (not in the app) - is this steady low tone hum, or a bass note? Used live by Hum Null and by Render.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Hum starts with the recording, never stops and never moves in level. A bass note is struck, fades, rests or stops.
// The guard follows the first six lines of one mains family over the last 20 s, 0.1 s at a time, and turns every line
// so that a steady tone stands still. Around that point a played note moves IN LEVEL ONLY, or drops out again and
// again. Other notes close by move it in level and in phase alike, so they are not mistaken for it. One short dropout
// (a cable, an edit) is forgiven. What is not clearly hum is left alone. No allocation after prepare().
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace hem::hum {

class HumGuard {
public:
    enum class Verdict { Listening, Hum, Played };
    static constexpr int kLines = 6;

    void prepare(double fs) {
        fs_ = fs;
        blockLen_ = std::max(1, static_cast<int>(std::lround(fs * kBlockSec)));
        ring_.assign(static_cast<std::size_t>(kLines * kBlocks), {});
        s_.assign(kBlocks, {});
        proj_.assign(kBlocks, 0.0f);
        sorted_.assign(kBlocks, 0.0f);
        reset();
    }
    // How long a tone must have been unbroken and level before it counts as hum (10 s, less for a short recording).
    void setProof(double seconds) noexcept { proofSec_ = seconds; }
    // More unrest than this around the tone hides a note's gaps: not sure, left alone.
    void setCovered(double unrest) noexcept { covered_ = unrest; }
    // Hum goes on after a dropout in the phase it would have had; a new note starts where it likes. An edit in the hum
    // jumps too, so this proves nothing by itself: Render, which sees the whole song, looks at how many there are and where.
    // lastJump: seconds since the recording began, -1 = none seen so far. Live, a dropout starts the proof over; here not.
    void setWholeSong(bool on) noexcept { wholeSong_ = on; }
    double lastJump(int h) const noexcept { return line_[static_cast<std::size_t>(h - 1)].jump; }
    void reset() noexcept {
        phase_ = energy_ = 0.0;
        n_ = eval_ = 0;
        blocks_ = 0;
        heard_ = false;
        sum_.fill({});
        line_.fill({});
    }
    void setBase(double hz) noexcept {
        if (hz == hz_) return;
        hz_ = hz;
        reset();
    }
    Verdict line(int h) const noexcept { return line_[static_cast<std::size_t>(h - 1)].verdict; }
    // May harmonic h be taken out? One line must have proved to be hum, and no played note may own this one.
    bool allows(int h) const noexcept {
        bool hum = false;
        for (int j = 1; j <= kLines; ++j) {
            hum |= line(j) == Verdict::Hum;
            if (h % j == 0 && line(j) == Verdict::Played) return false;
        }
        return hum;
    }
    bool played() const noexcept {
        for (int j = 1; j <= kLines; ++j)
            if (line(j) == Verdict::Played) return true;
        return false;
    }
    // One sample. Real part = left, imaginary part = right: two sides in opposite polarity do not cancel.
    // rangeHz: how far the hum may lie from the nominal frequency.
    void push(std::complex<double> x, double rangeHz) noexcept {
        phase_ += 2.0 * std::numbers::pi * hz_ / fs_;
        if (phase_ > 2.0 * std::numbers::pi) phase_ -= 2.0 * std::numbers::pi;
        const std::complex<double> q(std::cos(phase_), -std::sin(phase_));
        std::complex<double> w = q;
        for (auto& s : sum_) {
            s += std::complex<double>(x.real() * w.real() - x.imag() * w.imag(), x.real() * w.imag() + x.imag() * w.real());
            w = {w.real() * q.real() - w.imag() * q.imag(), w.real() * q.imag() + w.imag() * q.real()};
        }
        energy_ += x.real() * x.real() + x.imag() * x.imag();
        if (++n_ < blockLen_) return;
        n_ = 0;
        heard_ = heard_ || energy_ > blockLen_ * 1e-8; // before that the recording has not started
        energy_ = 0.0;
        if (heard_) {
            for (int h = 0; h < kLines; ++h)
                ring_[static_cast<std::size_t>(h * kBlocks + blocks_ % kBlocks)] = std::complex<float>(sum_[static_cast<std::size_t>(h)] * (2.0 / blockLen_));
            ++blocks_;
            for (int h = 0; h < kLines; ++h) dropped(h);
            if (blocks_ % 8 == 0) { // one line every 0.2 s
                judge(eval_, rangeHz);
                eval_ = (eval_ + 1) % kLines;
            }
        }
        sum_.fill({});
    }

private:
    static constexpr double kBlockSec = 0.025;
    static constexpr int kBlocks = 800; // 20 s
    static constexpr double kRememberSec = 120.0; // a line that was played stays music this long after the last sign of it
    struct Line {
        Verdict verdict = Verdict::Listening;
        std::int64_t playedAt = 0;
        double level = 0.0;
        double jump = -1.0;
        bool clear = false; // the music around it is quiet enough to see a dropout at once
    };
    std::complex<double> block(int h, std::int64_t i) const noexcept { return ring_[static_cast<std::size_t>(h * kBlocks + i % kBlocks)]; }
    // The tone just vanished: stop taking it out at once, or its mirror image would sound in the gap.
    void dropped(int h) noexcept {
        auto& l = line_[static_cast<std::size_t>(h)];
        if (l.verdict != Verdict::Hum || !l.clear || blocks_ < 4) return;
        const auto z = block(h, blocks_ - 1) + block(h, blocks_ - 2);
        if (std::abs(z) < l.level) l.verdict = Verdict::Listening; // half the usual level
    }
    // Where the phase jumps, -1 = nowhere. Compared are 0.2 s before and 0.2 s after every moment, 0.3 s apart.
    // Leaves sorted_ changed.
    int jumpAt(int m, double level) noexcept {
        double largest = 0.0;
        int used = 0, where = -1;
        for (int k = 20; k + 8 <= m; ++k) {
            std::complex<double> before = 0.0, after = 0.0;
            for (int q = 0; q < 8; ++q) {
                before += s_[static_cast<std::size_t>(k - 20 + q)];
                after += s_[static_cast<std::size_t>(k + q)];
            }
            if (std::min(std::abs(before), std::abs(after)) < 8.0 * 0.6 * level) continue;
            const double turn = std::abs(std::arg(after * std::conj(before)));
            sorted_[static_cast<std::size_t>(used++)] = static_cast<float>(turn);
            if (turn > largest) {
                largest = turn;
                where = k - 6;
            }
        }
        if (used < 60) return -1;
        const auto mid = sorted_.begin() + used / 2;
        std::nth_element(sorted_.begin(), mid, sorted_.begin() + used);
        if (largest <= 0.6 || largest <= 8.0 * static_cast<double>(*mid)) return -1;
        // Music close by turns the tone for a moment. After a real jump it stays turned: 1.5 s before against 1.5 s after.
        std::complex<double> before = 0.0, after = 0.0;
        const int from = std::max(0, where - 66), to = std::min(m, where + 66);
        if (where - 6 - from < 20 || to - where - 6 < 20) return -1;
        for (int q = from; q < where - 6; ++q) before += s_[static_cast<std::size_t>(q)];
        for (int q = where + 6; q < to; ++q) after += s_[static_cast<std::size_t>(q)];
        return std::abs(std::arg(after * std::conj(before))) > 0.5 ? where : -1;
    }
    void judge(int h, double rangeHz) noexcept {
        auto& l = line_[static_cast<std::size_t>(h)];
        const int m = static_cast<int>(std::min<std::int64_t>(blocks_, kBlocks)) - 3;
        if (m < 40) return;
        const std::int64_t first = blocks_ - (m + 3);
        for (int k = 0; k < m; ++k) // 0.1 s with soft edges
            s_[static_cast<std::size_t>(k)] = (block(h, first + k) + 2.0 * block(h, first + k + 1) + 2.0 * block(h, first + k + 2) + block(h, first + k + 3)) / 6.0;
        std::complex<double> turn = 0.0;
        for (int k = 8; k < m; ++k) turn += s_[static_cast<std::size_t>(k)] * std::conj(s_[static_cast<std::size_t>(k - 8)]);
        const double limit = 2.0 * std::numbers::pi * rangeHz * (h + 1) * kBlockSec;
        const auto back = std::polar(1.0, -std::clamp(std::arg(turn) / 8.0, -limit, limit));
        std::complex<double> w = 1.0, mean = 0.0;
        for (int k = 0; k < m; ++k) {
            s_[static_cast<std::size_t>(k)] *= w;
            mean += s_[static_cast<std::size_t>(k)];
            w *= back;
        }
        const double size = std::abs(mean);
        if (size < 1e-6 * m) { // nothing there
            if (l.verdict == Verdict::Hum) l.verdict = Verdict::Listening;
            return;
        }
        const auto dir = std::conj(mean) / size;
        for (int k = 0; k < m; ++k)
            sorted_[static_cast<std::size_t>(k)] = proj_[static_cast<std::size_t>(k)] = static_cast<float>((s_[static_cast<std::size_t>(k)] * dir).real());
        const auto at = sorted_.begin() + m * 7 / 10;
        std::nth_element(sorted_.begin(), at, sorted_.begin() + m);
        const double level = std::max(1e-9, static_cast<double>(*at)); // the usual level, also of a note that rests half the time
        // The gaps, and how much the tone moves outside them: in level only (a note) or in phase as well (other music).
        int gaps = 0, longest = 0, gapTo = 0;
        const auto gapAt = [&](int k) { // length of the gap that starts here
            int run = 0;
            while (k + run < m && proj_[static_cast<std::size_t>(k + run)] < 0.6 * level) ++run;
            return run;
        };
        for (int k = 0; k < m; ++k)
            if (const int run = gapAt(k); run > 0) {
                ++gaps;
                longest = std::max(longest, run);
                k += run;
                gapTo = k;
            }
        struct Spread {
            double mid = 0.0, inLevel = 0.0, inPhase = 0.0;
            int used = 0;
            void add(std::complex<double> d) noexcept {
                mid += d.real();
                inLevel += d.real() * d.real();
                inPhase += d.imag() * d.imag();
                ++used;
            }
            void finish() noexcept {
                if (used == 0) return;
                mid /= used;
                inLevel = inLevel / used - mid * mid;
                inPhase /= used;
            }
        } all, outside;
        for (int k = 0; k < m; ++k) all.add(s_[static_cast<std::size_t>(k)] * dir / level);
        for (int k = 0, from = 0; k <= m; ++k) // everything at least 0.075 s away from a gap
            if (const int run = k < m ? gapAt(k) : 1; run > 0) {
                for (int q = from; q < (k < m ? k - 3 : m); ++q) outside.add(s_[static_cast<std::size_t>(q)] * dir / level);
                k += run;
                from = k + 3;
            }
        all.finish();
        outside.finish();
        const double rest = std::max(outside.inLevel + outside.inPhase, 2.0 * all.inPhase); // a gap leaves the phase alone
        const bool oneGap = gaps == 1 && longest <= 28; // forgiven
        const bool ignoreGap = oneGap && wholeSong_;
        int unbrokenFrom = oneGap && !ignoreGap ? gapTo : 0;
        int sure = 0; // gaps far deeper than anything the music around does to the tone
        bool rests = false, turned = false;
        for (int k = 0; k < m && outside.used >= 20; ++k)
            if (const int run = gapAt(k); run > 0) {
                double deep = 0.0;
                for (int q = 0; q < run; ++q) deep = std::max(deep, 1.0 - proj_[static_cast<std::size_t>(k + q)] / level);
                double there = 0.0; // the tone itself, whatever its phase
                for (int q = 0; q < run; ++q) there += std::abs(s_[static_cast<std::size_t>(k + q)]);
                if (run > 28 && there > 0.6 * level * run) { // still there, but turned round: a cut, not a rest
                    turned = true;
                    unbrokenFrom = std::max(unbrokenFrom, k > 8 ? k : k + run); // the cut is where that part begins or ends
                    k += run;
                    continue;
                }
                sure += deep * deep > 36.0 * rest;
                if (!ignoreGap && deep * deep > (run >= 6 ? 16.0 : 36.0) * rest) unbrokenFrom = k + run; // a long gap needs less proof
                rests |= run > 28 && deep * deep > 16.0 * rest; // 0.7 s: no cable does that
                k += run;
            }
        if (wholeSong_)
            if (const int k = jumpAt(m, level); k >= 0) l.jump = static_cast<double>(first + k) * kBlockSec;
        const Spread& now = oneGap ? outside : all;
        const double inLevel = now.inLevel, inPhase = now.inPhase, both = inLevel + inPhase;
        l.level = level;
        l.clear = both < 0.03;
        const bool moves = !turned && both < 1.0 && inLevel - inPhase > 0.008 + (0.5 + 50.0 / m) * both; // a short look proves less
        if (moves || rests || sure >= 2) {
            l.verdict = Verdict::Played;
            l.playedAt = blocks_;
            return;
        }
        if (l.verdict == Verdict::Played && static_cast<double>(blocks_ - l.playedAt) * kBlockSec < kRememberSec) return;
        const double unbroken = (m - unbrokenFrom) * kBlockSec;
        l.verdict = both < covered_ && unbroken >= proofSec_ - 0.1 ? Verdict::Hum : Verdict::Listening;
    }

    double proofSec_ = 10.0;
    double covered_ = 0.2;
    bool wholeSong_ = false;
    double fs_ = 48000.0, hz_ = 0.0, phase_ = 0.0, energy_ = 0.0;
    int blockLen_ = 1200, n_ = 0, eval_ = 0;
    std::int64_t blocks_ = 0;
    bool heard_ = false;
    std::array<std::complex<double>, kLines> sum_{};
    std::array<Line, kLines> line_{};
    std::vector<std::complex<float>> ring_;
    std::vector<std::complex<double>> s_;
    std::vector<float> proj_, sorted_;
};

} // namespace hem::hum
