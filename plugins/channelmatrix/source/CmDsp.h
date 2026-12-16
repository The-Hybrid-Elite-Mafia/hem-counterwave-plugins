// HEM ChannelMatrix - shared filter building blocks (no VST3 / GUI code).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::cmatrix {

inline constexpr double kPi = std::numbers::pi;

struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    void identity() noexcept { b0 = 1.0; b1 = b2 = a1 = a2 = 0.0; }
    void lowpass(double hz, double fs, double q) noexcept;
    void highpass(double hz, double fs, double q) noexcept;
    void lowpass1(double hz, double fs) noexcept;   // first order
    void highpass1(double hz, double fs) noexcept;
    void lowShelf(double hz, double fs, double gainDb, double q) noexcept;
    void highShelf(double hz, double fs, double gainDb, double q) noexcept;
    void peak(double hz, double fs, double q, double gainDb) noexcept; // matched (Vicanek) bell: no cramping near Nyquist
    double magnitudeDb(double f, double fs) const noexcept;
};

struct BiquadState {
    double z1 = 0.0, z2 = 0.0;
    double run(const Biquad& c, double x) noexcept {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void clear() noexcept { z1 = z2 = 0.0; }
};

inline void Biquad::lowpass(double hz, double fs, double q) noexcept {
    const double w = 2.0 * kPi * std::clamp(hz, 10.0, 0.49 * fs) / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 - c) * 0.5 * n;
    b1 = (1.0 - c) * n;
    b2 = b0;
    a1 = -2.0 * c * n;
    a2 = (1.0 - a) * n;
}
inline void Biquad::highpass(double hz, double fs, double q) noexcept {
    const double w = 2.0 * kPi * std::clamp(hz, 5.0, 0.49 * fs) / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 + c) * 0.5 * n;
    b1 = -(1.0 + c) * n;
    b2 = b0;
    a1 = -2.0 * c * n;
    a2 = (1.0 - a) * n;
}
inline void Biquad::lowpass1(double hz, double fs) noexcept {
    const double t = std::tan(kPi * std::clamp(hz, 10.0, 0.49 * fs) / fs), n = 1.0 / (1.0 + t);
    b0 = t * n;
    b1 = b0;
    b2 = 0.0;
    a1 = (t - 1.0) * n;
    a2 = 0.0;
}
inline void Biquad::highpass1(double hz, double fs) noexcept {
    const double t = std::tan(kPi * std::clamp(hz, 5.0, 0.49 * fs) / fs), n = 1.0 / (1.0 + t);
    b0 = n;
    b1 = -n;
    b2 = 0.0;
    a1 = (t - 1.0) * n;
    a2 = 0.0;
}
inline void Biquad::lowShelf(double hz, double fs, double gainDb, double q) noexcept {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w);
    const double al = std::sin(w) / (2.0 * q), sa = 2.0 * std::sqrt(A) * al;
    const double n = 1.0 / ((A + 1.0) + (A - 1.0) * c + sa);
    b0 = A * ((A + 1.0) - (A - 1.0) * c + sa) * n;
    b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * c) * n;
    b2 = A * ((A + 1.0) - (A - 1.0) * c - sa) * n;
    a1 = -2.0 * ((A - 1.0) + (A + 1.0) * c) * n;
    a2 = ((A + 1.0) + (A - 1.0) * c - sa) * n;
}
inline void Biquad::highShelf(double hz, double fs, double gainDb, double q) noexcept {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w);
    const double al = std::sin(w) / (2.0 * q), sa = 2.0 * std::sqrt(A) * al;
    const double n = 1.0 / ((A + 1.0) - (A - 1.0) * c + sa);
    b0 = A * ((A + 1.0) + (A - 1.0) * c + sa) * n;
    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c) * n;
    b2 = A * ((A + 1.0) + (A - 1.0) * c - sa) * n;
    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c) * n;
    a2 = ((A + 1.0) - (A - 1.0) * c - sa) * n;
}
inline void Biquad::peak(double centreHz, double fs, double q, double gainDb) noexcept {
    if (std::abs(gainDb) < 1e-12) {
        identity();
        return;
    }
    if (gainDb < 0.0) { // a cut is the exact inverse of the matching boost
        Biquad b;
        b.peak(centreHz, fs, q, -gainDb);
        b0 = 1.0 / b.b0;
        b1 = b.a1 / b.b0;
        b2 = b.a2 / b.b0;
        a1 = b.b1 / b.b0;
        a2 = b.b2 / b.b0;
        return;
    }
    const double g = std::pow(10.0, gainDb / 20.0);
    const double w0 = 2.0 * kPi * std::min(centreHz, 0.49 * fs) / fs;
    const double zeta = 1.0 / (2.0 * q);
    const double pa1 = zeta <= 1.0 ? -2.0 * std::exp(-zeta * w0) * std::cos(std::sqrt(1.0 - zeta * zeta) * w0)
                                   : -2.0 * std::exp(-zeta * w0) * std::cosh(std::sqrt(zeta * zeta - 1.0) * w0);
    const double pa2 = std::exp(-2.0 * zeta * w0);
    const double A0 = (1.0 + pa1 + pa2) * (1.0 + pa1 + pa2);
    const double A1 = (1.0 - pa1 + pa2) * (1.0 - pa1 + pa2);
    const double A2 = -4.0 * pa2;
    const auto analog2 = [&](double W) {
        const double re = 1.0 - W * W;
        return (re * re + (W * g / q) * (W * g / q)) / (re * re + (W / q) * (W / q));
    };
    const double p1 = std::sin(w0 / 2.0) * std::sin(w0 / 2.0), p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    const double B0 = A0;
    const double B1 = A1 * analog2(kPi / w0);
    const double Aw0 = A0 * p0 + A1 * p1 + A2 * p2;
    const double B2 = (g * g * Aw0 - B0 * p0 - B1 * p1) / p2;
    const double W = 0.5 * (std::sqrt(B0) + std::sqrt(B1));
    b1 = 0.5 * (std::sqrt(B0) - std::sqrt(B1));
    b0 = 0.5 * (W + std::sqrt(std::max(W * W + B2, 0.0)));
    b2 = W - b0;
    a1 = pa1;
    a2 = pa2;
}
inline double Biquad::magnitudeDb(double f, double fs) const noexcept {
    const double w = 2.0 * kPi * f / fs;
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2.0 * w), s2 = std::sin(2.0 * w);
    const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2);
    const double dr = 1.0 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
    return 10.0 * std::log10(std::max((nr * nr + ni * ni) / std::max(dr * dr + di * di, 1e-300), 1e-300));
}

} // namespace hem::cmatrix
