// HEM Elite Rack - linear-phase EQ stage shared by the batch-3 equalisers: the magnitude of any EQ curve becomes a
// symmetric (zero-phase, delayed) FIR, run by the partitioned convolver with a click-free crossfade on every redesign.
// Written from scratch for the rack.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RtFft.h"
#include "dsp/Convolver.h"

#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace hem::eqs {

class LinearEq {
public:
    // taps: FIR length (even), block: convolver partition. Allocates.
    void prepare(double fs, int taps, int block) {
        fs_ = fs;
        taps_ = taps;
        block_ = block;
        for (auto& c : conv_) c.prepare(block, taps);
        n_ = taps * 4;
        fft_.prepare(static_cast<std::size_t>(n_));
        spec_.assign(static_cast<std::size_t>(n_), {});
        ir_.assign(static_cast<std::size_t>(taps), 0.0);
        designed_ = false;
    }
    void reset() {
        for (auto& c : conv_) c.reset();
    }
    int latency() const { return taps_ / 2 + block_; }
    bool designed() const { return designed_; }
    // mag(f Hz) -> linear amplitude. Real-time safe (no allocation): may run on the audio thread.
    template <class MagFn> void design(MagFn&& mag) {
        constexpr double kPi = std::numbers::pi;
        for (int k = 0; k <= n_ / 2; ++k) {
            const double f = static_cast<double>(k) * fs_ / n_;
            const double v = mag(std::max(1.0, f));
            spec_[static_cast<std::size_t>(k)] = {v, 0.0};
            if (k > 0 && k < n_ / 2) spec_[static_cast<std::size_t>(n_ - k)] = {v, 0.0};
        }
        fft_.inverse(spec_.data()); // real, even impulse centred on 0
        for (int i = 0; i < taps_; ++i) {
            const int m = i - taps_ / 2;
            const double t = 2.0 * kPi * i / (taps_ - 1);
            const double w = 0.42 - 0.5 * std::cos(t) + 0.08 * std::cos(2.0 * t); // Blackman
            ir_[static_cast<std::size_t>(i)] = spec_[static_cast<std::size_t>((m + n_) % n_)].real() * w;
        }
        for (auto& c : conv_) c.setIR(ir_.data(), taps_);
        designed_ = true;
    }
    inline double tick(int ch, double x) { return conv_[static_cast<std::size_t>(ch)].tick(x); }

private:
    double fs_ = 48000.0;
    int taps_ = 4096, block_ = 256, n_ = 16384;
    bool designed_ = false;
    std::array<hem::dsp::Convolver, 2> conv_{};
    hem::rt::RtFft fft_;
    std::vector<std::complex<double>> spec_;
    std::vector<double> ir_;
};

} // namespace hem::eqs
