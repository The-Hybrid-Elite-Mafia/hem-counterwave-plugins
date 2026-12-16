// HEM Elite Rack - small stereo effects shared by the voice plugins' FX racks. Written from scratch for the rack.
//   StereoChorus  two modulated taps per side (LFO 90 degrees apart between the sides)
//   EchoDelay     stereo delay, the repeats fed back through a low-pass (FILTER)
//   SmallFdn      8-line Hadamard feedback-delay-network reverb, RT60 per line, one-pole damping
// All memory is allocated in prepare(); tick() never allocates.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "dsp/Util.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace hem::fx {

class StereoChorus {
public:
    void prepare(double fs) { fs_ = fs; for (auto& b : buf_) b.prepare(static_cast<int>(0.06 * fs) + 4); }
    void reset() { for (auto& b : buf_) b.reset(); ph_ = 0.0; }
    // rate Hz, depth 0..1 (0.5 .. 6 ms swing around 12 ms)
    void tick(double& l, double& r, double rateHz, double depth) {
        constexpr double kPi = std::numbers::pi;
        buf_[0].push(static_cast<float>(l));
        buf_[1].push(static_cast<float>(r));
        ph_ += rateHz / fs_;
        if (ph_ >= 1.0) ph_ -= 1.0;
        const double base = 0.012 * fs_, sw = (0.0005 + 0.0055 * depth) * fs_, a = 2.0 * kPi * ph_;
        l = 0.5 * (buf_[0].tapf(base + sw * std::sin(a)) + buf_[0].tapf(base + sw * std::sin(a + kPi)));
        r = 0.5 * (buf_[1].tapf(base + sw * std::sin(a + 0.5 * kPi)) + buf_[1].tapf(base + sw * std::sin(a + 1.5 * kPi)));
    }
private:
    double fs_ = 48000.0, ph_ = 0.0;
    std::array<hem::dsp::Delay, 2> buf_{};
};

class EchoDelay {
public:
    void prepare(double fs, double maxSeconds) {
        fs_ = fs;
        for (auto& b : buf_) b.prepare(static_cast<int>(maxSeconds * fs) + 4);
        max_ = maxSeconds * fs;
    }
    void reset() { for (auto& b : buf_) b.reset(); lp_ = {}; }
    void setFilter(double hz) { c_ = 1.0 - std::exp(-2.0 * std::numbers::pi * std::min(hz, 0.45 * fs_) / fs_); }
    // returns the wet (the repeats only) in l / r
    void tick(double& l, double& r, double delaySamples, double feedback) {
        const double d = std::clamp(delaySamples, 1.0, max_);
        const double tl = buf_[0].tapf(d - 1.0), tr = buf_[1].tapf(d - 1.0);
        lp_[0] += (tl - lp_[0]) * c_;
        lp_[1] += (tr - lp_[1]) * c_;
        buf_[0].push(static_cast<float>(l + feedback * lp_[0]));
        buf_[1].push(static_cast<float>(r + feedback * lp_[1]));
        l = lp_[0];
        r = lp_[1];
    }
private:
    double fs_ = 48000.0, max_ = 1.0, c_ = 1.0;
    std::array<hem::dsp::Delay, 2> buf_{};
    std::array<double, 2> lp_{};
};

class SmallFdn {
public:
    static constexpr int kN = 8;
    void prepare(double fs) {
        fs_ = fs;
        constexpr int base[kN] = {1031, 1327, 1523, 1871, 2053, 2311, 2539, 2803};
        for (int k = 0; k < kN; ++k) {
            len_[static_cast<std::size_t>(k)] = std::max(16, static_cast<int>(std::lround(base[k] * fs / 48000.0)));
            line_[static_cast<std::size_t>(k)].prepare(len_[static_cast<std::size_t>(k)] + 2);
        }
        set(2.0, 8000.0);
    }
    void reset() { for (auto& l : line_) l.reset(); lp_ = {}; }
    void set(double rt60, double dampHz) {
        for (int k = 0; k < kN; ++k)
            g_[static_cast<std::size_t>(k)] = std::pow(10.0, -3.0 * len_[static_cast<std::size_t>(k)] / (std::max(0.05, rt60) * fs_));
        c_ = 1.0 - std::exp(-2.0 * std::numbers::pi * std::min(dampHz, 0.45 * fs_) / fs_);
    }
    // stereo in -> wet stereo out (l / r replaced)
    void tick(double& l, double& r) {
        const double x = 0.5 * (l + r);
        double o[kN], h[kN];
        for (int k = 0; k < kN; ++k) {
            const std::size_t s = static_cast<std::size_t>(k);
            lp_[s] += (line_[s].tap(len_[s] - 1) - lp_[s]) * c_;
            o[k] = h[k] = lp_[s] * g_[s];
        }
        for (int s = 1; s < kN; s <<= 1)
            for (int k = 0; k < kN; k += 2 * s)
                for (int j = k; j < k + s; ++j) {
                    const double a = h[j], b = h[j + s];
                    h[j] = a + b;
                    h[j + s] = a - b;
                }
        constexpr double kNorm = 0.35355339059327373; // 1 / sqrt(8): lossless
        for (int k = 0; k < kN; ++k) line_[static_cast<std::size_t>(k)].push(static_cast<float>(h[k] * kNorm + x * (k % 2 ? -0.5 : 0.5)));
        l = 0.6 * (o[0] + o[3] - o[4] + o[7]);
        r = 0.6 * (o[1] - o[2] + o[5] - o[6]);
    }
private:
    double fs_ = 48000.0, c_ = 1.0;
    std::array<hem::dsp::Delay, kN> line_{};
    std::array<int, kN> len_{};
    std::array<double, kN> g_{}, lp_{};
};

} // namespace hem::fx
