// HEM ConsoleCore - console channel strip engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ConsoleCoreEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::ccore {

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kChunk = 32;           // control rate: filter / EQ coefficients are re-made every 32 samples
constexpr double kSmoothMs = 25.0;   // knob smoothing of frequencies, gains and Q
constexpr double kGainMs = 15.0;     // LINE GAIN / OUTPUT / WIDTH smoothing
constexpr double kRampMs = 10.0;     // switch crossfades (PAD, POLARITY, THD on/off, EQ / DYN enable, SOLO, REVERSE, BYPASS)
constexpr double kStructMs = 4.0;    // signal order / routing changes: fade out, switch, fade in
constexpr double kBias = 0.2;        // preamp curve asymmetry (even harmonics)
constexpr double kNominalDriveDb = 35.0;
constexpr double kRefAmp = 0.5;      // ANALOG THD is calibrated on a -6 dBFS sine
constexpr double kKnee = 6.0;        // compressor soft knee, dB
constexpr double kGateHyst = 4.0;    // gate closes 4 dB under the threshold it opened at
constexpr double kVuRefDb = -18.0;   // 0 VU = -18 dBFS sine
constexpr double kKMin = 1e-3, kKMax = 20.0;

const double kTb = std::tanh(kBias);
const double kS2 = 1.0 - kTb * kTb;

double logCosh(double u) noexcept {
    const double a = std::abs(u);
    return a + std::log1p(std::exp(-2.0 * a)) - std::numbers::ln2;
}
// unity small-signal slope, k = stiffness (bigger = earlier, harder bend)
double curve(double x, double k) noexcept { return (std::tanh(k * x + kBias) - kTb) / (k * kS2); }
double curveInt(double x, double k) noexcept { return (logCosh(k * x + kBias) / k - x * kTb) / (k * kS2); }
double tableK(int i) noexcept { return kKMin * std::pow(kKMax / kKMin, i / 63.0); }
double onePole(double ms, double fs) noexcept { return 1.0 - std::exp(-1.0 / (ms * 0.001 * fs)); }
double dbToLin(double db) noexcept { return std::pow(10.0, db / 20.0); }
void toward(double& v, double target, double step) noexcept {
    if (v < target) v = std::min(target, v + step);
    else if (v > target) v = std::max(target, v - step);
}
void smooth(double& v, double target, double coef) noexcept {
    v += coef * (target - v);
    if (std::abs(target - v) < 1e-9) v = target;
}
} // namespace

double preampThdPct(double k, double amplitude) noexcept {
    if (k <= 0.0) return 0.0;
    constexpr int N = 256;
    std::array<double, N> y{};
    for (int n = 0; n < N; ++n) y[static_cast<std::size_t>(n)] = curve(amplitude * std::sin(2.0 * kPi * n / N), k);
    double h1 = 0.0, hs = 0.0;
    for (int h = 1; h <= 12; ++h) {
        double re = 0.0, im = 0.0;
        for (int n = 0; n < N; ++n) {
            re += y[static_cast<std::size_t>(n)] * std::cos(2.0 * kPi * h * n / N);
            im += y[static_cast<std::size_t>(n)] * std::sin(2.0 * kPi * h * n / N);
        }
        const double m2 = re * re + im * im;
        if (h == 1) h1 = m2;
        else hs += m2;
    }
    return h1 > 0.0 ? 100.0 * std::sqrt(hs / h1) : 0.0;
}

// ---------------------------------------------------------------------------------------------------------- filters
void Biquad::lowpass(double hz, double fs, double q) noexcept {
    const double w = 2.0 * kPi * std::clamp(hz, 10.0, 0.49 * fs) / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 - c) * 0.5 * n;
    b1 = (1.0 - c) * n;
    b2 = b0;
    a1 = -2.0 * c * n;
    a2 = (1.0 - a) * n;
}
void Biquad::highpass(double hz, double fs, double q) noexcept {
    const double w = 2.0 * kPi * std::clamp(hz, 5.0, 0.49 * fs) / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 + c) * 0.5 * n;
    b1 = -(1.0 + c) * n;
    b2 = b0;
    a1 = -2.0 * c * n;
    a2 = (1.0 - a) * n;
}
void Biquad::lowpass1(double hz, double fs) noexcept {
    const double t = std::tan(kPi * std::clamp(hz, 10.0, 0.49 * fs) / fs), n = 1.0 / (1.0 + t);
    b0 = t * n;
    b1 = b0;
    b2 = 0.0;
    a1 = (t - 1.0) * n;
    a2 = 0.0;
}
void Biquad::highpass1(double hz, double fs) noexcept {
    const double t = std::tan(kPi * std::clamp(hz, 5.0, 0.49 * fs) / fs), n = 1.0 / (1.0 + t);
    b0 = n;
    b1 = -n;
    b2 = 0.0;
    a1 = (t - 1.0) * n;
    a2 = 0.0;
}
void Biquad::lowShelf(double hz, double fs, double gainDb, double q) noexcept {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w);
    const double al = std::sin(w) / (2.0 * q), sa = 2.0 * std::sqrt(A) * al;
    const double n = 1.0 / ((A + 1.0) + (A - 1.0) * c + sa);
    b0 = A * ((A + 1.0) - (A - 1.0) * c + sa) * n;
    b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * c) * n;
    b2 = A * ((A + 1.0) - (A - 1.0) * c - sa) * n;
    a1 = -2.0 * ((A - 1.0) + (A + 1.0) * c) * n;
    a2 = ((A + 1.0) + (A - 1.0) * c - sa) * n;
}
void Biquad::highShelf(double hz, double fs, double gainDb, double q) noexcept {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w);
    const double al = std::sin(w) / (2.0 * q), sa = 2.0 * std::sqrt(A) * al;
    const double n = 1.0 / ((A + 1.0) - (A - 1.0) * c + sa);
    b0 = A * ((A + 1.0) + (A - 1.0) * c + sa) * n;
    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c) * n;
    b2 = A * ((A + 1.0) + (A - 1.0) * c - sa) * n;
    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c) * n;
    a2 = ((A + 1.0) - (A - 1.0) * c - sa) * n;
}
void Biquad::peak(double centreHz, double fs, double q, double gainDb) noexcept {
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
double Biquad::magnitudeDb(double f, double fs) const noexcept {
    const double w = 2.0 * kPi * f / fs;
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2.0 * w), s2 = std::sin(2.0 * w);
    const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2);
    const double dr = 1.0 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
    return 10.0 * std::log10(std::max((nr * nr + ni * ni) / std::max(dr * dr + di * di, 1e-300), 1e-300));
}

// ---------------------------------------------------------------------------------------------------------- engine
void ConsoleCoreEngine::prepare(double sampleRate, int channels) noexcept {
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    channels_ = std::clamp(channels, 1, kMaxChannels);
    gainCoef_ = onePole(kGainMs, fs_);
    rampStep_ = 1.0 / (kRampMs * 0.001 * fs_);
    dcR_ = std::exp(-2.0 * kPi * 5.0 / fs_);
    energyCoef_ = onePole(300.0, fs_);
    widthCoef_ = onePole(50.0, fs_);
    vuCoef_ = onePole(45.0, fs_); // two in series: 99 % of a step in 300 ms (VU ballistics)
    gateDetRel_ = std::exp(-1.0 / (0.010 * fs_));
    for (int i = 0; i < 64; ++i) thdTable_[static_cast<std::size_t>(i)] = preampThdPct(tableK(i), kRefAmp);
    reset();
}

void ConsoleCoreEngine::reset() noexcept {
    adaaPrev_ = {};
    dcX_ = {};
    dcY_ = {};
    hpS_ = {};
    lpS_ = {};
    eqS_ = {};
    keyEqS_ = {};
    sideHpS_ = {};
    sideLpS_ = {};
    lastDynOut_ = {};
    pre_ = {};
    compGr_ = gateGr_ = gateEnv_ = 0.0;
    gateOpen_ = false;
    eM_ = eS_ = 0.0;
    vuA_ = vuB_ = 0.0;
    structGain_ = 1.0;
    structPhase_ = 0;
    primed_ = false;
    chunkLeft_ = 0;
    for (auto& p : outPeak_) p.store(0.0f);
    compGrPeak_.store(0.0f);
    gateGrPeak_.store(0.0f);
    vuDb_.store(-60.0);
}

double ConsoleCoreEngine::thdToK(double thd) const noexcept {
    if (thd <= 0.0) return 0.0;
    if (thd <= thdTable_[0]) return tableK(0) * thd / std::max(thdTable_[0], 1e-12); // THD grows in proportion to k down here
    for (int i = 1; i < 64; ++i) {
        const double t1 = thdTable_[static_cast<std::size_t>(i)];
        if (thd <= t1) {
            const double t0 = thdTable_[static_cast<std::size_t>(i - 1)];
            const double f = (std::log(thd) - std::log(t0)) / std::max(std::log(t1) - std::log(t0), 1e-12);
            return std::exp(std::log(tableK(i - 1)) + f * (std::log(tableK(i)) - std::log(tableK(i - 1))));
        }
    }
    return kKMax;
}

double ConsoleCoreEngine::preampK(const Settings& s) const noexcept {
    const double k = thdToK(std::clamp(s.thdPct, 0.0, 10.0));
    return std::min(k * dbToLin(std::clamp(s.driveDb, 0.0, 60.0) - kNominalDriveDb), 200.0);
}

void ConsoleCoreEngine::updateCoefficients(const Settings& s, bool snap) noexcept {
    const double c = snap ? 1.0 : 1.0 - std::exp(-static_cast<double>(kChunk) / (kSmoothMs * 0.001 * fs_));
    const auto sm = [&](double& v, double target) {
        v += c * (target - v);
        if (std::abs(target - v) < 1e-9) v = target;
    };
    // preamp stiffness (held while THD fades out, so the fade is smooth)
    const double kTarget = preampK(s);
    if (kTarget > 0.0) {
        if (kNow_ <= 0.0) kNow_ = kTarget;
        else sm(kNow_, kTarget);
    }
    // FILTER: OFF at the end stops, else smoothed in log frequency
    const bool hpOn = s.hpHz > 0.0, lpOn = s.lpHz > 0.0;
    const int hpSec = s.extended ? 4 : 3, lpSec = s.extended ? 4 : 2; // filter orders
    if (hpOn) {
        const double t = std::log(std::clamp(s.hpHz, 20.0, 1000.0));
        if (!hpOn_ || snap || hpSections_ != hpSec) hpNow_ = t;
        else sm(hpNow_, t);
        const double f = std::exp(hpNow_);
        if (s.extended) {
            hpC_[0].highpass(f, fs_, 0.54119610);
            hpC_[1].highpass(f, fs_, 1.30656296);
        } else {
            hpC_[0].highpass1(f, fs_);      // 3rd-order Butterworth = 1st order + 2nd order (Q 1)
            hpC_[1].highpass(f, fs_, 1.0);
        }
        if (!hpOn_ || hpSections_ != hpSec)
            for (auto& ch : hpS_) for (auto& st : ch) st.clear();
        hpSections_ = hpSec;
    }
    hpOn_ = hpOn;
    if (lpOn) {
        const double t = std::log(std::clamp(s.lpHz, 1000.0, 20000.0));
        if (!lpOn_ || snap || lpSections_ != lpSec) lpNow_ = t;
        else sm(lpNow_, t);
        const double f = std::exp(lpNow_);
        if (s.extended) {
            lpC_[0].lowpass(f, fs_, 0.54119610);
            lpC_[1].lowpass(f, fs_, 1.30656296);
        } else {
            lpC_[0].lowpass(f, fs_, 0.70710678);
            lpC_[1].identity();
        }
        if (!lpOn_ || lpSections_ != lpSec)
            for (auto& ch : lpS_) for (auto& st : ch) st.clear();
        lpSections_ = lpSec;
    }
    lpOn_ = lpOn;
    // EQ
    const std::array<double, 4> hz{std::clamp(s.lfHz, 20.0, 500.0), std::clamp(s.lmfHz, 50.0, 1000.0), std::clamp(s.hmfHz, 500.0, 5000.0),
                                   std::clamp(s.hfHz, 5000.0, 20000.0)};
    const std::array<double, 4> db{std::clamp(s.lfDb, -18.0, 18.0), std::clamp(s.lmfDb, -18.0, 18.0), std::clamp(s.hmfDb, -18.0, 18.0),
                                   std::clamp(s.hfDb, -18.0, 18.0)};
    const std::array<double, 4> q{0.9, std::clamp(s.lmfQ, 0.3, 10.0), std::clamp(s.hmfQ, 0.3, 10.0), 0.9};
    for (std::size_t b = 0; b < 4; ++b) {
        if (snap || eqHz_[b] <= 0.0) {
            eqHz_[b] = std::log(hz[b]);
            eqDb_[b] = db[b];
            eqQ_[b] = std::log(q[b]);
        } else {
            sm(eqHz_[b], std::log(hz[b]));
            sm(eqDb_[b], db[b]);
            sm(eqQ_[b], std::log(q[b]));
        }
        const double f = std::exp(eqHz_[b]), g = eqDb_[b];
        double qq = std::exp(eqQ_[b]);
        if (s.eqCharB) qq *= 0.5 + std::abs(g) / 18.0; // proportional Q
        const bool active = std::abs(g) > 1e-6;
        if (!active) {
            eqC_[b].identity();
        } else if ((b == 0 && !s.lfBell) || (b == 3 && !s.hfBell)) {
            const double sq = s.eqCharB ? 1.1 : 0.70710678; // B: the shelf overshoots a little (a dip before the lift)
            if (b == 0) eqC_[b].lowShelf(f, fs_, g, sq);
            else eqC_[b].highShelf(f, fs_, g, sq);
        } else {
            eqC_[b].peak(f, fs_, qq, g);
        }
        if (active && !eqActive_[b])
            for (int ch = 0; ch < kMaxChannels; ++ch) {
                eqS_[static_cast<std::size_t>(ch)][b].clear();
                keyEqS_[static_cast<std::size_t>(ch)][b].clear();
            }
        eqActive_[b] = active;
    }
    // OUTPUT: PROTECT LOWS crossover (Linkwitz-Riley 24 dB/oct)
    if (snap) protectNow_ = std::log(std::clamp(s.protectLowsHz, 20.0, 500.0));
    else sm(protectNow_, std::log(std::clamp(s.protectLowsHz, 20.0, 500.0)));
    sideHp_[0].highpass(std::exp(protectNow_), fs_, 0.70710678);
    sideHp_[1] = sideHp_[0];
    sideLp_[0].lowpass(std::exp(protectNow_), fs_, 0.70710678);
    sideLp_[1] = sideLp_[0];
}

void ConsoleCoreEngine::runFilter(double* v, int ch) noexcept {
    for (int c = 0; c < ch; ++c) {
        double x = v[c];
        auto& hs = hpS_[static_cast<std::size_t>(c)];
        auto& ls = lpS_[static_cast<std::size_t>(c)];
        if (hpOn_) {
            x = hs[0].run(hpC_[0], x);
            x = hs[1].run(hpC_[1], x);
        }
        if (lpOn_) {
            x = ls[0].run(lpC_[0], x);
            if (lpSections_ == 4) x = ls[1].run(lpC_[1], x);
        }
        v[c] = x;
    }
}

void ConsoleCoreEngine::runEq(double* v, int ch, std::array<std::array<BiquadState, 4>, kMaxChannels>& st) noexcept {
    for (int c = 0; c < ch; ++c) {
        double x = v[c];
        for (std::size_t b = 0; b < 4; ++b)
            if (eqActive_[b]) x = st[static_cast<std::size_t>(c)][b].run(eqC_[b], x);
        v[c] = x;
    }
}

void ConsoleCoreEngine::runDynamics(double* v, int ch, const double* key, const Settings& s) noexcept {
    // ---- gate / expander (its key never uses the POST feedback tap)
    double gk = 0.0;
    for (int c = 0; c < ch; ++c) gk = std::max(gk, std::abs(key[c]));
    double ck = gk;
    if (routing_ == kRoutePost && !(extSc_)) {
        ck = 0.0;
        for (int c = 0; c < ch; ++c) ck = std::max(ck, std::abs(lastDynOut_[static_cast<std::size_t>(c)]));
    }
    double gateTarget = 0.0;
    const double range = std::clamp(s.gateRangeDb, 0.0, 60.0);
    if (range > 0.0) {
        gateEnv_ = std::max(gk, gateEnv_ * gateDetRel_);
        const double lg = 20.0 * std::log10(std::max(gateEnv_, 1e-9));
        const double t = std::clamp(s.gateThreshDb, -60.0, 0.0);
        if (s.gateExpand) {
            gateTarget = std::clamp(t - lg, 0.0, range); // 1:2 below the threshold
        } else {
            if (!gateOpen_ && lg > t) gateOpen_ = true;
            else if (gateOpen_ && lg < t - kGateHyst) gateOpen_ = false;
            gateTarget = gateOpen_ ? 0.0 : range;
        }
    }
    const double gAtt = std::exp(-1.0 / ((s.gateFast ? 0.1 : 2.0) * 0.001 * fs_));
    const double gRel = std::exp(-1.0 / (std::clamp(s.gateReleaseMs, 10.0, 2000.0) * 0.001 * fs_));
    const double gc = gateTarget < gateGr_ ? gAtt : gRel;
    gateGr_ = gc * gateGr_ + (1.0 - gc) * gateTarget;
    // ---- compressor: log-domain gain computer with a soft knee, smooth branching attack / release
    const double xdb = 20.0 * std::log10(std::max(ck, 1e-9));
    const double over = xdb - std::clamp(s.compThreshDb, -60.0, 0.0);
    const double slope = 1.0 - 1.0 / std::max(s.compRatio, 1.0);
    double target = 0.0;
    if (2.0 * over >= kKnee) target = slope * over;
    else if (2.0 * over > -kKnee) target = slope * (over + kKnee / 2.0) * (over + kKnee / 2.0) / (2.0 * kKnee);
    const double cAtt = std::exp(-1.0 / ((s.compFast ? 0.5 : 10.0) * 0.001 * fs_));
    const double cRel = std::exp(-1.0 / (std::clamp(s.compReleaseMs, 10.0, 2000.0) * 0.001 * fs_));
    const double cc = target > compGr_ ? cAtt : cRel;
    compGr_ = cc * compGr_ + (1.0 - cc) * target;
    const double g = dbToLin(-(compGr_ + gateGr_));
    for (int c = 0; c < ch; ++c) {
        const double y = v[c] * g;
        lastDynOut_[static_cast<std::size_t>(c)] = y;
        v[c] = dynMix_ == 1.0 ? y : v[c] + dynMix_ * (y - v[c]);
    }
}

void ConsoleCoreEngine::runOutput(double* v, int ch, const Settings& s) noexcept {
    if (ch == 2) {
        // WIDTH / MAX WIDTH above PROTECT LOWS
        const double m = 0.5 * (v[0] + v[1]), sd = 0.5 * (v[0] - v[1]);
        double wt = std::clamp(s.widthPct, 0.0, 200.0) / 100.0;
        if (s.maxWidth) wt = mwWidth_;
        smooth(width_, wt, widthCoef_);
        // PROTECT LOWS split of the side (Linkwitz-Riley 24 dB/oct). Widening adds (WIDTH - 1) x the high part;
        // narrowing fades the side toward its low part only. Both leave the lows as they were and meet seamlessly at
        // WIDTH 100 % (= the side untouched).
        double sHi = sideHpS_[0].run(sideHp_[0], sd);
        sHi = sideHpS_[1].run(sideHp_[1], sHi);
        double sLo = sideLpS_[0].run(sideLp_[0], sd);
        sLo = sideLpS_[1].run(sideLp_[1], sLo);
        eM_ += energyCoef_ * (m * m - eM_);
        eS_ += energyCoef_ * (sHi * sHi - eS_);
        const double mw = eS_ > 1e-12 ? std::clamp(std::sqrt(eM_ / eS_), 0.0, 2.0) : 2.0;
        mwWidth_ += widthCoef_ * (mw - mwWidth_);
        if (width_ != 1.0) {
            const double s2 = width_ >= 1.0 ? sd + (width_ - 1.0) * sHi : sLo + width_ * (sd - sLo);
            v[0] = m + s2;
            v[1] = m - s2;
        }
        // REVERSE: left <-> right
        toward(revMix_, s.reverse ? 1.0 : 0.0, rampStep_);
        if (revMix_ > 0.0) {
            const double l = v[0], r = v[1];
            v[0] = l + revMix_ * (r - l);
            v[1] = r + revMix_ * (l - r);
        }
    }
    smooth(outGain_, std::clamp(s.outputGain, 0.0, 8.0), gainCoef_);
    for (int c = 0; c < ch; ++c) v[c] *= outGain_;
}

void ConsoleCoreEngine::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, const float* const* sc,
                                int scChannels) noexcept {
    const int ch = std::clamp(channels, 1, kMaxChannels);
    if (!primed_) {
        updateCoefficients(s, true);
        lineGain_ = dbToLin(std::clamp(s.lineGainDb, -20.0, 20.0));
        outGain_ = std::clamp(s.outputGain, 0.0, 8.0);
        padGain_ = s.pad ? 0.1 : 1.0;
        polGain_ = s.polarity ? -1.0 : 1.0;
        thdMix_ = s.thdPct > 0.0 ? 1.0 : 0.0;
        kNow_ = preampK(s);
        eqMix_ = s.eqEnable ? 1.0 : 0.0;
        soloMix_ = s.eqSolo ? 1.0 : 0.0;
        dynMix_ = s.dynEnable ? 1.0 : 0.0;
        width_ = s.maxWidth ? 1.0 : std::clamp(s.widthPct, 0.0, 200.0) / 100.0;
        mwWidth_ = 1.0;
        revMix_ = s.reverse ? 1.0 : 0.0;
        by_ = s.bypass ? 1.0 : 0.0;
        order_ = s.order;
        split_ = s.filterSplit;
        eqToSc_ = s.eqToSc;
        extSc_ = s.extSc;
        routing_ = s.routing;
        for (int c = 0; c < kMaxChannels; ++c) {
            dcX_[static_cast<std::size_t>(c)] = curve(0.0, std::max(kNow_, kKMin));
            dcY_[static_cast<std::size_t>(c)] = dcX_[static_cast<std::size_t>(c)];
        }
        primed_ = true;
    }
    const bool haveSc = sc && scChannels > 0 && sc[0];
    const double structStep = 1.0 / (kStructMs * 0.001 * fs_);
    float pk[2] = {0.0f, 0.0f};
    double compPk = 0.0, gatePk = 0.0;
    const double vuRef = 2.0 / kPi * dbToLin(kVuRefDb);
    for (int i = 0; i < frames; ++i) {
        if (chunkLeft_ <= 0) {
            updateCoefficients(s, false);
            chunkLeft_ = kChunk;
        }
        --chunkLeft_;
        // structure changes: fade out, switch, fade in
        const bool structDiff = s.order != order_ || s.filterSplit != split_ || s.eqToSc != eqToSc_ || s.extSc != extSc_ || s.routing != routing_;
        if (structDiff && structPhase_ == 0) structPhase_ = 1;
        if (structPhase_ == 1) {
            structGain_ -= structStep;
            if (structGain_ <= 0.0) {
                structGain_ = 0.0;
                order_ = s.order;
                split_ = s.filterSplit;
                eqToSc_ = s.eqToSc;
                extSc_ = s.extSc;
                routing_ = s.routing;
                structPhase_ = 0;
            }
        } else if (structGain_ < 1.0) {
            structGain_ = std::min(1.0, structGain_ + structStep);
        }
        toward(by_, s.bypass ? 1.0 : 0.0, rampStep_);
        double dry[2] = {in[0][i], ch > 1 ? in[1][i] : 0.0};
        double v[2] = {dry[0], dry[1]};
        if (by_ < 1.0) {
            // ---- PREAMP
            smooth(lineGain_, dbToLin(std::clamp(s.lineGainDb, -20.0, 20.0)), gainCoef_);
            toward(padGain_, s.pad ? 0.1 : 1.0, rampStep_ * 0.9);
            toward(polGain_, s.polarity ? -1.0 : 1.0, 2.0 * rampStep_);
            toward(thdMix_, s.thdPct > 0.0 ? 1.0 : 0.0, rampStep_);
            const double gIn = lineGain_ * padGain_ * polGain_;
            for (int c = 0; c < ch; ++c) {
                double x = v[c] * gIn;
                auto& prev = adaaPrev_[static_cast<std::size_t>(c)];
                auto& dx_ = dcX_[static_cast<std::size_t>(c)];
                auto& dy_ = dcY_[static_cast<std::size_t>(c)];
                if (thdMix_ > 0.0) {
                    const double k = std::max(kNow_, kKMin);
                    const double d = x - prev;
                    const double sat = std::abs(d) > 1e-6 ? (curveInt(x, k) - curveInt(prev, k)) / d : curve(0.5 * (x + prev), k);
                    const double hp = sat - dx_ + dcR_ * dy_; // DC blocker (the curve's bias makes a little DC)
                    dx_ = sat;
                    dy_ = hp;
                    prev = x;
                    x = thdMix_ == 1.0 ? hp : x + thdMix_ * (hp - x);
                } else {
                    prev = x;
                    dx_ = curve(x, std::max(kNow_, kKMin));
                    dy_ = dx_;
                }
                v[c] = x;
                pre_[static_cast<std::size_t>(c)] = x;
            }
            // ---- the four blocks in the chosen order
            toward(eqMix_, s.eqEnable ? 1.0 : 0.0, rampStep_);
            toward(soloMix_, s.eqSolo ? 1.0 : 0.0, rampStep_);
            toward(dynMix_, s.dynEnable ? 1.0 : 0.0, rampStep_);
            for (int b : order_) {
                if (b == kBlockFilter) {
                    if (split_) runFilter(v, ch);
                } else if (b == kBlockEq) {
                    if (!split_) runFilter(v, ch);
                    if (!eqToSc_ && (eqMix_ > 0.0 || soloMix_ > 0.0)) {
                        double e[2] = {v[0], v[1]};
                        runEq(e, ch, eqS_);
                        for (int c = 0; c < ch; ++c) {
                            const double mixed = v[c] + eqMix_ * (e[c] - v[c]);
                            v[c] = mixed - soloMix_ * v[c];
                        }
                    }
                } else if (b == kBlockDynamics) {
                    if (dynMix_ > 0.0) {
                        double key[2] = {v[0], v[1]};
                        if (extSc_ && haveSc) {
                            key[0] = sc[0][i];
                            key[1] = scChannels > 1 && sc[1] ? sc[1][i] : key[0];
                        } else if (routing_ == kRoutePre) {
                            key[0] = pre_[0];
                            key[1] = pre_[1];
                        }
                        if (eqToSc_) runEq(key, ch, keyEqS_);
                        runDynamics(v, ch, key, s);
                    } else {
                        compGr_ = gateGr_ = 0.0;
                        gateOpen_ = false;
                        gateEnv_ = 0.0;
                    }
                    compPk = std::max(compPk, compGr_ * dynMix_);
                    gatePk = std::max(gatePk, gateGr_ * dynMix_);
                } else {
                    runOutput(v, ch, s);
                }
            }
        }
        double o[2];
        for (int c = 0; c < ch; ++c) {
            const double w = v[c] * structGain_;
            o[c] = by_ == 0.0 ? w : by_ == 1.0 ? dry[c] : w + by_ * (dry[c] - w);
            const float f = static_cast<float>(o[c]);
            out[c][i] = f;
            pk[c] = std::max(pk[c], std::abs(f));
        }
        // VU
        const double* vs = s.vuOut ? o : dry;
        const double r = ch > 1 ? 0.5 * (std::abs(vs[0]) + std::abs(vs[1])) : std::abs(vs[0]);
        vuA_ += vuCoef_ * (r - vuA_);
        vuB_ += vuCoef_ * (vuA_ - vuB_);
    }
    if (std::max(pk[0], pk[1]) > 1.0f) clip_.store(true, std::memory_order_relaxed);
    for (int c = 0; c < ch; ++c) {
        auto& a = outPeak_[static_cast<std::size_t>(c)];
        if (pk[c] > a.load(std::memory_order_relaxed)) a.store(pk[c], std::memory_order_relaxed);
    }
    if (compPk > compGrPeak_.load(std::memory_order_relaxed)) compGrPeak_.store(static_cast<float>(compPk), std::memory_order_relaxed);
    if (gatePk > gateGrPeak_.load(std::memory_order_relaxed)) gateGrPeak_.store(static_cast<float>(gatePk), std::memory_order_relaxed);
    vuDb_.store(vuB_ > 1e-9 ? 20.0 * std::log10(vuB_ / vuRef) : -60.0, std::memory_order_relaxed);
}

float ConsoleCoreEngine::takeOutputPeak(int ch) noexcept { return outPeak_[static_cast<std::size_t>(std::clamp(ch, 0, 1))].exchange(0.0f, std::memory_order_relaxed); }
float ConsoleCoreEngine::takeCompGrDb() noexcept { return compGrPeak_.exchange(0.0f, std::memory_order_relaxed); }
float ConsoleCoreEngine::takeGateGrDb() noexcept { return gateGrPeak_.exchange(0.0f, std::memory_order_relaxed); }

double ConsoleCoreEngine::eqMagnitudeDb(double f) const noexcept {
    double m = 0.0;
    for (std::size_t b = 0; b < 4; ++b)
        if (eqActive_[b]) m += eqC_[b].magnitudeDb(f, fs_);
    return m;
}

double ConsoleCoreEngine::filterMagnitudeDb(double f) const noexcept {
    double m = 0.0;
    if (hpOn_) m += hpC_[0].magnitudeDb(f, fs_) + hpC_[1].magnitudeDb(f, fs_);
    if (lpOn_) {
        m += lpC_[0].magnitudeDb(f, fs_);
        if (lpSections_ == 4) m += lpC_[1].magnitudeDb(f, fs_);
    }
    return m;
}

} // namespace hem::ccore
