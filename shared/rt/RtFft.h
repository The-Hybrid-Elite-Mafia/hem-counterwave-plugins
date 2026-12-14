// HEM CounterWave Plugins - real-time FFT (radix-2, double precision, tables built in prepare()).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Same transform and sign convention as cw::fft (engine_kit/core/numerics/Fft): forward = sum x e^{-i2pi kn/N},
// inverse divides by N. The kit's version evaluates cos/sin in every butterfly (accurate but far too slow for a
// live plugin); this one reads them from a table, so forward/inverse never allocate and never call trig functions.
// tests/test_rt.cpp checks it against cw::fft to ~1e-12.
#pragma once

#include <complex>
#include <cstddef>
#include <vector>

namespace hem::rt {

class RtFft {
public:
    void prepare(std::size_t n); // n = power of two; allocates
    std::size_t size() const noexcept { return n_; }
    void forward(std::complex<double>* x) const noexcept { run(x, false); }
    void inverse(std::complex<double>* x) const noexcept; // includes the 1/N
private:
    void run(std::complex<double>* x, bool inv) const noexcept;
    std::size_t n_ = 0;
    std::vector<std::complex<double>> tw_;  // e^{-i 2 pi k / n}, k < n/2
    std::vector<std::size_t> rev_;
};

// Periodic Hann window (same as cw::stft::hannPeriodic).
std::vector<double> hannPeriodic(std::size_t n);

} // namespace hem::rt
