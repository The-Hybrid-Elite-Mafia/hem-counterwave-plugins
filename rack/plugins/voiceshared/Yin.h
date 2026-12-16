// HEM Elite Rack - real-time YIN pitch tracker (de Cheveigne & Kawahara, "YIN, a fundamental frequency estimator for
// speech and music", JASA 2002), shared by ThroatShift. Written from scratch.
// The input is decimated by 2 (2-tap average after a 2nd-order low-pass at fs/5); every 128 decimated samples the
// cumulative-mean-normalised difference function over a 384-sample window finds the first dip under 0.15 between
// 60 Hz and 1 kHz, refined by parabolic interpolation. voiced() is false when no dip is that clear.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "dsp/Biquad.h"

#include <cmath>
#include <numbers>
#include <vector>

namespace hem::voice {

class Yin {
public:
    static constexpr int kWin = 384, kHop = 128;
    void prepare(double fs) {
        fs2_ = fs / 2.0;
        tauMin_ = std::max(2, static_cast<int>(fs2_ / 1000.0));
        tauMax_ = static_cast<int>(fs2_ / 60.0);
        n_ = 1;
        while (n_ < kWin + tauMax_ + 2) n_ <<= 1;
        buf_.assign(static_cast<std::size_t>(n_), 0.0f);
        d_.assign(static_cast<std::size_t>(tauMax_ + 2), 0.0);
        lp_.c = hem::dsp::matched(hem::dsp::proto::lowPass(std::numbers::sqrt2 / 2), 2.0 * std::numbers::pi * (fs / 5.0) / fs);
        reset();
    }
    void reset() {
        std::fill(buf_.begin(), buf_.end(), 0.0f);
        lp_.reset();
        w_ = 0;
        odd_ = false;
        count_ = 0;
        hz_ = 0.0;
        voiced_ = false;
        clarity_ = 0.0;
    }
    // feed one input sample; returns true when a new estimate is ready
    inline bool push(double x) {
        const double y = lp_.tick(x);
        odd_ = !odd_;
        if (odd_) return false;
        buf_[static_cast<std::size_t>(w_)] = static_cast<float>(y);
        w_ = (w_ + 1) & (n_ - 1);
        if (++count_ < kHop) return false;
        count_ = 0;
        analyse();
        return true;
    }
    double hz() const { return hz_; }
    bool voiced() const { return voiced_; }
    double clarity() const { return clarity_; } // 1 - the dip's depth (1 = a perfect period)

private:
    inline double at(int back) const { return buf_[static_cast<std::size_t>((w_ - 1 - back) & (n_ - 1))]; }
    void analyse() {
        // newest kWin + tauMax samples: x[j] = at(kWin + tauMax - 1 - j)
        const int L = kWin + tauMax_;
        const auto x = [&](int j) { return at(L - 1 - j); };
        double energy = 0.0;
        for (int j = 0; j < kWin; ++j) energy += x(j) * x(j);
        if (energy < 1e-7 * kWin) { voiced_ = false; clarity_ = 0.0; return; }
        double run = 0.0;
        d_[0] = 1.0;
        int best = -1;
        for (int tau = 1; tau <= tauMax_; ++tau) {
            double s = 0.0;
            for (int j = 0; j < kWin; ++j) {
                const double e = x(j) - x(j + tau);
                s += e * e;
            }
            run += s;
            d_[static_cast<std::size_t>(tau)] = run > 0.0 ? s * tau / run : 1.0;
            if (best < 0 && tau > tauMin_ + 1 && d_[static_cast<std::size_t>(tau - 1)] < 0.15 && d_[static_cast<std::size_t>(tau - 1)] <= d_[static_cast<std::size_t>(tau)])
                best = tau - 1;
        }
        if (best < 0) { voiced_ = false; clarity_ = 0.0; return; }
        const double a = d_[static_cast<std::size_t>(best - 1)], b = d_[static_cast<std::size_t>(best)], c = d_[static_cast<std::size_t>(best + 1)];
        const double den = a - 2.0 * b + c;
        const double t = best + (std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0);
        hz_ = fs2_ / t;
        voiced_ = true;
        clarity_ = 1.0 - b;
    }
    double fs2_ = 24000.0;
    int tauMin_ = 24, tauMax_ = 400, n_ = 1024, w_ = 0, count_ = 0;
    bool odd_ = false, voiced_ = false;
    double hz_ = 0.0, clarity_ = 0.0;
    std::vector<float> buf_;
    std::vector<double> d_;
    hem::dsp::Biquad lp_;
};

} // namespace hem::voice
