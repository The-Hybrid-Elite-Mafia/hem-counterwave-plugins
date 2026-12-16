// HEM Elite Rack - second-order filter design and processing (written from scratch for the rack).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Two designs for every analog prototype H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0), s normalised to w0 = 1:
//   matched(): "analog-matched" biquad after M. Vicanek, "Matched Second Order Digital Filters" (2016): poles by impulse
//              invariance, zeros chosen so |H| equals the analog |H| exactly at DC, at w0 and at Nyquist. No cramping of
//              bells and shelves near Nyquist (the classic bilinear EQ squeezes a 16 kHz bell at 44.1 kHz).
//   bilinear(): textbook bilinear transform, pre-warped at w0 (the classic "digital" EQ response).
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace hem::dsp {

struct Coefs {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    // |H(e^jw)| at w (rad/sample)
    double mag(double w) const {
        const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
        return std::abs((b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2));
    }
};

struct Proto {
    double n2, n1, n0, d2, d1, d0;
    // |H(j W)|^2 at normalised analog frequency W (W = 1 is the filter's w0)
    double mag2(double W) const {
        const double nr = n0 - n2 * W * W, ni = n1 * W, dr = d0 - d2 * W * W, di = d1 * W;
        return (nr * nr + ni * ni) / std::max(1e-300, dr * dr + di * di);
    }
};

namespace proto {
inline double A(double db) { return std::pow(10.0, db / 40.0); }
inline Proto peak(double db, double Q) { const double a = A(db); return {1, a / Q, 1, 1, 1 / (a * Q), 1}; }
inline Proto lowShelf(double db, double Q) {
    const double a = A(db), s = std::sqrt(a);
    return {a, a * s / Q, a * a, a, s / Q, 1};
}
inline Proto highShelf(double db, double Q) {
    const double a = A(db), s = std::sqrt(a);
    return {a * a, a * s / Q, a, 1, s / Q, a};
}
inline Proto lowPass(double Q) { return {0, 0, 1, 1, 1 / Q, 1}; }
inline Proto highPass(double Q) { return {1, 0, 0, 1, 1 / Q, 1}; }
inline Proto bandPass(double Q) { return {0, 1 / Q, 0, 1, 1 / Q, 1}; }   // 0 dB at w0
inline Proto notch(double Q) { return {1, 0, 1, 1, 1 / Q, 1}; }
} // namespace proto

inline Coefs bilinear(const Proto& p, double w0) {
    const double K = 1.0 / std::tan(std::clamp(w0, 1e-6, std::numbers::pi * 0.4999) / 2.0); // s = K (1 - z^-1)/(1 + z^-1)
    const double K2 = K * K;
    const double a0 = p.d2 * K2 + p.d1 * K + p.d0;
    Coefs c;
    c.b0 = (p.n2 * K2 + p.n1 * K + p.n0) / a0;
    c.b1 = 2.0 * (p.n0 - p.n2 * K2) / a0;
    c.b2 = (p.n2 * K2 - p.n1 * K + p.n0) / a0;
    c.a1 = 2.0 * (p.d0 - p.d2 * K2) / a0;
    c.a2 = (p.d2 * K2 - p.d1 * K + p.d0) / a0;
    return c;
}

inline Coefs matched(const Proto& p, double w0) {
    constexpr double pi = std::numbers::pi;
    w0 = std::clamp(w0, 1e-6, pi * 0.9999);
    // poles of the analog denominator: s^2 + (wp/Qp) s + wp^2 (normalised), then impulse invariance
    const double wpn = std::sqrt(p.d0 / p.d2);
    const double wp = w0 * wpn;                    // rad/sample
    const double q = (p.d1 / p.d2) / wpn / 2.0;    // 1/(2 Qp)
    if (wp > 0.95 * pi) return bilinear(p, w0);    // pole beyond the band: impulse invariance would alias
    Coefs c;
    const double e = std::exp(-q * wp);
    c.a1 = q <= 1.0 ? -2.0 * e * std::cos(std::sqrt(1.0 - q * q) * wp) : -2.0 * e * std::cosh(std::sqrt(q * q - 1.0) * wp);
    c.a2 = std::exp(-2.0 * q * wp);
    // |N(e^jw)|^2 = B0 phi0 + B1 phi1 + B2 phi2, phi0 = cos^2(w/2), phi1 = sin^2(w/2), phi2 = 4 phi0 phi1
    const double A0 = (1.0 + c.a1 + c.a2) * (1.0 + c.a1 + c.a2);
    const double A1 = (1.0 - c.a1 + c.a2) * (1.0 - c.a1 + c.a2);
    const double A2 = -4.0 * c.a2;
    const double s0 = std::sin(w0 / 2.0), f1 = s0 * s0, f0 = 1.0 - f1, f2 = 4.0 * f0 * f1;
    const double B0 = p.mag2(0.0) * A0;
    const double B1 = p.mag2(pi / w0) * A1;
    const double D = A0 * f0 + A1 * f1 + A2 * f2;
    double B2 = (p.mag2(1.0) * D - B0 * f0 - B1 * f1) / f2;
    // factor back into b0, b1, b2 (Vicanek eq. 29); B2 is limited so a real factorisation exists
    const double sB0 = std::sqrt(std::max(0.0, B0)), sB1 = std::sqrt(std::max(0.0, B1));
    const double W = 0.5 * (sB0 + sB1);
    B2 = std::max(B2, -W * W);
    c.b0 = 0.5 * (W + std::sqrt(std::max(0.0, W * W + B2))); // max(): fused multiply-add can leave -1e-17 here
    c.b1 = 0.5 * (sB0 - sB1);
    c.b2 = c.b0 != 0.0 ? -B2 / (4.0 * c.b0) : 0.0;
    return c;
}

// first-order low / high pass (bilinear, pre-warped): 6 dB/oct slopes
inline Coefs onePole(bool high, double w0) {
    const double K = std::tan(std::clamp(w0, 1e-6, std::numbers::pi * 0.4999) / 2.0);
    Coefs c;
    const double a0 = 1.0 + K;
    if (high) { c.b0 = 1.0 / a0; c.b1 = -1.0 / a0; }
    else { c.b0 = K / a0; c.b1 = K / a0; }
    c.a1 = (K - 1.0) / a0;
    return c;
}

// transposed direct form II, double state
struct Biquad {
    Coefs c;
    double z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    inline double tick(double x) {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

} // namespace hem::dsp
