// HEM Elite Rack - dynamic EQ core shared by Dynamic EQ 6-Band and Dynamic EQ 8. Written from scratch for the rack.
//
// Each band is an EQ band (bell / shelf / notch, eqshared/EqDesign.h) whose gain moves with the level found in its own
// frequency range:
//   detector   a band-pass at the band's FREQ and Q (on the input, or on the side-chain key), stereo-linked (louder
//              side), PEAK (instant attack, 10 ms fall) or RMS (10 ms mean square, a sine reads as its peak)
//   computer   over = level - THRESHOLD; amount = (1 - 1/RATIO) x over with a quadratic soft KNEE (cut up to 30 dB,
//              lift up to 6 dB)
//              DOWNWARD: the band cuts by `amount` (tames a harsh or boomy spot only while it pokes out)
//              UPWARD:   the band boosts by `amount` (brings a range forward only while it is playing)
//   ballistics the dynamic gain glides with ATTACK while it grows and RELEASE while it shrinks
//   gain       band gain = static GAIN (EQ on) + dynamic gain (DYN on), limited to -30 .. +18 dB; the band's filter is
//              redesigned every 16 samples while it moves (states kept: no clicks)
// SOLO: the soloed bands' ranges alone are heard (band-pass listen) to find the spot.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EqDesign.h"
#include "dsp/Util.h"

#include <array>
#include <cmath>

namespace hem::eqs {

struct DynBand {
    int shape = kBell;
    double f = 1000.0, g = 0.0, q = 1.0;
    bool on = true, solo = false;
    double thr = 0.0, ratio = 2.0;
    bool upward = false;
};

enum Detect { kPeak = 0, kRms, kExtKey };

class DynEqCore {
public:
    static constexpr int kMax = 8;
    static constexpr double kMaxLift = 6.0; // UPWARD lifts at most this much (a loud range must not run away)
    std::array<DynBand, kMax> band{};
    int bands = 6;
    double attackMs = 1.0, releaseMs = 100.0, kneeDb = 0.0;
    int detect = kPeak;
    bool dynOn = true, eqOn = true;

    void prepare(double fs) {
        fs_ = fs;
        configure();
        for (int b = 0; b < kMax; ++b) dirty_[static_cast<std::size_t>(b)] = true;
        reset();
    }
    void reset() {
        for (auto& c : chain_) c.reset();
        for (auto& d : det_)
            for (auto& q : d) q.reset();
        for (auto& d : listen_)
            for (auto& q : d) q.reset();
        env_.fill(0.0);
        dyn_.fill(0.0);
        lvl_.fill(-120.0);
        designed_.fill(1e9);
        count_ = 0;
    }
    // ballistics / detector constants (call after changing attackMs / releaseMs / detect)
    void configure() {
        aC_ = hem::dsp::coefFor(attackMs, fs_);
        rC_ = hem::dsp::coefFor(releaseMs, fs_);
        fall_ = std::exp(-1.0 / (0.010 * fs_));
        msC_ = hem::dsp::coefFor(10.0, fs_);
    }
    // band b's FREQ / Q / shape / on changed: redesign its detector and filter
    void touch(int b) { dirty_[static_cast<std::size_t>(b)] = true; }

    double dynDb(int b) const { return dyn_[static_cast<std::size_t>(b)]; }
    double levelDb(int b) const { return lvl_[static_cast<std::size_t>(b)]; }
    bool anySolo() const {
        for (int b = 0; b < bands; ++b)
            if (band[static_cast<std::size_t>(b)].solo && band[static_cast<std::size_t>(b)].on) return true;
        return false;
    }

    // static gain curve: dB of change for a level `over` dB above the threshold (>= 0)
    double amount(double over, double ratio) const {
        const double slope = 1.0 - 1.0 / std::max(1.0, ratio);
        const double k = std::max(0.0, kneeDb);
        if (k <= 0.0) return over > 0.0 ? slope * over : 0.0;
        if (over <= -k / 2) return 0.0;
        if (over >= k / 2) return slope * over;
        return slope * (over + k / 2) * (over + k / 2) / (2.0 * k);
    }

    // one stereo frame in place (r ignored when channels == 1); kl / kr = side-chain key (used when detect == kExtKey)
    inline void tick(double& l, double& r, int channels, double kl, double kr) {
        if ((count_++ & 15) == 0) refresh();
        const bool solo = anySolo();
        double sl = 0.0, sr = 0.0;
        for (int b = 0; b < bands; ++b) {
            const std::size_t i = static_cast<std::size_t>(b);
            const DynBand& d = band[i];
            if (!d.on) continue;
            if (dynOn) {
                const double xl = detect == kExtKey ? kl : l, xr = detect == kExtKey ? kr : r;
                const double a = std::max(std::fabs(det_[0][i].tick(xl)), channels > 1 ? std::fabs(det_[1][i].tick(xr)) : 0.0);
                double lv;
                if (detect == kRms) {
                    env_[i] += (a * a - env_[i]) * msC_;
                    lv = 10.0 * std::log10(std::max(2.0 * env_[i], 1e-18));
                } else {
                    env_[i] = a > env_[i] ? a : env_[i] * fall_;
                    lv = 20.0 * std::log10(std::max(env_[i], 1e-9));
                }
                lvl_[i] = lv;
                const double amt = amount(lv - d.thr, d.ratio);
                const double target = d.upward ? std::min(amt, kMaxLift) : std::max(-amt, -30.0);
                const double cur = dyn_[i];
                dyn_[i] += (target - cur) * (std::fabs(target) > std::fabs(cur) ? aC_ : rC_);
            } else {
                dyn_[i] = 0.0;
            }
            if (solo && d.solo) {
                sl += listen_[0][i].tick(l);
                if (channels > 1) sr += listen_[1][i].tick(r);
            }
        }
        if (solo) {
            l = sl;
            r = sr;
            return;
        }
        l = chain_[0].tick(l, bands);
        if (channels > 1) r = chain_[1].tick(r, bands);
    }

    // what band b does right now (static + dynamic), for meters / the curve
    double totalDb(int b) const {
        const DynBand& d = band[static_cast<std::size_t>(b)];
        return (eqOn ? d.g : 0.0) + (dynOn ? dyn_[static_cast<std::size_t>(b)] : 0.0);
    }

private:
    void refresh() {
        for (int b = 0; b < bands; ++b) {
            const std::size_t i = static_cast<std::size_t>(b);
            const DynBand& d = band[i];
            if (dirty_[i]) {
                const double w0 = 2.0 * std::numbers::pi * std::clamp(d.f, 5.0, fs_ * 0.49) / fs_;
                const auto bp = hem::dsp::matched(hem::dsp::proto::bandPass(std::clamp(d.q, 0.1, 40.0)), w0);
                for (int c = 0; c < 2; ++c) {
                    det_[static_cast<std::size_t>(c)][i].c = bp;
                    listen_[static_cast<std::size_t>(c)][i].c = bp;
                }
            }
            const double g = d.on ? std::clamp(totalDb(b), -30.0, 18.0) : 0.0;
            if (dirty_[i] || std::fabs(g - designed_[i]) > 0.02) {
                BandSpec s;
                s.shape = d.shape;
                s.f = d.f;
                s.g = g;
                s.q = d.q;
                s.on = d.on;
                const BandCoefs c = design(s, fs_);
                chain_[0].set(b, c);
                chain_[1].set(b, c);
                designed_[i] = g;
                dirty_[i] = false;
            }
        }
    }

    double fs_ = 48000.0;
    double aC_ = 1, rC_ = 1, fall_ = 0.99, msC_ = 0.01;
    std::array<BandChain<kMax>, 2> chain_{};
    std::array<std::array<hem::dsp::Biquad, kMax>, 2> det_{}, listen_{};
    std::array<double, kMax> env_{}, dyn_{}, lvl_{}, designed_{};
    std::array<bool, kMax> dirty_{};
    unsigned count_ = 0;
};

} // namespace hem::eqs
