// HEM Elite Rack - shared EQ band design for the batch-3 equalisers (EQ 6-Band, Dynamic EQ 6-Band, Dynamic EQ 8,
// LeadSuite). Written from scratch for the rack.
//
// Every band becomes at most two filter sections:
//   BELL / NOTCH / BAND PASS   one analog-matched biquad (Vicanek, framework/dsp/Biquad.h)
//   LOW / HIGH SHELF, order N  Butterworth shelving (Holters & Zoelzer, "Parametric higher-order shelving filters",
//                              EUSIPCO 2006): the total gain is split evenly over N poles, so the transition gets
//                              steeper with the order (6 / 12 / 18 / 24 dB per octave) while the shelf's end gain stays
//                              exactly the GAIN setting. Order 2 uses the band's own Q; higher orders scale the
//                              Butterworth section Qs by Q / 0.707.
//   LOW / HIGH CUT, order N    Butterworth high / low pass, 6 / 12 / 18 / 24 dB per octave
// First-order sections use the pre-warped bilinear transform, second-order ones the matched design.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "dsp/Biquad.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace hem::eqs {

using hem::dsp::Biquad;
using hem::dsp::Coefs;

enum Shape { kBell = 0, kLowShelf, kHighShelf, kNotch, kBandPass, kLowCut, kHighCut };

struct BandSpec {
    int shape = kBell;
    double f = 1000.0, g = 0.0, q = 1.0;
    int order = 2;          // shelves and cuts: 1..4 (6, 12, 18, 24 dB / octave)
    bool on = true;
};

// a band as filter sections (n = 0: the band does nothing and is skipped)
struct BandCoefs {
    std::array<Coefs, 2> c{};
    int n = 0;
};

namespace detail {
constexpr double kPi = std::numbers::pi;
// first-order analog section (n1 s + n0) / (d1 s + d0), s normalised to w0 = 1, pre-warped bilinear at w0
inline Coefs firstOrder(double n1, double n0, double d1, double d0, double w0) {
    const double K = 1.0 / std::tan(std::clamp(w0, 1e-6, kPi * 0.4999) / 2.0);
    const double a0 = d1 * K + d0;
    Coefs c;
    c.b0 = (n1 * K + n0) / a0;
    c.b1 = (n0 - n1 * K) / a0;
    c.a1 = (d0 - d1 * K) / a0;
    return c;
}
// Butterworth pole Q of section k (1-based) of an order-N filter (pairs of poles)
inline double butterQ(int N, int k) { return 1.0 / (2.0 * std::sin((2.0 * k - 1.0) * kPi / (2.0 * N))); }
} // namespace detail

// sections for one band at sample rate fs
inline BandCoefs design(const BandSpec& b, double fs) {
    using namespace hem::dsp;
    BandCoefs o;
    if (!b.on) return o;
    const double w0 = 2.0 * detail::kPi * std::clamp(b.f, 5.0, fs * 0.49) / fs;
    const double q = std::clamp(b.q, 0.05, 40.0);
    const int N = std::clamp(b.order, 1, 4);
    switch (b.shape) {
    case kBell:
        if (std::fabs(b.g) < 0.005) return o;
        o.c[0] = matched(proto::peak(b.g, q), w0);
        o.n = 1;
        return o;
    case kNotch:
        o.c[0] = matched(proto::notch(q), w0);
        o.n = 1;
        return o;
    case kBandPass:
        o.c[0] = matched(proto::bandPass(q), w0);
        o.n = 1;
        return o;
    case kLowShelf:
    case kHighShelf: {
        if (std::fabs(b.g) < 0.005) return o;
        const bool low = b.shape == kLowShelf;
        const double perPole = b.g / N; // dB carried by each pole
        if (N % 2 == 1) {
            const double G = std::pow(10.0, perPole / 20.0), s = std::sqrt(G);
            // low shelf: (s + sqrt G) / (s + 1/sqrt G); high shelf: G (s + 1/sqrt G) / (s + sqrt G); corner at w0
            o.c[static_cast<std::size_t>(o.n++)] = low ? detail::firstOrder(1.0, s, 1.0, 1.0 / s, w0) : detail::firstOrder(G, G / s, 1.0, s, w0);
        }
        for (int k = 1; k <= N / 2; ++k) {
            const double qk = N == 2 ? q : detail::butterQ(N, k) * q * std::numbers::sqrt2; // Butterworth at Q 0.707
            o.c[static_cast<std::size_t>(o.n++)] = matched(low ? proto::lowShelf(2.0 * perPole, qk) : proto::highShelf(2.0 * perPole, qk), w0);
        }
        return o;
    }
    case kLowCut:
    case kHighCut: {
        const bool hp = b.shape == kLowCut;
        if (N % 2 == 1) o.c[static_cast<std::size_t>(o.n++)] = onePole(hp, w0);
        for (int k = 1; k <= N / 2; ++k) {
            const double qk = N == 2 ? std::numbers::sqrt2 / 2.0 : detail::butterQ(N, k);
            o.c[static_cast<std::size_t>(o.n++)] = matched(hp ? proto::highPass(qk) : proto::lowPass(qk), w0);
        }
        return o;
    }
    default: return o;
    }
}

// |H| of a band (as designed at fs) at f Hz, in dB
inline double bandDb(const BandCoefs& c, double f, double fs) {
    const double w = 2.0 * detail::kPi * std::min(f, fs * 0.5) / fs;
    double m = 1.0;
    for (int i = 0; i < c.n; ++i) m *= c.c[static_cast<std::size_t>(i)].mag(w);
    return 20.0 * std::log10(std::max(m, 1e-12));
}

// a run of up to N bands x 2 sections, one channel
template <int N> struct BandChain {
    std::array<BandCoefs, N> coefs{};
    std::array<std::array<Biquad, 2>, N> bq{};
    void reset() {
        for (auto& b : bq)
            for (auto& s : b) s.reset();
    }
    // new coefficients for band i (filter states kept: settings glide without clicks)
    void set(int i, const BandCoefs& c) {
        auto& slot = coefs[static_cast<std::size_t>(i)];
        if (slot.n != c.n)
            for (auto& s : bq[static_cast<std::size_t>(i)]) s.reset(); // layout changed: start that band from rest
        slot = c;
        for (int k = 0; k < c.n; ++k) bq[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)].c = c.c[static_cast<std::size_t>(k)];
    }
    inline double tick(double x, int bands) {
        for (int i = 0; i < bands; ++i) {
            const auto& c = coefs[static_cast<std::size_t>(i)];
            for (int k = 0; k < c.n; ++k) x = bq[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)].tick(x);
        }
        return x;
    }
};

} // namespace hem::eqs
