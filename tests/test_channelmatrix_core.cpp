// HEM ChannelMatrix - verification of the modular channel strip engine with real audio.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves (sines, noise and bursts through process(), measured on the output):
//   - every module switched off, every module on at neutral settings, and MASTER BYPASS all give the input bit for bit
//   - PRE: saturation raises harmonics with AMOUNT, ODD / EVEN / DENSE / EXTREME differ as named, -12 dBFS keeps its
//     level; HP / LP corners and 6 / 12 / 18 / 24 dB per octave slopes, RESONANCE, LOW BUMP
//   - EQ: each band lands its gain on its frequency, WIDE / NARROW / PARAM Q, SHELF / BELL
//   - DUAL DYNAMICS: each band works only on its side of FREQ (COMP, EXPAND, LIMIT), band OUTPUT, LISTEN
//   - COMPRESSOR: static curve, ratio, attack and release speeds, MIX, OUTPUT, the four characters, SIDECHAIN filter
//     and LISTEN
//   - GATE: FLOOR, THRESHOLD / CLOSE hysteresis, EXPAND 1:2, SIDECHAIN HP / LP and LINK
//   - INSERT (a test effect with latency): latency-aligned dry for MIX, BYPASS and the switched-off insert, M/S,
//     LISTEN
//   - EXT SIDECHAIN keys the dynamics (source, channel); STEREO / DUAL / M/S modes; the module order
//   - MASTER: faders, WIDTH, POLARITY, LIMITER ceiling, MONITOR, VU (0 VU = -18 dBFS), VU CAL, VU GR
//   - switching never clicks; every factory preset stays under 0 dBFS on a loud mix; process() never allocates; CPU
#include "AllocCounter.h"
#include "ChannelMatrixEngine.h"
#include "ChannelMatrixParams.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace hem::cmatrix;

namespace {
constexpr double kFs = 48000.0;
constexpr int kHostBlock = 512;

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(std::size_t n = 0) : l(n), r(n) {}
};

Stereo run(ChannelMatrixEngine& e, const Stereo& in, const Settings& s, const Stereo* sc = nullptr, InsertHook* hook = nullptr,
           std::uint64_t* allocs = nullptr) {
    Stereo out(in.l.size());
    std::uint64_t a = 0;
    for (std::size_t p = 0; p < in.l.size(); p += kHostBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kHostBlock, in.l.size() - p));
        const float* ip[2] = {in.l.data() + p, in.r.data() + p};
        float* op[2] = {out.l.data() + p, out.r.data() + p};
        const float* sp[2] = {sc ? sc->l.data() + p : nullptr, sc ? sc->r.data() + p : nullptr};
        hemtest::AllocScope scope;
        e.process(ip, op, 2, f, s, sc ? sp : nullptr, sc ? 2 : 0, hook);
        a += scope.count();
    }
    if (allocs) *allocs = a;
    return out;
}
Stereo runFresh(const Stereo& in, const Settings& s, const Stereo* sc = nullptr, InsertHook* hook = nullptr) {
    ChannelMatrixEngine e;
    e.prepare(kFs, 2);
    return run(e, in, s, sc, hook);
}

// every module off, limiter off, unity faders
Settings allOff() {
    Settings s;
    s.pre.enable = s.eq.enable = s.dual.enable = s.comp.enable = s.gate.enable = s.ins.enable = false;
    s.limiter = false;
    return s;
}
// one module on (with its default settings), everything else off
Settings only(int m) {
    Settings s = allOff();
    switch (m) {
    case kModPre: s.pre.enable = true; break;
    case kModEq: s.eq.enable = true; break;
    case kModDual: s.dual.enable = true; break;
    case kModComp: s.comp.enable = true; break;
    case kModGate: s.gate.enable = true; break;
    default: s.ins.enable = true; break;
    }
    return s;
}
// every module on but set so that it does nothing
Settings allNeutral() {
    Settings s;
    s.limiter = false;
    s.pre.satPct = 0.0;
    s.pre.hpHz = s.pre.lpHz = 0.0;
    s.pre.bump = 0;
    for (auto& b : s.eq.band) b.db = 0.0;
    for (auto& b : s.dual.band) {
        b.threshDb = 0.0;
        b.outDb = 0.0;
        b.type = kBandComp;
    }
    s.comp.ratio = 1.0;
    s.comp.outDb = 0.0;
    s.gate.floorDb = 0.0;
    return s;
}

Stereo sine(double hz, double dbfs, double seconds, double sideHz = 0.0, double sideDb = -200.0) {
    Stereo x(static_cast<std::size_t>(seconds * kFs));
    const double a = std::pow(10.0, dbfs / 20.0), as = std::pow(10.0, sideDb / 20.0);
    for (std::size_t i = 0; i < x.l.size(); ++i) {
        const double m = a * std::sin(2.0 * kPi * hz * static_cast<double>(i) / kFs);
        const double sd = sideHz > 0.0 ? as * std::sin(2.0 * kPi * sideHz * static_cast<double>(i) / kFs) : 0.0;
        x.l[i] = static_cast<float>(m + sd);
        x.r[i] = static_cast<float>(m - sd);
    }
    return x;
}
Stereo mix(const Stereo& a, const Stereo& b) {
    Stereo y(a.l.size());
    for (std::size_t i = 0; i < a.l.size(); ++i) {
        y.l[i] = a.l[i] + b.l[i];
        y.r[i] = a.r[i] + b.r[i];
    }
    return y;
}
Stereo noise(double seconds, double amp, unsigned seed = 5) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, amp);
    Stereo s(static_cast<std::size_t>(seconds * kFs));
    for (std::size_t i = 0; i < s.l.size(); ++i) {
        s.l[i] = static_cast<float>(std::clamp(nd(rng), -0.99, 0.99));
        s.r[i] = static_cast<float>(std::clamp(nd(rng), -0.99, 0.99));
    }
    return s;
}
// drum-like hits with a pluck, low noise and quiet gaps: musical program for the presets
Stereo music(double seconds, double gain = 1.0) {
    std::mt19937 rng(11);
    std::normal_distribution<double> nd(0.0, 1.0);
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s(n);
    double a = 0.0, b = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        a = 0.9 * a + 0.1 * nd(rng);
        b = 0.9 * b + 0.1 * nd(rng);
        const double t = static_cast<double>(i) / kFs, ph = std::fmod(t, 0.25);
        const double hit = 0.6 * std::exp(-ph * 25.0) * std::sin(2 * kPi * 50.0 * ph);
        const double pluck = 0.3 * std::exp(-ph * 9.0) * std::sin(2 * kPi * 660.0 * t);
        const double hat = 0.15 * std::exp(-std::fmod(t, 0.125) * 80.0) * nd(rng);
        s.l[i] = static_cast<float>(gain * (hit + pluck + hat + 0.08 * a));
        s.r[i] = static_cast<float>(gain * (hit * 0.9 + pluck * 0.6 + hat + 0.08 * b));
    }
    return s;
}

double peakDb(const std::vector<float>& v, std::size_t from = 0, std::size_t to = ~std::size_t(0)) {
    float p = 0.0f;
    for (std::size_t i = from; i < std::min(to, v.size()); ++i) p = std::max(p, std::abs(v[i]));
    return 20.0 * std::log10(std::max(static_cast<double>(p), 1e-15));
}
double rmsDb(const std::vector<float>& v, std::size_t from, std::size_t to) {
    double e = 0.0;
    for (std::size_t i = from; i < to; ++i) e += static_cast<double>(v[i]) * v[i];
    return 10.0 * std::log10(std::max(e / static_cast<double>(to - from), 1e-30));
}
// level of one frequency (single-bin DFT over whole cycles), dB re a full-scale sine
double toneDb(const std::vector<float>& v, double hz, std::size_t from, std::size_t len) {
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < len; ++i) {
        const double ph = 2.0 * kPi * hz * static_cast<double>(from + i) / kFs;
        re += v[from + i] * std::cos(ph);
        im += v[from + i] * std::sin(ph);
    }
    return 20.0 * std::log10(std::max(2.0 * std::sqrt(re * re + im * im) / static_cast<double>(len), 1e-15));
}
double gainAt(const Settings& s, double hz, double dbfs = -30.0) {
    const Stereo x = sine(hz, dbfs, 1.0);
    const Stereo y = runFresh(x, s);
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    return toneDb(y.l, hz, from, len) - toneDb(x.l, hz, from, len);
}
double harmonicDb(const std::vector<float>& v, double f0, int h) {
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    return toneDb(v, f0 * h, from, len) - toneDb(v, f0, from, len);
}
bool identical(const Stereo& a, const Stereo& b) {
    for (std::size_t i = 0; i < a.l.size(); ++i)
        if (a.l[i] != b.l[i] || a.r[i] != b.r[i]) return false;
    return true;
}
// largest sample-to-sample jump of a 100 Hz sine (a click shows as a jump far above the sine's own slope)
double maxJump(const std::vector<float>& v, std::size_t from, std::size_t to) {
    double j = 0.0;
    for (std::size_t i = from + 1; i < to; ++i) j = std::max(j, std::abs(static_cast<double>(v[i]) - v[i - 1]));
    return j;
}

// a test insert: gain x2 on both channels with a fixed latency, and a side-chain probe
struct TestInsert final : InsertHook {
    int lat = 100;
    double gain = 2.0;
    std::vector<double> ring = std::vector<double>(2 * 4096, 0.0);
    int pos = 0;
    double scSeen = 0.0;
    bool swap = false; // swap L/R (to prove M/S feeds the mid)
    int latency() const noexcept override { return lat; }
    void process(double* const* io, int frames, const double* const* sc) noexcept override {
        for (int i = 0; i < frames; ++i) {
            scSeen = std::max(scSeen, std::abs(sc[0][i]));
            for (int c = 0; c < 2; ++c) ring[static_cast<std::size_t>(c * 4096 + pos)] = io[c][i];
            const int rd = (pos - lat + 4096) % 4096;
            const double l = ring[static_cast<std::size_t>(rd)], r = ring[static_cast<std::size_t>(4096 + rd)];
            io[0][i] = gain * (swap ? r : l);
            io[1][i] = gain * (swap ? l : r);
            pos = (pos + 1) % 4096;
        }
    }
};
} // namespace

// ================================================================================================ identity
TEST(cm_off_neutral_and_bypass_are_bit_exact) {
    const Stereo x = noise(1.5, 0.1);
    const Stereo off = runFresh(x, allOff());
    INFO("all six modules switched off, limiter off: output %s the input", identical(off, x) ? "is bit for bit" : "DIFFERS from");
    CHECK(identical(off, x));
    const Stereo neu = runFresh(x, allNeutral());
    INFO("all six modules ON at neutral settings: output %s the input", identical(neu, x) ? "is bit for bit" : "DIFFERS from");
    CHECK(identical(neu, x));
    Settings b; // the factory default with MASTER BYPASS on
    b.bypass = true;
    const Stereo by = runFresh(x, b);
    INFO("factory default + MASTER BYPASS: output %s the input", identical(by, x) ? "is bit for bit" : "DIFFERS from");
    CHECK(identical(by, x));
    const Stereo def = runFresh(music(2.0, 1.6), Settings{});
    INFO("factory default on a loud mix (input peak %.1f dBFS): output peak %.2f dBFS", peakDb(music(2.0, 1.6).l), std::max(peakDb(def.l), peakDb(def.r)));
    CHECK(std::max(peakDb(def.l), peakDb(def.r)) <= -0.29);
}

// ================================================================================================ PRE
TEST(cm_pre_saturation) {
    const Stereo x = sine(1000.0, -12.0, 1.0);
    const char* names[4] = {"ODD", "EVEN", "DENSE", "EXTREME"};
    double h3at35 = 0.0, h2odd = 0.0, h2even = 0.0, h3even = 0.0;
    for (int t = 0; t < 4; ++t) {
        Settings s = only(kModPre);
        s.pre.satType = t;
        s.pre.satPct = 35.0;
        const Stereo y = runFresh(x, s);
        const double lvl = toneDb(y.l, 1000.0, 24000, 24000) - toneDb(x.l, 1000.0, 24000, 24000);
        const double h2 = harmonicDb(y.l, 1000.0, 2), h3 = harmonicDb(y.l, 1000.0, 3);
        INFO("%-7s 35 %%: -12 dBFS tone keeps its level (%+.2f dB), H2 %.1f dB, H3 %.1f dB", names[t], lvl, h2, h3);
        CHECK(std::abs(lvl) < 0.3);
        if (t == kSatOdd) {
            h3at35 = h3;
            h2odd = h2;
        }
        if (t == kSatEven) {
            h2even = h2;
            h3even = h3;
        }
    }
    CHECK(h2odd < -80.0);          // ODD: no even harmonics
    CHECK(h2even > -40.0);         // EVEN: a real 2nd harmonic
    CHECK(h2even > h3even);        // ... stronger than the 3rd
    Settings lo = only(kModPre), hi = only(kModPre);
    lo.pre.satPct = 10.0;
    hi.pre.satPct = 90.0;
    const double h3lo = harmonicDb(runFresh(x, lo).l, 1000.0, 3), h3hi = harmonicDb(runFresh(x, hi).l, 1000.0, 3);
    INFO("ODD H3 at AMOUNT 10 / 35 / 90 %%: %.1f / %.1f / %.1f dB", h3lo, h3at35, h3hi);
    CHECK(h3lo < h3at35 && h3at35 < h3hi);
    // anti-aliasing: a 7 kHz tone at 90 % ODD: the 9th harmonic (63 kHz) folds to 15 kHz. Compared with the same
    // curve run plainly sample by sample (no anti-aliasing).
    Settings a = only(kModPre);
    a.pre.satPct = 90.0;
    const Stereo x7 = sine(7000.0, -6.0, 1.0);
    const Stereo y7 = runFresh(x7, a);
    const double alias = toneDb(y7.l, 15000.0, 24000, 24000) - toneDb(y7.l, 7000.0, 24000, 24000);
    std::vector<float> naive(x7.l.size());
    const double k90 = 12.0 * std::pow(0.9, 1.5);
    for (std::size_t i = 0; i < naive.size(); ++i) naive[i] = static_cast<float>(std::tanh(k90 * x7.l[i]));
    const double aliasNaive = toneDb(naive, 15000.0, 24000, 24000) - toneDb(naive, 7000.0, 24000, 24000);
    INFO("7 kHz at 90 %% ODD: the 63 kHz harmonic folded to 15 kHz sits %.1f dB under the tone (plain curve: %.1f dB)", -alias, -aliasNaive);
    CHECK(alias < aliasNaive - 6.0 && alias < -35.0);
}

TEST(cm_pre_filters_and_bump) {
    const int dbPerOct[4] = {6, 12, 18, 24};
    for (int sl = 0; sl < 4; ++sl) {
        Settings s = only(kModPre);
        s.pre.satPct = 0.0;
        s.pre.hpHz = 400.0;
        s.pre.slope = sl;
        s.pre.reso = 0.7071;
        const double atC = gainAt(s, 400.0), oct2 = gainAt(s, 50.0) - gainAt(s, 100.0);
        INFO("HP 400 Hz %d dB/oct: %.2f dB at 400 Hz, %.1f dB per octave (50 vs 100 Hz)", dbPerOct[sl], atC, -oct2);
        CHECK(std::abs(-oct2 - dbPerOct[sl]) < 1.0);
        if (sl > 0) CHECK(std::abs(atC + 3.01) < 0.1);
    }
    Settings l = only(kModPre);
    l.pre.satPct = 0.0;
    l.pre.lpHz = 500.0;
    l.pre.slope = 3;
    l.pre.reso = 0.7071;
    const double lpC = gainAt(l, 500.0), lpO = gainAt(l, 4000.0) - gainAt(l, 2000.0);
    INFO("LP 500 Hz 24 dB/oct: %.2f dB at 500 Hz, %.1f dB per octave above (2 vs 4 kHz)", lpC, -lpO);
    CHECK(std::abs(lpC + 3.01) < 0.1);
    CHECK(std::abs(-lpO - 24.0) < 1.5);
    Settings r = only(kModPre);
    r.pre.satPct = 0.0;
    r.pre.hpHz = 400.0;
    r.pre.slope = 1;
    r.pre.reso = 2.0;
    const double peakR = gainAt(r, 420.0);
    INFO("HP 400 Hz 12 dB/oct, RESONANCE 2.0: %+.2f dB near the corner (0.7 gives -2.7)", peakR);
    CHECK(peakR > 4.0);
    Settings bump = only(kModPre);
    bump.pre.satPct = 0.0;
    bump.pre.bump = 2;
    const double b60 = gainAt(bump, 60.0);
    bump.pre.hpHz = 50.0;
    bump.pre.slope = 1;
    const double b70 = gainAt(bump, 70.0) - [&] {
        Settings nb = bump;
        nb.pre.bump = 0;
        return gainAt(nb, 70.0);
    }();
    INFO("LOW BUMP +4: %+.2f dB at 60 Hz with the HP off; %+.2f dB at 70 Hz (1.4 x HP 50 Hz) over the HP alone", b60, b70);
    CHECK(std::abs(b60 - 4.0) < 0.1);
    CHECK(std::abs(b70 - 4.0) < 0.2);
}

// ================================================================================================ EQ
TEST(cm_eq_bands) {
    const std::array<EqBand, 4> want{{{80.0, 6.0, 1.0, 1}, {300.0, -6.0, 1.0, 2}, {2500.0, 9.0, 1.0, 2}, {10000.0, -9.0, 1.0, 1}}};
    double g[4];
    for (std::size_t b = 0; b < 4; ++b) { // each band on its own
        Settings s = only(kModEq);
        for (auto& x : s.eq.band) x.db = 0.0;
        s.eq.band[b] = want[b];
        g[b] = gainAt(s, want[b].hz);
    }
    INFO("each band alone as a bell (LOW 80 Hz +6, LOW-MID 300 Hz -6, HIGH-MID 2.5 kHz +9, HIGH 10 kHz -9): %+.2f / %+.2f / %+.2f / %+.2f dB", g[0], g[1], g[2],
         g[3]);
    CHECK(std::abs(g[0] - 6.0) < 0.05 && std::abs(g[1] + 6.0) < 0.05 && std::abs(g[2] - 9.0) < 0.05 && std::abs(g[3] + 9.0) < 0.05);
    Settings w = only(kModEq), n = only(kModEq);
    w.eq.band = {{{100.0, 0.0, 0.7, 0}, {400.0, 8.0, 1.0, 0}, {2000.0, 0.0, 1.0, 2}, {12000.0, 0.0, 0.7, 0}}};
    n.eq.band = w.eq.band;
    n.eq.band[1].type = 1;
    const double wide = gainAt(w, 200.0), narrow = gainAt(n, 200.0);
    INFO("LOW-MID +8 dB at 400 Hz, one octave below: WIDE %+.2f dB, NARROW %+.2f dB", wide, narrow);
    CHECK(wide > 4.0 && narrow < 1.5);
    Settings sh = only(kModEq);
    sh.eq.band = {{{200.0, 6.0, 0.7, 0}, {250.0, 0.0, 1.0, 2}, {2000.0, 0.0, 1.0, 2}, {8000.0, -6.0, 0.7, 0}}};
    const double lowSh = gainAt(sh, 30.0), hiSh = gainAt(sh, 18000.0), mid = gainAt(sh, 1200.0);
    INFO("LOW SHELF +6 at 200 Hz: %+.2f dB at 30 Hz; HIGH SHELF -6 at 8 kHz: %+.2f dB at 18 kHz; 1.2 kHz %+.2f dB", lowSh, hiSh, mid);
    CHECK(std::abs(lowSh - 6.0) < 0.3 && std::abs(hiSh + 6.0) < 0.5 && std::abs(mid) < 0.6);
}

// ================================================================================================ DUAL DYNAMICS
TEST(cm_dual_dynamics) {
    const Stereo lowT = sine(80.0, -10.0, 1.5), highT = sine(8000.0, -10.0, 1.5);
    const Stereo both = mix(lowT, highT);
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    Settings s = only(kModDual);
    s.dual.band[0] = {kBandComp, 300.0, -30.0, false, 0.0};
    s.dual.band[1] = {kBandComp, 3000.0, 0.0, false, 0.0};
    Stereo y = runFresh(both, s);
    const double lowCut = toneDb(y.l, 80.0, from, len) - toneDb(both.l, 80.0, from, len);
    const double highKept = toneDb(y.l, 8000.0, from, len) - toneDb(both.l, 8000.0, from, len);
    INFO("BAND 1 COMP (under 300 Hz, -30 dB): 80 Hz tone at -10 dBFS turned down %.1f dB, 8 kHz tone %+.2f dB", -lowCut, highKept);
    CHECK(lowCut < -10.0 && std::abs(highKept) < 0.5);
    s.dual.band[0].threshDb = 0.0;
    s.dual.band[1] = {kBandComp, 3000.0, -30.0, false, 0.0};
    y = runFresh(both, s);
    const double lowKept = toneDb(y.l, 80.0, from, len) - toneDb(both.l, 80.0, from, len);
    const double highCut = toneDb(y.l, 8000.0, from, len) - toneDb(both.l, 8000.0, from, len);
    INFO("BAND 2 COMP (over 3 kHz, -30 dB): 8 kHz turned down %.1f dB, 80 Hz %+.2f dB", -highCut, lowKept);
    CHECK(highCut < -10.0 && std::abs(lowKept) < 0.5);
    // LIMIT holds the band at its threshold
    s.dual.band[1] = {kBandLimit, 3000.0, -20.0, false, 0.0};
    y = runFresh(highT, s);
    const double lim = toneDb(y.l, 8000.0, from, len);
    INFO("BAND 2 LIMIT at -20 dB: an 8 kHz tone at -10 dBFS comes out at %.1f dBFS", lim);
    CHECK(lim < -18.5 && lim > -22.0);
    // EXPAND turns a quiet band down
    s.dual.band[0] = {kBandExpand, 300.0, -20.0, false, 0.0};
    s.dual.band[1] = {kBandComp, 3000.0, 0.0, false, 0.0};
    const Stereo quiet = sine(80.0, -40.0, 1.5);
    y = runFresh(quiet, s);
    const double ex = toneDb(y.l, 80.0, from, len) - toneDb(quiet.l, 80.0, from, len);
    INFO("BAND 1 EXPAND at -20 dB: an 80 Hz tone at -40 dBFS goes down %.1f dB (1:2 -> about 20)", -ex);
    CHECK(ex < -14.0 && ex > -26.0);
    // band OUTPUT is a static level change of the band only
    s.dual.band[0] = {kBandComp, 300.0, 0.0, false, 6.0};
    y = runFresh(both, s);
    const double up = toneDb(y.l, 80.0, from, len) - toneDb(both.l, 80.0, from, len);
    const double hiSame = toneDb(y.l, 8000.0, from, len) - toneDb(both.l, 8000.0, from, len);
    INFO("BAND 1 OUTPUT +6 dB: 80 Hz %+.2f dB, 8 kHz %+.2f dB", up, hiSame);
    CHECK(std::abs(up - 6.0) < 0.3 && std::abs(hiSame) < 0.3);
    // LISTEN: only the band
    s.dual.band[0] = {kBandComp, 300.0, 0.0, true, 0.0};
    y = runFresh(both, s);
    const double lst = toneDb(y.l, 8000.0, from, len) - toneDb(y.l, 80.0, from, len);
    INFO("BAND 1 LISTEN: the 8 kHz tone is %.1f dB under the 80 Hz tone (the band only)", -lst);
    CHECK(lst < -60.0);
}

// ================================================================================================ COMPRESSOR
TEST(cm_compressor) {
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    const Stereo x = sine(1000.0, -6.0, 1.5);
    Settings s = only(kModComp);
    s.comp.threshDb = -26.0;
    s.comp.ratio = 4.0;
    s.comp.attackMs = 1.0;
    s.comp.scType = kScHp;
    s.comp.scHz = 20.0;
    const double out4 = toneDb(runFresh(x, s).l, 1000.0, from, len);
    s.comp.ratio = 20.0;
    const double out20 = toneDb(runFresh(x, s).l, 1000.0, from, len);
    INFO("VCA, threshold -26, 1 kHz at -6 dBFS: 4:1 -> %.2f dBFS (curve says -21.0), 20:1 -> %.2f dBFS (-25.0)", out4, out20);
    CHECK(std::abs(out4 + 21.0) < 1.0 && std::abs(out20 + 25.0) < 1.0);
    // MIX 50 % and OUTPUT +6
    s.comp.ratio = 20.0;
    s.comp.mixPct = 50.0;
    s.comp.outDb = 6.0;
    const double par = toneDb(runFresh(x, s).l, 1000.0, from, len);
    const double expect = 20.0 * std::log10(0.5 * std::pow(10.0, -6.0 / 20.0) + 0.5 * std::pow(10.0, out20 / 20.0)) + 6.0;
    INFO("MIX 50 %% + OUTPUT +6: %.2f dBFS (half dry + half compressed + 6 = %.2f)", par, expect);
    CHECK(std::abs(par - expect) < 0.3);
    // attack / release speed: a step from -40 to -6 dBFS
    Stereo step(static_cast<std::size_t>(1.0 * kFs));
    for (std::size_t i = 0; i < step.l.size(); ++i) {
        const double a = i < step.l.size() / 2 ? 0.5 : 0.01;
        step.l[i] = step.r[i] = static_cast<float>(a * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / kFs));
    }
    Settings fast = only(kModComp), slow = only(kModComp);
    fast.comp.threshDb = slow.comp.threshDb = -30.0;
    fast.comp.ratio = slow.comp.ratio = 10.0;
    fast.comp.scHz = slow.comp.scHz = 20.0;
    fast.comp.attackMs = 0.5;
    slow.comp.attackMs = 100.0;
    const std::size_t w0 = static_cast<std::size_t>(0.004 * kFs), w1 = static_cast<std::size_t>(0.012 * kFs);
    const double fA = peakDb(runFresh(step, fast).l, w0, w1), sA = peakDb(runFresh(step, slow).l, w0, w1);
    INFO("ATTACK: 4-12 ms after a loud start the peak is %.1f dBFS with 0.5 ms, %.1f dBFS with 100 ms", fA, sA);
    CHECK(sA - fA > 6.0);
    fast.comp.attackMs = slow.comp.attackMs = 1.0;
    fast.comp.releaseMs = 20.0;
    slow.comp.releaseMs = 1500.0;
    const std::size_t r0 = step.l.size() / 2 + static_cast<std::size_t>(0.15 * kFs), r1 = r0 + static_cast<std::size_t>(0.05 * kFs);
    const double fR = rmsDb(runFresh(step, fast).l, r0, r1), sR = rmsDb(runFresh(step, slow).l, r0, r1);
    INFO("RELEASE: 150 ms after the loud part ends the quiet part is at %.1f dB with 20 ms, %.1f dB with 1.5 s", fR, sR);
    CHECK(fR - sR > 6.0);
    // the four characters really differ
    const Stereo m = music(1.5);
    Settings c = only(kModComp);
    std::array<Stereo, 4> outs;
    for (int k = 0; k < 4; ++k) {
        c.comp.character = k;
        outs[static_cast<std::size_t>(k)] = runFresh(m, c);
    }
    double minDiff = 1e9;
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b) {
            const auto& A = outs[static_cast<std::size_t>(a)];
            const auto& B = outs[static_cast<std::size_t>(b)];
            double d = 0.0, e = 0.0;
            for (std::size_t i = 0; i < A.l.size(); ++i) {
                d += (static_cast<double>(A.l[i]) - B.l[i]) * (A.l[i] - B.l[i]);
                e += static_cast<double>(A.l[i]) * A.l[i];
            }
            minDiff = std::min(minDiff, 10.0 * std::log10(d / e));
        }
    INFO("VCA / FET / OPT / SOFT on music: the closest two still differ by %.1f dB (difference energy)", minDiff);
    CHECK(minDiff > -40.0);
    // SIDECHAIN HP: a loud 60 Hz tone stops pumping a quiet 2 kHz tone when the key is high-passed at 500 Hz
    const Stereo bass = mix(sine(60.0, -6.0, 1.5), sine(2000.0, -30.0, 1.5));
    Settings h = only(kModComp);
    h.comp.threshDb = -30.0;
    h.comp.ratio = 8.0;
    h.comp.scType = kScHp;
    h.comp.scHz = 20.0;
    h.comp.scQ = 0.7;
    const double noHp = toneDb(runFresh(bass, h).l, 2000.0, from, len);
    h.comp.scHz = 1000.0;
    const double withHp = toneDb(runFresh(bass, h).l, 2000.0, from, len);
    h.comp.scType = kScBell;
    h.comp.scHz = 60.0;
    h.comp.scQ = 2.0;
    const double bell = toneDb(runFresh(bass, h).l, 2000.0, from, len);
    INFO("SIDECHAIN: quiet 2 kHz under a loud 60 Hz: key HP 20 Hz -> %.1f dBFS, HP 1 kHz -> %.1f dBFS, BELL +12 at 60 Hz -> %.1f dBFS", noHp, withHp, bell);
    CHECK(withHp - noHp > 10.0 && bell < noHp - 3.0);
    // LISTEN = the key
    h.comp.scType = kScHp;
    h.comp.scHz = 1000.0;
    h.comp.listen = true;
    const Stereo k = runFresh(bass, h);
    const double lst = toneDb(k.l, 60.0, from, len) - toneDb(k.l, 2000.0, from, len);
    INFO("LISTEN with the key HP at 1 kHz: 60 Hz is %.1f dB under the 2 kHz tone (in the mix it was 24 dB over)", -lst);
    CHECK(lst < -20.0);
}

// ================================================================================================ GATE
TEST(cm_gate) {
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    Settings s = only(kModGate);
    s.gate.threshDb = -30.0;
    s.gate.closeDb = -36.0;
    s.gate.floorDb = -40.0;
    s.gate.scHp = false;
    const Stereo quiet = sine(1000.0, -45.0, 1.5), loud = sine(1000.0, -20.0, 1.5);
    const double q = toneDb(runFresh(quiet, s).l, 1000.0, from, len) + 45.0, l = toneDb(runFresh(loud, s).l, 1000.0, from, len) + 20.0;
    INFO("GATE threshold -30, FLOOR -40: a -45 dBFS tone is turned down %.1f dB, a -20 dBFS tone %+.2f dB", -q, l);
    CHECK(std::abs(q + 40.0) < 0.5 && std::abs(l) < 0.1);
    // hysteresis: -33 dBFS stays open once opened, but never opens from closed
    Stereo up(static_cast<std::size_t>(2.0 * kFs));
    for (std::size_t i = 0; i < up.l.size(); ++i) {
        const double a = i < up.l.size() / 2 ? std::pow(10.0, -20.0 / 20.0) : std::pow(10.0, -33.0 / 20.0);
        up.l[i] = up.r[i] = static_cast<float>(a * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / kFs));
    }
    const double held = toneDb(runFresh(up, s).l, 1000.0, static_cast<std::size_t>(1.5 * kFs), len) + 33.0;
    const double fromClosed = toneDb(runFresh(sine(1000.0, -33.0, 1.5), s).l, 1000.0, from, len) + 33.0;
    INFO("CLOSE -36 under THRESHOLD -30: a -33 dBFS tone after a loud one stays open (%+.1f dB), from silence it stays shut (%+.1f dB)", held, fromClosed);
    CHECK(std::abs(held) < 0.2 && fromClosed < -35.0);
    // EXPAND 1:2
    s.gate.expand = true;
    const double ex = toneDb(runFresh(sine(1000.0, -40.0, 1.5), s).l, 1000.0, from, len) + 40.0;
    INFO("EXPAND threshold -30: a -40 dBFS tone goes down %.1f dB (expected 10)", -ex);
    CHECK(std::abs(ex + 10.0) < 1.0);
    // SIDECHAIN HP: a loud 50 Hz hum no longer holds the gate open for quiet 3 kHz
    s.gate.expand = false;
    const Stereo hum = mix(sine(50.0, -20.0, 1.5), sine(3000.0, -45.0, 1.5));
    const double openByHum = toneDb(runFresh(hum, s).l, 3000.0, from, len) + 45.0;
    s.gate.scHp = true;
    s.gate.scHpHz = 500.0;
    const double shut = toneDb(runFresh(hum, s).l, 3000.0, from, len) + 45.0;
    INFO("SIDECHAIN HP 500 Hz: quiet 3 kHz over loud 50 Hz hum: key without HP %+.1f dB (hum opens the gate), with HP %+.1f dB", openByHum, shut);
    CHECK(std::abs(openByHum) < 0.3 && shut < -35.0);
    // SIDECHAIN LP: a loud 12 kHz tone no longer opens the gate when the key is low-passed at 2 kHz
    s.gate.scHp = false;
    s.gate.scLp = true;
    s.gate.scLpHz = 1500.0;
    const Stereo hiss = mix(sine(12000.0, -20.0, 1.5), sine(300.0, -45.0, 1.5));
    const double lp = toneDb(runFresh(hiss, s).l, 300.0, from, len) + 45.0;
    INFO("SIDECHAIN LP 1.5 kHz: quiet 300 Hz under a loud 12 kHz: %+.1f dB (the 12 kHz no longer opens it)", lp);
    CHECK(lp < -35.0);
    // LINK: the compressor's side-chain filter (HP 1 kHz) replaces the gate's own
    s.gate.scLp = false;
    s.gate.link = true;
    s.comp.scType = kScHp;
    s.comp.scHz = 1000.0;
    const double linked = toneDb(runFresh(hum, s).l, 3000.0, from, len) + 45.0;
    INFO("LINK (compressor key HP 1 kHz): the hum case gives %+.1f dB", linked);
    CHECK(linked < -35.0);
}

// ================================================================================================ INSERT
TEST(cm_insert_latency_mix_bypass_ms_listen) {
    const Stereo x = noise(1.0, 0.1);
    const int L = 100;
    const auto delayedBy = [&](const Stereo& y, double g, double* errOut) {
        double err = 0.0;
        for (std::size_t i = static_cast<std::size_t>(L); i < x.l.size(); ++i) {
            err = std::max(err, std::abs(y.l[i] - g * x.l[i - L]));
            err = std::max(err, std::abs(y.r[i] - g * x.r[i - L]));
        }
        *errOut = err;
        return err < 1e-6;
    };
    double e1 = 0, e2 = 0, e3 = 0, e4 = 0;
    {
        TestInsert t;
        const bool ok = delayedBy(runFresh(x, only(kModInsert), nullptr, &t), 2.0, &e1);
        INFO("insert (x2, latency %d): output = 2 x input %d samples late (max error %.2g)", L, L, e1);
        CHECK(ok);
    }
    {
        TestInsert t;
        Settings s = only(kModInsert);
        s.ins.dryWet = true;
        s.ins.mixPct = 50.0;
        const bool ok = delayedBy(runFresh(x, s, nullptr, &t), 1.5, &e2);
        INFO("DRY/WET on, MIX 50 %%: output = 1.5 x the input, dry and wet aligned (max error %.2g)", e2);
        CHECK(ok);
    }
    {
        TestInsert t;
        Settings s = only(kModInsert);
        s.ins.enable = false;
        const bool ok = delayedBy(runFresh(x, s, nullptr, &t), 1.0, &e3);
        INFO("INSERT switched off: the input, still %d samples late so the timing never jumps (max error %.2g)", L, e3);
        CHECK(ok);
    }
    {
        TestInsert t;
        Settings s; // the full default strip, bypassed
        s.bypass = true;
        const bool ok = delayedBy(runFresh(x, s, nullptr, &t), 1.0, &e4);
        INFO("MASTER BYPASS with the insert's latency: the input %d samples late, bit for bit (max error %.2g)", L, e4);
        CHECK(ok && e4 == 0.0);
    }
    {
        TestInsert t;
        t.swap = true; // a plug-in that swaps left and right: in M/S it only ever sees the mid, so nothing swaps
        Settings s = only(kModInsert);
        s.ins.mode = kModeMs;
        t.gain = 1.0;
        const Stereo y = runFresh(sine(500.0, -20.0, 1.0, 3000.0, -26.0), s, nullptr, &t);
        const Stereo ref = sine(500.0, -20.0, 1.0, 3000.0, -26.0);
        double err = 0.0;
        for (std::size_t i = static_cast<std::size_t>(L); i < y.l.size(); ++i) err = std::max(err, static_cast<double>(std::abs(y.l[i] - ref.l[i - L])));
        INFO("M/S: an L/R-swapping insert gets the mid only; the side passes untouched and aligned (max error %.2g)", err);
        CHECK(err < 1e-6);
    }
    {
        TestInsert t;
        Settings s = only(kModInsert);
        s.ins.listen = true;
        const Stereo y = runFresh(x, s, nullptr, &t);
        double err = 0.0;
        for (std::size_t i = static_cast<std::size_t>(L) + 2000; i < x.l.size(); ++i) err = std::max(err, static_cast<double>(std::abs(y.l[i] - x.l[i - L])));
        INFO("LISTEN: only what the insert changes (2x - 1x = 1x the input, max error %.2g)", err);
        CHECK(err < 1e-6);
    }
    {
        TestInsert t;
        Settings s = only(kModInsert);
        const Stereo key = sine(200.0, -6.0, 1.0);
        runFresh(x, s, &key, &t);
        const double mainSeen = t.scSeen;
        t.scSeen = 0.0;
        s.ins.scExt = true;
        s.keyHp = false;
        runFresh(x, s, &key, &t);
        INFO("insert SIDECHAIN: MAIN feeds it the strip (peak %.2f), EXT feeds it the side-chain input (peak %.2f, the key is 0.50)", mainSeen, t.scSeen);
        CHECK(std::abs(t.scSeen - 0.5012) < 0.01);
    }
}

// ================================================================================================ keys, modes, order
TEST(cm_external_key_modes_and_order) {
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    // EXT SIDECHAIN: a quiet tone ducks under a loud external key
    const Stereo x = sine(1000.0, -30.0, 1.5);
    const Stereo key = sine(100.0, -6.0, 1.5);
    Settings s = only(kModComp);
    s.comp.threshDb = -30.0;
    s.comp.ratio = 10.0;
    s.comp.scHz = 20.0;
    s.keyHp = false;
    const double inside = toneDb(runFresh(x, s, &key).l, 1000.0, from, len);
    s.keyExternal = true;
    const double ducked = toneDb(runFresh(x, s, &key).l, 1000.0, from, len);
    s.keyHp = true; // the key's own HP 100 Hz takes 3 dB off the 100 Hz key
    const double hpKey = toneDb(runFresh(x, s, &key).l, 1000.0, from, len);
    const double noBus = toneDb(runFresh(x, s).l, 1000.0, from, len);
    INFO("EXT SIDECHAIN: tone -30 dBFS, key -6 dBFS: Internal %.1f, External %.1f, External + FILTER HP %.1f, External with no bus %.1f dBFS",
         inside, ducked, hpKey, noBus);
    CHECK(ducked < inside - 15.0 && hpKey > ducked + 1.0 && std::abs(noBus - inside) < 0.01);
    // CHANNEL: a key only in the right channel ducks with R, not with L
    Stereo keyR = key;
    std::fill(keyR.l.begin(), keyR.l.end(), 0.0f);
    s.keyHp = false;
    s.keyChannel = kKeyL;
    const double withL = toneDb(runFresh(x, s, &keyR).l, 1000.0, from, len);
    s.keyChannel = kKeyR;
    const double withR = toneDb(runFresh(x, s, &keyR).l, 1000.0, from, len);
    INFO("key CHANNEL with the key on the right only: L %.1f dBFS (no ducking), R %.1f dBFS", withL, withR);
    CHECK(withL > withR + 15.0);
    // STEREO (linked) vs DUAL (unlinked): a loud left and a quiet right
    Stereo lr = sine(1000.0, -6.0, 1.5);
    for (auto& v : lr.r) v *= 0.05f;
    Settings st = only(kModComp);
    st.comp.threshDb = -20.0;
    st.comp.ratio = 10.0;
    st.comp.scHz = 20.0;
    const double rLinked = toneDb(runFresh(lr, st).r, 1000.0, from, len) - toneDb(lr.r, 1000.0, from, len);
    st.comp.mode = kModeDual;
    const double rDual = toneDb(runFresh(lr, st).r, 1000.0, from, len) - toneDb(lr.r, 1000.0, from, len);
    INFO("loud left, quiet right: STEREO turns the right down %.1f dB with the left, DUAL leaves it %.2f dB", -rLinked, rDual);
    CHECK(rLinked < -10.0 && std::abs(rDual) < 0.1);
    // M/S: the EQ in M/S changes the mid only
    Settings ms = only(kModEq);
    ms.eq.band = {{{100.0, 0.0, 0.7, 0}, {250.0, 0.0, 1.0, 2}, {2000.0, 12.0, 1.0, 2}, {12000.0, 0.0, 0.7, 0}}};
    ms.eq.mode = kModeMs;
    const Stereo msIn = sine(2000.0, -30.0, 1.0, 2000.0, -36.0); // mid and side both at 2 kHz
    const Stereo y = runFresh(msIn, ms);
    std::vector<float> midIn(msIn.l.size()), sideIn(msIn.l.size()), midOut(y.l.size()), sideOut(y.l.size());
    for (std::size_t i = 0; i < y.l.size(); ++i) {
        midIn[i] = 0.5f * (msIn.l[i] + msIn.r[i]);
        sideIn[i] = 0.5f * (msIn.l[i] - msIn.r[i]);
        midOut[i] = 0.5f * (y.l[i] + y.r[i]);
        sideOut[i] = 0.5f * (y.l[i] - y.r[i]);
    }
    const std::size_t f2 = static_cast<std::size_t>(0.5 * kFs), l2 = static_cast<std::size_t>(0.5 * kFs);
    const double midG = toneDb(midOut, 2000.0, f2, l2) - toneDb(midIn, 2000.0, f2, l2), sideG = toneDb(sideOut, 2000.0, f2, l2) - toneDb(sideIn, 2000.0, f2, l2);
    INFO("EQ in M/S, +12 dB at 2 kHz: mid %+.2f dB, side %+.3f dB", midG, sideG);
    CHECK(std::abs(midG - 12.0) < 0.3 && std::abs(sideG) < 0.01);
    // the module order is real: heavy EXTREME saturation before / after a -18 dB EQ cut
    Settings o = allOff();
    o.pre.enable = o.eq.enable = true;
    o.pre.satType = kSatExtreme;
    o.pre.satPct = 80.0;
    o.eq.band = {{{100.0, 0.0, 0.7, 0}, {250.0, 0.0, 1.0, 2}, {1000.0, -18.0, 0.5, 0}, {12000.0, 0.0, 0.7, 0}}};
    const Stereo t = sine(1000.0, -6.0, 1.0);
    const double h3preFirst = harmonicDb(runFresh(t, o).l, 1000.0, 3);
    o.order = {kModEq, kModPre, kModDual, kModComp, kModGate, kModInsert};
    const double h3eqFirst = harmonicDb(runFresh(t, o).l, 1000.0, 3);
    INFO("module order: PRE (EXTREME 80 %%) then a -18 dB EQ: H3 %.1f dB; EQ then PRE: H3 %.1f dB", h3preFirst, h3eqFirst);
    CHECK(std::abs(h3preFirst - h3eqFirst) > 6.0);
}

// ================================================================================================ MASTER
TEST(cm_master_section) {
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    const Stereo x = sine(1000.0, -20.0, 1.0);
    Settings s = allOff();
    s.inputGain = faderGainFromNorm(normFromFaderDb(6.0));
    s.outputGain = faderGainFromNorm(normFromFaderDb(-12.0));
    const double g = toneDb(runFresh(x, s).l, 1000.0, from, len) + 20.0;
    INFO("INPUT fader +6, OUTPUT fader -12: %+.3f dB (expected -6)", g);
    CHECK(std::abs(g + 6.0) < 0.01);
    CHECK(std::abs(faderDbFromNorm(normFromFaderDb(-18.0)) + 18.0) < 1e-9);
    CHECK(faderGainFromNorm(0.0) == 0.0);
    // WIDTH 0 = mono, 200 = side doubled
    const Stereo w = sine(500.0, -20.0, 1.0, 3000.0, -26.0);
    s = allOff();
    s.widthPct = 0.0;
    const Stereo mono = runFresh(w, s);
    double diff = 0.0;
    for (std::size_t i = 2000; i < mono.l.size(); ++i) diff = std::max(diff, static_cast<double>(std::abs(mono.l[i] - mono.r[i])));
    s.widthPct = 200.0;
    const Stereo wide = runFresh(w, s);
    std::vector<float> sd(wide.l.size()), sdIn(w.l.size());
    for (std::size_t i = 0; i < sd.size(); ++i) {
        sd[i] = 0.5f * (wide.l[i] - wide.r[i]);
        sdIn[i] = 0.5f * (w.l[i] - w.r[i]);
    }
    const double sideUp = toneDb(sd, 3000.0, from, len) - toneDb(sdIn, 3000.0, from, len);
    INFO("WIDTH 0 %%: left - right max %.2g (mono); WIDTH 200 %%: side %+.2f dB", diff, sideUp);
    CHECK(diff < 1e-6 && std::abs(sideUp - 6.02) < 0.05);
    // POLARITY
    s = allOff();
    s.polarity = true;
    const Stereo p = runFresh(x, s);
    double perr = 0.0;
    for (std::size_t i = 0; i < x.l.size(); ++i) perr = std::max(perr, static_cast<double>(std::abs(p.l[i] + x.l[i])));
    INFO("POLARITY: output = -input (max error %.2g)", perr);
    CHECK(perr < 1e-7);
    // LIMITER: a +6 dBFS signal is held at -0.3 dBFS
    s = allOff();
    s.limiter = true;
    const Stereo hot = noise(1.0, 0.8);
    Stereo hot6 = hot;
    for (auto* v : {&hot6.l, &hot6.r})
        for (auto& q : *v) q *= 2.0f;
    const Stereo lim = runFresh(hot6, s);
    const double lp = std::max(peakDb(lim.l), peakDb(lim.r));
    INFO("LIMITER on noise peaking at %.1f dBFS: output peak %.3f dBFS (ceiling -0.30)", peakDb(hot6.l), lp);
    CHECK(lp <= -0.299 && lp > -0.4);
    // MONITOR L / R / M / S
    s = allOff();
    const Stereo lr = mix(sine(500.0, -20.0, 1.0), sine(500.0, -20.0, 1.0, 3000.0, -20.0));
    const char* mon[6] = {"STEREO", "MONO", "L", "R", "M", "S"};
    for (int m = 1; m < 6; ++m) {
        s.monitor = m;
        const Stereo y = runFresh(lr, s);
        const double s3k = toneDb(y.l, 3000.0, from, len), s500 = toneDb(y.l, 500.0, from, len);
        double lrd = 0.0;
        for (std::size_t i = 4000; i < y.l.size(); ++i) lrd = std::max(lrd, static_cast<double>(std::abs(y.l[i] - y.r[i])));
        INFO("MONITOR %-6s: left = right %s, 500 Hz (mid) %.1f dBFS, 3 kHz (side) %.1f dBFS", mon[m], lrd < 1e-7 ? "yes" : "NO", s500, s3k);
        CHECK(lrd < 1e-7);
        if (m == kMonS) CHECK(s500 < -100.0 && s3k > -21.0);
        if (m == kMonM || m == kMonMono) CHECK(s3k < -100.0);
    }
    // VU: 0 VU = -18 dBFS sine (IN), VU CAL +4 reads +4, GR mode reads the reduction
    ChannelMatrixEngine e;
    e.prepare(kFs, 2);
    s = allOff();
    run(e, sine(1000.0, -18.0, 1.5), s);
    const double vu0 = e.vuDb();
    s.vuCalDb = 4.0;
    run(e, sine(1000.0, -18.0, 0.5), s);
    const double vu4 = e.vuDb();
    ChannelMatrixEngine eg;
    eg.prepare(kFs, 2);
    Settings gs = only(kModComp);
    gs.comp.threshDb = -30.0;
    gs.comp.ratio = 20.0;
    gs.comp.scHz = 20.0;
    gs.vuSource = kVuGr;
    run(eg, sine(1000.0, -10.0, 1.5), gs);
    const double vuGr = eg.vuDb();
    INFO("VU: -18 dBFS sine reads %+.2f VU, with VU CAL +4 %+.2f VU; GR source while compressing about 19 dB reads %+.1f VU", vu0, vu4, vuGr);
    CHECK(std::abs(vu0) < 0.1 && std::abs(vu4 - 4.0) < 0.1 && vuGr < -15.0 && vuGr > -22.0);
}

// ================================================================================================ no clicks
TEST(cm_switching_never_clicks) {
    // a 100 Hz sine at -6 dBFS: its own steepest step is 0.0065; a click would be far above that
    const Stereo x = sine(100.0, -6.0, 3.0);
    const double own = 2.0 * kPi * 100.0 / kFs * 0.5;
    ChannelMatrixEngine e;
    e.prepare(kFs, 2);
    Settings s;
    s.pre.satPct = 0.0;
    s.dual.enable = s.comp.enable = s.gate.enable = false;
    Stereo out(x.l.size());
    const auto chunk = [&](std::size_t a, std::size_t b) {
        Stereo part(b - a);
        std::copy(x.l.begin() + static_cast<long>(a), x.l.begin() + static_cast<long>(b), part.l.begin());
        std::copy(x.r.begin() + static_cast<long>(a), x.r.begin() + static_cast<long>(b), part.r.begin());
        const Stereo y = run(e, part, s);
        std::copy(y.l.begin(), y.l.end(), out.l.begin() + static_cast<long>(a));
    };
    const std::size_t step = static_cast<std::size_t>(0.25 * kFs);
    chunk(0, step);
    s.order = {kModGate, kModInsert, kModEq, kModPre, kModDual, kModComp}; // reorder
    chunk(step, 2 * step);
    s.eq.mode = kModeMs;                                                   // mode change
    chunk(2 * step, 3 * step);
    s.pre.enable = false;                                                  // module off
    chunk(3 * step, 4 * step);
    s.pre.slope = 3;
    s.pre.hpHz = 30.0;                                                     // HP on, slope change
    s.pre.enable = true;
    chunk(4 * step, 5 * step);
    s.monitor = kMonMono;                                                  // monitor change
    chunk(5 * step, 6 * step);
    s.bypass = true;                                                       // bypass
    chunk(6 * step, 7 * step);
    s.bypass = false;
    s.polarity = true;                                                     // polarity
    chunk(7 * step, x.l.size());
    const double j = maxJump(out.l, 1, out.l.size());
    INFO("reorder, M/S, module off / on, HP + slope, MONITOR, BYPASS, POLARITY on a 100 Hz sine: biggest step %.4f (the sine's own %.4f)", j, own);
    CHECK(j < 3.0 * own);
}

// ================================================================================================ presets, CPU, allocations
TEST(cm_presets_cpu_and_no_allocation) {
    const Stereo x = music(4.0, 1.6);
    INFO("loud mix: input peak %.1f dBFS", std::max(peakDb(x.l), peakDb(x.r)));
    for (int i = 0; i < kNumFactory; ++i) {
        const Settings s = settingsFromNorm([&] {
            auto p = defaultParams();
            const Snapshot sn = factorySnapshot(i);
            for (int k = 0; k < kSnapshotParams; ++k) p[static_cast<std::size_t>(k)] = sn[static_cast<std::size_t>(k)];
            return p;
        }().data());
        ChannelMatrixEngine e;
        e.prepare(kFs, 2);
        std::uint64_t allocs = 0;
        const auto t0 = std::chrono::steady_clock::now();
        const Stereo y = run(e, x, s, nullptr, nullptr, &allocs);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double pk = std::max(peakDb(y.l), peakDb(y.r));
        INFO("preset %-20s peak %.2f dBFS, %.1f %% CPU of real time, %llu allocations", kFactory[static_cast<std::size_t>(i)].name, pk, 100.0 * sec / 4.0,
             static_cast<unsigned long long>(allocs));
        CHECK(pk <= -0.29);
        CHECK(allocs == 0u);
    }
    // the knob laws round-trip through the parameters
    const Settings d = Settings{};
    const auto p = snapshotFromSettings(d);
    std::array<double, kNumParams> full = defaultParams();
    for (int k = 0; k < kSnapshotParams; ++k) full[static_cast<std::size_t>(k)] = p[static_cast<std::size_t>(k)];
    const Settings back = settingsFromNorm(full.data());
    INFO("default settings -> knobs -> settings: comp threshold %.2f, EQ high-mid %.2f dB @ %.0f Hz, gate close %.2f",
         back.comp.threshDb, back.eq.band[2].db, back.eq.band[2].hz, back.gate.closeDb);
    CHECK(std::abs(back.comp.threshDb - d.comp.threshDb) < 1e-9 && std::abs(back.eq.band[2].hz - d.eq.band[2].hz) < 1e-6);
    CHECK(indexFromOrder(orderFromIndex(517)) == 517);
}
