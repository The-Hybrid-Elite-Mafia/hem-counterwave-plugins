// HEM Elite Rack - shared stereo tools (Stereo Phase Lab, S.I.P.A): side-channel low cut for MONO BASS (4th-order
// Linkwitz-Riley high-pass, so the summed mono low end keeps its phase), correlation meter, goniometer capture,
// phase-scope capture and the goniometer / correlation drawing helpers.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace hem::stereo {

// 4th-order Linkwitz-Riley high-pass (two cascaded Butterworth Q 0.7071 sections)
struct Lr4HighPass {
    std::array<hem::dsp::Biquad, 2> s{};
    void set(double hz, double fs) {
        const auto c = hem::dsp::bilinear(hem::dsp::proto::highPass(0.70710678), 2.0 * std::numbers::pi * std::clamp(hz, 10.0, 0.45 * fs) / fs);
        s[0].c = s[1].c = c;
    }
    void reset() { s[0].reset(); s[1].reset(); }
    inline double tick(double x) { return s[1].tick(s[0].tick(x)); }
};

// running correlation of L and R (+1 = mono, 0 = unrelated, -1 = out of phase), ~300 ms window
struct Correlation {
    double lr = 0, ll = 0, rr = 0, k = 0.0001;
    void prepare(double fs) { k = hem::dsp::coefFor(300.0, fs); reset(); }
    void reset() { lr = ll = rr = 0; }
    inline void push(double l, double r) {
        lr += (l * r - lr) * k;
        ll += (l * l - ll) * k;
        rr += (r * r - rr) * k;
    }
    double value() const {
        const double d = std::sqrt(ll * rr);
        return d > 1e-12 ? std::clamp(lr / d, -1.0, 1.0) : 0.0;
    }
};

// RMS level with a ~300 ms window
struct Rms {
    double ms = 0, k = 0.0001;
    void prepare(double fs) { k = hem::dsp::coefFor(300.0, fs); ms = 0; }
    inline void push(double x) { ms += (x * x - ms) * k; }
    double db() const { return hem::dsp::linToDb(std::sqrt(2.0 * ms)); } // a sine reads as its peak (dBFS)
};

// keeps the last N (l, r) pairs, every `step`-th sample (goniometer / phase scope)
template <int N> struct PairBuffer {
    std::array<float, N> l{}, r{};
    int pos = 0, count = 0, step = 4;
    inline void push(double a, double b) {
        if (++count < step) return;
        count = 0;
        l[static_cast<std::size_t>(pos)] = static_cast<float>(a);
        r[static_cast<std::size_t>(pos)] = static_cast<float>(b);
        pos = (pos + 1) % N;
    }
};

// constant-power balance: -1 = all left .. +1 = all right; 0 = unity both sides
inline void balanceGains(double bal, double& gl, double& gr) {
    bal = std::clamp(bal, -1.0, 1.0);
    gl = bal > 0.0 ? std::cos(bal * std::numbers::pi * 0.5) : 1.0;
    gr = bal < 0.0 ? std::cos(-bal * std::numbers::pi * 0.5) : 1.0;
}

} // namespace hem::stereo
