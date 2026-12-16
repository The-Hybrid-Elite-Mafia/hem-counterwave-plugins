// HEM Elite Rack - formant shifter shared by Vocal Doubler and ThroatShift. Written from scratch.
// Short-time Fourier transform (N = 1024, hop 256, Hann analysis + synthesis, overlap-add normalised to unity).
// Each frame: the spectral envelope comes from the real cepstrum (log magnitude -> IFFT -> keep the first 80
// quefrency bins -> FFT), the envelope is stretched by alpha = 2^(semitones / 12) along frequency, and every bin is
// multiplied by new envelope / old envelope (limited to +-24 dB). The fine harmonic structure (the pitch) stays; the
// vowel colour (the throat size) moves. At 0 semitones the frame passes untouched (exact reconstruction).
// Latency: N samples. Real-time safe after prepare().
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RtFft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace hem::voice {

class FormantShifter {
public:
    static constexpr int kN = 1024, kHop = 256, kLifter = 80;
    void prepare() {
        fft_.prepare(kN);
        win_ = hem::rt::hannPeriodic(kN);
        in_.assign(kN, 0.0);
        out_.assign(kN * 2, 0.0);
        spec_.assign(kN, {});
        cep_.assign(kN, {});
        env_.assign(kN / 2 + 1, 0.0);
        reset();
    }
    void reset() {
        std::fill(in_.begin(), in_.end(), 0.0);
        std::fill(out_.begin(), out_.end(), 0.0);
        pos_ = 0;
        count_ = 0;
        outPos_ = 0;
    }
    static constexpr int latency() { return kN; }
    void setShift(double semitones) { alpha_ = std::pow(2.0, semitones / 12.0); }
    double alpha() const { return alpha_; }

    inline double tick(double x) {
        in_[static_cast<std::size_t>(pos_)] = x;
        pos_ = (pos_ + 1) & (kN - 1);
        const double y = out_[static_cast<std::size_t>(outPos_)];
        out_[static_cast<std::size_t>(outPos_)] = 0.0;
        outPos_ = (outPos_ + 1) % (kN * 2);
        if (++count_ >= kHop) {
            count_ = 0;
            frame();
        }
        return y;
    }

private:
    void frame() {
        for (int i = 0; i < kN; ++i)
            spec_[static_cast<std::size_t>(i)] = {in_[static_cast<std::size_t>((pos_ + i) & (kN - 1))] * win_[static_cast<std::size_t>(i)], 0.0};
        fft_.forward(spec_.data());
        if (std::fabs(alpha_ - 1.0) > 1e-6) warp();
        fft_.inverse(spec_.data());
        // Hann analysis x Hann synthesis at 75 % overlap sums to 1.5: scale by 1 / 1.5. The frame's oldest sample is
        // due kN samples after it arrived (latency kN): frame sample i plays i + 1 ticks from now.
        const int base = outPos_;
        for (int i = 0; i < kN; ++i) {
            const std::size_t o = static_cast<std::size_t>((base + i) % (kN * 2));
            out_[o] += spec_[static_cast<std::size_t>(i)].real() * win_[static_cast<std::size_t>(i)] / 1.5;
        }
    }
    void warp() {
        const int H = kN / 2;
        for (int k = 0; k < kN; ++k) cep_[static_cast<std::size_t>(k)] = {std::log(std::abs(spec_[static_cast<std::size_t>(k)]) + 1e-9), 0.0};
        fft_.inverse(cep_.data());
        for (int k = kLifter; k <= kN - kLifter; ++k) cep_[static_cast<std::size_t>(k)] = 0.0;
        fft_.forward(cep_.data());
        for (int k = 0; k <= H; ++k) env_[static_cast<std::size_t>(k)] = cep_[static_cast<std::size_t>(k)].real();
        constexpr double kLim = 24.0 * 0.11512925464970229; // 24 dB in natural log
        for (int k = 1; k < H; ++k) {
            const double src = k / alpha_;
            double e;
            if (src >= H) e = env_[static_cast<std::size_t>(H)];
            else {
                const int i = static_cast<int>(src);
                const double f = src - i;
                e = env_[static_cast<std::size_t>(i)] * (1.0 - f) + env_[static_cast<std::size_t>(i + 1)] * f;
            }
            const double g = std::exp(std::clamp(e - env_[static_cast<std::size_t>(k)], -kLim, kLim));
            spec_[static_cast<std::size_t>(k)] *= g;
            spec_[static_cast<std::size_t>(kN - k)] = std::conj(spec_[static_cast<std::size_t>(k)]);
        }
    }
    hem::rt::RtFft fft_;
    std::vector<double> win_, in_, out_, env_;
    std::vector<std::complex<double>> spec_, cep_;
    int pos_ = 0, count_ = 0, outPos_ = 0;
    double alpha_ = 1.0;
};

} // namespace hem::voice
