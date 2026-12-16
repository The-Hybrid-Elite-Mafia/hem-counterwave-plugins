// HEM Elite Rack - 1x/2x/4x/8x oversampling with linear-phase halfband FIR stages (Kaiser-windowed sinc, 65 taps,
// ~90 dB stopband). Latency is a whole number of base-rate samples: 2x 32, 4x 48, 8x 56. Real-time safe after prepare().
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace hem::dsp {

class HalfbandStage {
public:
    static constexpr int kTaps = 65;
    HalfbandStage() {
        const int M = kTaps - 1;
        const double beta = 9.0;
        const auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        for (int n = 0; n < kTaps; ++n) {
            const double m = n - M / 2.0;
            const double sinc = m == 0.0 ? 0.5 : std::sin(std::numbers::pi * 0.5 * m) / (std::numbers::pi * m);
            const double r = 2.0 * n / M - 1.0;
            h_[static_cast<std::size_t>(n)] = sinc * i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0(beta);
        }
        double s = 0;
        for (double v : h_) s += v;
        for (double& v : h_) v /= s; // unity DC gain
    }
    void reset() { up_.fill(0.0); dn_.fill(0.0); pu_ = pd_ = 0; }
    // one input sample -> two output samples at twice the rate
    inline void up(double x, double& y0, double& y1) {
        push(up_, pu_, 2.0 * x);
        y0 = fir(up_, pu_);
        push(up_, pu_, 0.0);
        y1 = fir(up_, pu_);
    }
    // two input samples (twice the rate) -> one output sample
    inline double down(double x0, double x1) {
        // the output sits on x0's instant, so a 2x round trip is a whole number of base-rate samples
        push(dn_, pd_, x0);
        const double y = fir(dn_, pd_);
        push(dn_, pd_, x1);
        return y;
    }
private:
    static inline void push(std::array<double, kTaps * 2>& b, int& p, double x) {
        b[static_cast<std::size_t>(p)] = x;
        b[static_cast<std::size_t>(p + kTaps)] = x;
        if (++p == kTaps) p = 0;
    }
    inline double fir(const std::array<double, kTaps * 2>& b, int p) const {
        // b[p .. p+kTaps-1] is the history, oldest first; halfband: odd-distance taps from the centre are zero
        double s = 0;
        const double* x = b.data() + p;
        for (int n = 0; n < kTaps; ++n)
            if (((n - kTaps / 2) & 1) != 0 || n == kTaps / 2) s += h_[static_cast<std::size_t>(kTaps - 1 - n)] * x[n];
        return s;
    }
    std::array<double, kTaps> h_{};
    std::array<double, kTaps * 2> up_{}, dn_{};
    int pu_ = 0, pd_ = 0;
};

// Runs a per-sample function at 1x, 2x, 4x or 8x the host rate for one channel.
class Oversampler {
public:
    void setFactorLog2(int k) { k_ = std::clamp(k, 0, 3); }
    int factor() const { return 1 << k_; }
    int latency() const { static constexpr int lat[4] = {0, 32, 48, 56}; return lat[k_]; }
    void reset() { for (auto& s : st_) s.reset(); }
    // split form for multichannel work at the high rate: up() writes factor() samples, down() takes them back
    inline void up(double x, double* outN) {
        if (k_ == 0) { outN[0] = x; return; }
        double b[8];
        int n = 1;
        outN[0] = x;
        for (int s = 0; s < k_; ++s) {
            for (int i = 0; i < n; ++i) st_[static_cast<std::size_t>(s)].up(outN[i], b[2 * i], b[2 * i + 1]);
            n *= 2;
            for (int i = 0; i < n; ++i) outN[i] = b[i];
        }
    }
    inline double down(double* inN) {
        if (k_ == 0) return inN[0];
        int n = 1 << k_;
        for (int s = k_ - 1; s >= 0; --s) {
            n /= 2;
            for (int i = 0; i < n; ++i) inN[i] = st_[static_cast<std::size_t>(s)].down(inN[2 * i], inN[2 * i + 1]);
        }
        return inN[0];
    }
    // f(double) -> double is called factor() times per input sample, at the high rate
    template <class F> inline double tick(double x, F&& f) {
        if (k_ == 0) return f(x);
        double a[8], b[8];
        int n = 1;
        a[0] = x;
        for (int s = 0; s < k_; ++s) { // up
            for (int i = 0; i < n; ++i) st_[static_cast<std::size_t>(s)].up(a[i], b[2 * i], b[2 * i + 1]);
            n *= 2;
            for (int i = 0; i < n; ++i) a[i] = b[i];
        }
        for (int i = 0; i < n; ++i) a[i] = f(a[i]);
        for (int s = k_ - 1; s >= 0; --s) { // down
            n /= 2;
            for (int i = 0; i < n; ++i) b[i] = st_[static_cast<std::size_t>(s)].down(a[2 * i], a[2 * i + 1]);
            for (int i = 0; i < n; ++i) a[i] = b[i];
        }
        return a[0];
    }
private:
    int k_ = 0;
    std::array<HalfbandStage, 3> st_{};
};

} // namespace hem::dsp

namespace hem::dsp {
// ITU-R BS.1770-style true-peak estimate: 4x upsampled peak (two halfband stages), for meters and detectors.
class TruePeak {
public:
    void reset() { a_.reset(); b_.reset(); }
    inline double tick(double x) {
        double u0, u1, v0, v1, w0, w1;
        a_.up(x, u0, u1);
        b_.up(u0, v0, v1);
        b_.up(u1, w0, w1);
        return std::max(std::max(std::fabs(v0), std::fabs(v1)), std::max(std::fabs(w0), std::fabs(w1)));
    }
    static constexpr int kDelay = 24; // the estimate lags the input by this many base-rate samples
private:
    HalfbandStage a_, b_;
};
} // namespace hem::dsp
