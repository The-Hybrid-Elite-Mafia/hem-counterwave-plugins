// HEM Elite Rack - small DSP helpers: dB, smoothing, envelopes, meters, ADAA saturation, delay lines.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace hem::dsp {

inline double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
inline double linToDb(double lin) { return lin > 1e-12 ? 20.0 * std::log10(lin) : -240.0; }
inline float linToDbF(float lin) { return lin > 1e-12f ? 20.0f * std::log10(lin) : -240.0f; }

// one-pole smoother toward a target (time constant in ms)
struct Smooth {
    double y = 0, target = 0, k = 1;
    void setTime(double ms, double fs) { k = ms <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (ms * 0.001 * fs)); }
    void snap(double v) { y = target = v; }
    inline double next() { y += (target - y) * k; return y; }
    bool settled() const { return std::fabs(target - y) < 1e-7; }
};

inline double coefFor(double ms, double fs) { return ms <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (ms * 0.001 * fs)); }

// peak meter: instant attack, 20 dB / 1.7 s fall (IEC-type PPM fall), plus a 2 s peak hold
struct PeakMeter {
    float level = 0, hold = 0;
    int holdLeft = 0;
    float fall = 0.999f;
    int holdLen = 96000;
    void prepare(double fs) { fall = static_cast<float>(std::pow(10.0, -20.0 / 20.0 / (1.7 * fs))); holdLen = static_cast<int>(2.0 * fs); }
    inline void push(float x) {
        const float a = std::fabs(x);
        level = a > level ? a : level * fall;
        if (a >= hold) { hold = a; holdLeft = holdLen; }
        else if (--holdLeft <= 0) hold *= fall;
    }
    float db() const { return linToDbF(level); }
    float holdDb() const { return linToDbF(hold); }
};

// tanh with first-order antiderivative anti-aliasing (Parker et al., "Reducing the aliasing of nonlinear waveshaping
// using continuous-time convolution", DAFx 2016): y = (F(x) - F(x1)) / (x - x1), F = log cosh
struct AdaaTanh {
    double x1 = 0;
    static double F(double x) { const double a = std::fabs(x); return a + std::log1p(std::exp(-2.0 * a)) - 0.6931471805599453; }
    void reset() { x1 = 0; }
    inline double tick(double x) {
        const double d = x - x1;
        const double y = std::fabs(d) < 1e-5 ? std::tanh(0.5 * (x + x1)) : (F(x) - F(x1)) / d;
        x1 = x;
        return y;
    }
};

// fixed delay line (allocated in prepare)
struct Delay {
    std::vector<float> buf;
    int pos = 0;
    void prepare(int maxDelay) { buf.assign(static_cast<std::size_t>(std::max(1, maxDelay + 1)), 0.0f); pos = 0; }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); pos = 0; }
    inline void push(float x) { buf[static_cast<std::size_t>(pos)] = x; if (++pos >= static_cast<int>(buf.size())) pos = 0; }
    // sample written d pushes ago (d = 0: the newest)
    inline float tap(int d) const {
        int i = pos - 1 - d;
        while (i < 0) i += static_cast<int>(buf.size());
        return buf[static_cast<std::size_t>(i)];
    }
    // fractional read, linear interpolation
    inline float tapf(double d) const {
        const int i = static_cast<int>(d);
        const float f = static_cast<float>(d - i);
        return tap(i) * (1.0f - f) + tap(i + 1) * f;
    }
};

} // namespace hem::dsp
