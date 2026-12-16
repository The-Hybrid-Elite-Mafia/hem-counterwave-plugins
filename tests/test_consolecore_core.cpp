// HEM ConsoleCore - verification of the console channel strip engine with real audio.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves (sines, noise and bursts through process(), measured on the output):
//   - a neutral strip and MASTER BYPASS give the input bit for bit
//   - LINE GAIN / PAD / POLARITY are exact; ANALOG THD measures what the knob says; PRE DRIVE raises and lowers it
//     while the small-signal level stays put
//   - HP / LP corner frequencies and slopes (CLASSIC 18 / 12 dB per octave, EXTENDED 24 / 24); FILTER SPLIT moves them
//   - each EQ band lifts / cuts by its gain at its frequency; Q, SHELF / BELL, CHARACTER B, EQ SOLO, EQ ENABLE
//   - compressor static curve (threshold, ratio, inf:1), attack and release speeds, POST (feedback) and PRE taps,
//     EXT SC keying and EQ TO SC
//   - gate range, threshold, expander 1:2
//   - WIDTH 0 / 200 %, PROTECT LOWS, MAX WIDTH mono safety, REVERSE, OUTPUT fader marks
//   - SIGNAL ORDER really reorders the blocks
//   - VU reads 0 VU at -18 dBFS; clip lamp holds until reset
//   - the default and every factory preset stay under 0 dBFS on a loud mix; process() never allocates; CPU
#include "AllocCounter.h"
#include "ConsoleCoreEngine.h"
#include "ConsoleCoreParams.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace hem::ccore;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;
constexpr double kPi = std::numbers::pi;

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(std::size_t n = 0) : l(n), r(n) {}
};

Stereo run(ConsoleCoreEngine& e, const Stereo& in, const Settings& s, const Stereo* sc = nullptr, std::uint64_t* allocs = nullptr) {
    Stereo out(in.l.size());
    std::uint64_t a = 0;
    for (std::size_t p = 0; p < in.l.size(); p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.l.size() - p));
        const float* ip[2] = {in.l.data() + p, in.r.data() + p};
        float* op[2] = {out.l.data() + p, out.r.data() + p};
        const float* sp[2] = {sc ? sc->l.data() + p : nullptr, sc ? sc->r.data() + p : nullptr};
        hemtest::AllocScope scope;
        e.process(ip, op, 2, f, s, sc ? sp : nullptr, sc ? 2 : 0);
        a += scope.count();
    }
    if (allocs) *allocs = a;
    return out;
}
Stereo runFresh(const Stereo& in, const Settings& s, const Stereo* sc = nullptr) {
    ConsoleCoreEngine e;
    e.prepare(kFs, 2);
    return run(e, in, s, sc);
}

// everything neutral: no THD, filters off, dynamics off, EQ off, width 100 %, unity gains
Settings neutral() {
    Settings s;
    s.thdPct = 0.0;
    s.hpHz = s.lpHz = 0.0;
    s.dynEnable = false;
    s.eqEnable = false;
    s.lfDb = s.lmfDb = s.hmfDb = s.hfDb = 0.0;
    s.widthPct = 100.0;
    s.outputGain = 1.0;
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

double peakDb(const std::vector<float>& v, std::size_t from, std::size_t to) {
    float p = 0.0f;
    for (std::size_t i = from; i < std::min(to, v.size()); ++i) p = std::max(p, std::abs(v[i]));
    return 20.0 * std::log10(std::max(static_cast<double>(p), 1e-15));
}
// level of one frequency (single-bin DFT, whole number of cycles), dB re a full-scale sine
double toneDb(const std::vector<float>& v, double hz, std::size_t from, std::size_t len) {
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < len; ++i) {
        const double ph = 2.0 * kPi * hz * static_cast<double>(from + i) / kFs;
        re += v[from + i] * std::cos(ph);
        im += v[from + i] * std::sin(ph);
    }
    return 20.0 * std::log10(std::max(2.0 * std::sqrt(re * re + im * im) / static_cast<double>(len), 1e-15));
}
// gain of the strip at one frequency: a 1 s sine at -20 dBFS, measured over the last 0.5 s
double gainAt(const Settings& s, double hz) {
    const Stereo x = sine(hz, -20.0, 1.0);
    const Stereo y = runFresh(x, s);
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    return toneDb(y.l, hz, from, len) - toneDb(x.l, hz, from, len);
}
double thdOf(const std::vector<float>& v, double f0, std::size_t from, std::size_t len) {
    const double h1 = std::pow(10.0, toneDb(v, f0, from, len) / 20.0);
    double hs = 0.0;
    for (int h = 2; h <= 12; ++h) hs += std::pow(std::pow(10.0, toneDb(v, f0 * h, from, len) / 20.0), 2.0);
    return 100.0 * std::sqrt(hs) / h1;
}
} // namespace

TEST(cc_neutral_strip_and_bypass_are_bit_exact) {
    const Stereo x = noise(2.0, 0.2);
    const Stereo y = runFresh(x, neutral());
    bool same = true;
    for (std::size_t i = 0; i < x.l.size(); ++i) same = same && y.l[i] == x.l[i] && y.r[i] == x.r[i];
    INFO("neutral strip (THD 0, filters OFF, dynamics + EQ off, width 100 %%, 0 dB): output == input for all %zu samples: %s", x.l.size(),
         same ? "yes" : "no");
    CHECK(same);
    Settings b; // the factory default with MASTER BYPASS on
    b.bypass = true;
    const Stereo z = runFresh(x, b);
    bool sameB = true;
    for (std::size_t i = 0; i < x.l.size(); ++i) sameB = sameB && z.l[i] == x.l[i] && z.r[i] == x.r[i];
    INFO("MASTER BYPASS on the default settings: bit exact: %s", sameB ? "yes" : "no");
    CHECK(sameB);
}

TEST(cc_preamp_gain_pad_polarity_thd_drive) {
    Settings s = neutral();
    s.lineGainDb = 6.0;
    const double g6 = gainAt(s, 1000.0);
    s.lineGainDb = -12.5;
    const double g125 = gainAt(s, 1000.0);
    s = neutral();
    s.pad = true;
    const double gPad = gainAt(s, 1000.0);
    INFO("LINE GAIN +6 -> %+.3f dB, -12.5 -> %+.3f dB; PAD -> %+.3f dB", g6, g125, gPad);
    CHECK_NEAR(g6, 6.0, 0.01);
    CHECK_NEAR(g125, -12.5, 0.01);
    CHECK_NEAR(gPad, -20.0, 0.01);
    s = neutral();
    s.polarity = true;
    const Stereo x = noise(0.5, 0.2);
    const Stereo y = runFresh(x, s);
    bool inv = true;
    for (std::size_t i = 4800; i < x.l.size(); ++i) inv = inv && y.l[i] == -x.l[i];
    INFO("POLARITY: output = -input after the 10 ms switch ramp: %s", inv ? "yes" : "no");
    CHECK(inv);
    // ANALOG THD at the calibration point: 1 kHz, -6 dBFS, PRE DRIVE 35 dB
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    for (double t : {1.0, 3.0, 10.0}) {
        s = neutral();
        s.thdPct = t;
        const Stereo yt = runFresh(sine(1000.0, -6.0, 1.0), s);
        const double m = thdOf(yt.l, 1000.0, from, len);
        INFO("ANALOG THD %.0f %% -> measured %.2f %% (1 kHz, -6 dBFS)", t, m);
        CHECK(std::abs(m - t) < 0.05 * t + 0.05);
    }
    s = neutral();
    s.thdPct = 1.5;
    double thd[3], lvl[3];
    const double drives[3] = {15.0, 35.0, 55.0};
    for (int k = 0; k < 3; ++k) {
        s.driveDb = drives[k];
        const Stereo yt = runFresh(sine(1000.0, -6.0, 1.0), s);
        thd[k] = thdOf(yt.l, 1000.0, from, len);
        const Stereo yq = runFresh(sine(1000.0, -50.0, 1.0), s);
        lvl[k] = toneDb(yq.l, 1000.0, from, len) + 50.0;
    }
    INFO("PRE DRIVE 15 / 35 / 55 dB with THD 1.5 %%: THD %.3f / %.2f / %.1f %%; a -50 dBFS sine comes out at %+.3f / %+.3f / %+.3f dB",
         thd[0], thd[1], thd[2], lvl[0], lvl[1], lvl[2]);
    CHECK(thd[0] < 0.3 * thd[1] && thd[2] > 3.0 * thd[1]);
    CHECK(std::abs(lvl[0]) < 0.05 && std::abs(lvl[1]) < 0.05 && std::abs(lvl[2]) < 0.3);
}

TEST(cc_filters_corner_and_slope) {
    Settings s = neutral();
    s.hpHz = 100.0;
    const double c3 = gainAt(s, 100.0), c3o = gainAt(s, 25.0);
    s.extended = true;
    const double e3 = gainAt(s, 100.0), e3o = gainAt(s, 25.0);
    s = neutral();
    s.lpHz = 5000.0;
    const double l3 = gainAt(s, 5000.0), l3o = gainAt(s, 20000.0);
    s.extended = true;
    const double le3 = gainAt(s, 5000.0), le3o = gainAt(s, 20000.0);
    const double pass = gainAt(s, 500.0);
    INFO("HP 100 Hz CLASSIC: %.2f dB at 100 Hz, %.1f dB two octaves down (18 dB/oct = -36); EXTENDED %.2f / %.1f (24 dB/oct = -48)", c3, c3o, e3, e3o);
    INFO("LP 5 kHz CLASSIC: %.2f dB at 5 kHz, %.1f dB at 20 kHz (12 dB/oct = -24); EXTENDED %.2f / %.1f; passband 500 Hz %+.3f dB", l3, l3o, le3, le3o, pass);
    CHECK_NEAR(c3, -3.01, 0.1);
    CHECK_NEAR(e3, -3.01, 0.1);
    CHECK_NEAR(l3, -3.01, 0.15);
    CHECK_NEAR(le3, -3.01, 0.15);
    CHECK(c3o < -33.0 && c3o > -39.0);
    CHECK(e3o < -45.0 && e3o > -51.0);
    CHECK(l3o < -21.0);
    CHECK(le3o < -42.0);
    CHECK(std::abs(pass) < 0.05);
    // FILTER SPLIT OFF: the filters move from their own block into the EQ block. With the order E > D > F > O and a
    // compressor, a 60 Hz rumble under HP 200 Hz either reaches the compressor (split ON: filter after dynamics) or not.
    Settings f = neutral();
    f.hpHz = 200.0;
    f.dynEnable = true;
    f.gateRangeDb = 0.0;
    f.compThreshDb = -40.0;
    f.compRatio = 10.0;
    f.order = {kBlockEq, kBlockDynamics, kBlockFilter, kBlockOutput};
    Stereo x = sine(60.0, -6.0, 1.5, 0.0);
    const Stereo tone = sine(2000.0, -30.0, 1.5);
    for (std::size_t i = 0; i < x.l.size(); ++i) {
        x.l[i] += tone.l[i];
        x.r[i] += tone.r[i];
    }
    const Stereo ySplit = runFresh(x, f);
    f.filterSplit = false;
    const Stereo yIn = runFresh(x, f);
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    const double t1 = toneDb(ySplit.l, 2000.0, from, len), t2 = toneDb(yIn.l, 2000.0, from, len);
    INFO("FILTER SPLIT: 2 kHz tone under a loud 60 Hz rumble: split ON (HP after the compressor) %.1f dB, OFF (HP in the EQ, before it) %.1f dB", t1, t2);
    CHECK(t2 > t1 + 10.0);
}

TEST(cc_eq_bands_q_shapes_character_solo) {
    Settings s = neutral();
    s.eqEnable = true;
    s.lfBell = true;
    s.lfHz = 100.0;
    s.lfDb = 6.0;
    const double lf = gainAt(s, 100.0);
    s = neutral();
    s.eqEnable = true;
    s.lmfHz = 400.0;
    s.lmfDb = -9.0;
    s.lmfQ = 2.0;
    const double lmf = gainAt(s, 400.0);
    s = neutral();
    s.eqEnable = true;
    s.hmfHz = 2000.0;
    s.hmfDb = 12.0;
    s.hmfQ = 0.7;
    const double hmfWide = gainAt(s, 1000.0), hmf = gainAt(s, 2000.0);
    s.hmfQ = 5.0;
    const double hmfNarrow = gainAt(s, 1000.0);
    s = neutral();
    s.eqEnable = true;
    s.hfBell = true;
    s.hfHz = 12000.0;
    s.hfDb = 5.0;
    const double hf = gainAt(s, 12000.0);
    INFO("bells at their centres: LF +6 -> %+.2f, LMF -9 -> %+.2f, HMF +12 -> %+.2f, HF +5 (12 kHz) -> %+.2f dB", lf, lmf, hmf, hf);
    INFO("HMF +12 dB at 2 kHz measured one octave away: Q 0.7 %+.2f dB, Q 5 %+.2f dB", hmfWide, hmfNarrow);
    CHECK_NEAR(lf, 6.0, 0.05);
    CHECK_NEAR(lmf, -9.0, 0.05);
    CHECK_NEAR(hmf, 12.0, 0.05);
    CHECK_NEAR(hf, 5.0, 0.1);
    CHECK(hmfWide > hmfNarrow + 4.0);
    // shelves: LF shelf 100 Hz +6 -> +6 at 25 Hz; HF shelf 8 kHz -6 -> -6 at 20 kHz
    s = neutral();
    s.eqEnable = true;
    s.lfHz = 100.0;
    s.lfDb = 6.0;
    const double lowShelf = gainAt(s, 25.0), lowShelfUp = gainAt(s, 2000.0);
    s = neutral();
    s.eqEnable = true;
    s.hfHz = 8000.0;
    s.hfDb = -6.0;
    const double hiShelf = gainAt(s, 20000.0), hiShelfDown = gainAt(s, 500.0);
    INFO("LF SHELF 100 Hz +6: %+.2f dB at 25 Hz, %+.2f at 2 kHz; HF SHELF 8 kHz -6: %+.2f dB at 20 kHz, %+.2f at 500 Hz", lowShelf, lowShelfUp, hiShelf,
         hiShelfDown);
    CHECK(lowShelf > 5.5 && std::abs(lowShelfUp) < 0.1);
    CHECK(hiShelf < -5.0 && std::abs(hiShelfDown) < 0.1);
    // CHARACTER B: proportional Q (narrower at big gains) and a shelf that dips before it lifts
    s = neutral();
    s.eqEnable = true;
    s.hmfHz = 2000.0;
    s.hmfDb = 15.0;
    s.hmfQ = 1.0;
    const double aOct = gainAt(s, 1000.0);
    s.eqCharB = true;
    const double bOct = gainAt(s, 1000.0);
    s = neutral();
    s.eqEnable = true;
    s.lfHz = 100.0;
    s.lfDb = 9.0;
    const double aDip = gainAt(s, 300.0);
    s.eqCharB = true;
    const double bDip = gainAt(s, 300.0);
    INFO("CHARACTER A vs B: HMF +15 dB one octave away %+.2f vs %+.2f dB; LF shelf +9 at 300 Hz %+.2f vs %+.2f dB", aOct, bOct, aDip, bDip);
    CHECK(bOct < aOct - 1.0);
    CHECK(bDip < aDip - 0.3);
    // EQ SOLO = only what the EQ adds: the output is EQ(x) - x
    s = neutral();
    s.eqEnable = true;
    s.hmfHz = 2000.0;
    s.hmfDb = 6.0;
    s.eqSolo = true;
    const double soloAt = gainAt(s, 2000.0), soloOff = gainAt(s, 100.0);
    INFO("EQ SOLO, HMF +6 dB: %+.2f dB at 2 kHz (expected 20log10(2-1) = 0.0), %+.1f dB at 100 Hz (the bell's far skirt only)", soloAt, soloOff);
    CHECK_NEAR(soloAt, 0.0, 0.1);
    CHECK(soloOff < -20.0);
    s.eqSolo = false;
    s.eqEnable = false;
    const double offAt = gainAt(s, 2000.0);
    INFO("EQ ENABLE off: %+.4f dB at 2 kHz", offAt);
    CHECK(std::abs(offAt) < 0.001);
}

TEST(cc_compressor_curve_times_taps_sidechain) {
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), to = static_cast<std::size_t>(1.5 * kFs);
    Settings s = neutral();
    s.dynEnable = true;
    s.gateRangeDb = 0.0;
    s.compThreshDb = -24.0;
    s.compRatio = 4.0;
    const Stereo x = sine(1000.0, -6.0, 1.5);
    const double out4 = peakDb(runFresh(x, s).l, from, to);
    s.compRatio = 1e9;
    const double outInf = peakDb(runFresh(x, s).l, from, to);
    s.compRatio = 2.0;
    s.compThreshDb = -12.0;
    const double out2 = peakDb(runFresh(x, s).l, from, to);
    INFO("-6 dBFS sine: THR -24 4:1 -> %.2f dBFS (curve: -19.5); inf:1 -> %.2f (-24); THR -12 2:1 -> %.2f (-9.0)", out4, outInf, out2);
    CHECK_NEAR(out4, -19.5, 0.4);
    CHECK_NEAR(outInf, -24.0, 0.4);
    CHECK_NEAR(out2, -9.0, 0.4);
    s.compRatio = 4.0;
    s.compThreshDb = -60.0;
    const Stereo quiet = sine(1000.0, -40.0, 1.5);
    s.compThreshDb = -24.0;
    const double below = peakDb(runFresh(quiet, s).l, from, to);
    INFO("a -40 dBFS sine under THR -24: %.3f dBFS (untouched)", below);
    CHECK_NEAR(below, -40.0, 0.02);
    // attack: a step from -40 to -6 dBFS; how much is caught 2 ms after it
    Stereo step = sine(1000.0, -40.0, 1.0);
    for (std::size_t i = static_cast<std::size_t>(0.5 * kFs); i < step.l.size(); ++i) step.l[i] = step.r[i] = step.l[i] * 50.0f;
    const std::size_t a0 = static_cast<std::size_t>(0.502 * kFs), a1 = static_cast<std::size_t>(0.504 * kFs);
    s.compFast = true;
    const double fastPk = peakDb(runFresh(step, s).l, a0, a1);
    s.compFast = false;
    const double slowPk = peakDb(runFresh(step, s).l, a0, a1);
    INFO("2-4 ms after a 34 dB jump: FAST ATTACK on %.1f dBFS, off %.1f dBFS (steady state -19.5)", fastPk, slowPk);
    CHECK(fastPk < slowPk - 3.0);
    // release: the step back down; how far the gain has recovered 100 ms later
    Stereo drop = sine(1000.0, -6.0, 1.5);
    for (std::size_t i = static_cast<std::size_t>(1.0 * kFs); i < drop.l.size(); ++i) drop.l[i] = drop.r[i] = drop.l[i] / 50.0f;
    const std::size_t r0 = static_cast<std::size_t>(1.10 * kFs), r1 = static_cast<std::size_t>(1.11 * kFs);
    s.compFast = true;
    s.compReleaseMs = 30.0;
    const double relFast = peakDb(runFresh(drop, s).l, r0, r1);
    s.compReleaseMs = 1000.0;
    const double relSlow = peakDb(runFresh(drop, s).l, r0, r1);
    INFO("100 ms after the level drops to -40 dBFS: RELEASE 30 ms -> %.1f dBFS, 1000 ms -> %.1f dBFS", relFast, relSlow);
    CHECK(relFast > -40.5 && relSlow < relFast - 6.0);
    // ROUTING POST = feedback: softer (4:1 acts like 1.75:1); PRE = the key ignores what the EQ did
    s.compReleaseMs = 120.0;
    s.routing = kRoutePost;
    const double post = peakDb(runFresh(x, s).l, from, to);
    s.routing = kRoutePre;
    s.eqEnable = true;
    s.hmfHz = 1000.0;
    s.hmfDb = 12.0;
    s.order = {kBlockFilter, kBlockEq, kBlockDynamics, kBlockOutput};
    const double pre = peakDb(runFresh(x, s).l, from, to);
    s.routing = kRouteIns;
    const double ins = peakDb(runFresh(x, s).l, from, to);
    INFO("ROUTING POST (feedback) -> %.2f dBFS (expected -24 + 18 / 1.75 = -13.7); EQ +12 dB before the compressor: PRE key %.2f, INS key %.2f", post, pre,
         ins);
    CHECK_NEAR(post, -13.7, 0.6);
    CHECK(pre > ins + 6.0);
    // EXT SC: a quiet tone is ducked by a loud key on the side-chain input; EQ TO SC: the EQ shapes the key, not the audio
    Settings e = neutral();
    e.dynEnable = true;
    e.gateRangeDb = 0.0;
    e.compThreshDb = -30.0;
    e.compRatio = 10.0;
    e.extSc = true;
    const Stereo music = sine(500.0, -20.0, 1.5);
    const Stereo key = sine(60.0, -6.0, 1.5);
    const double ducked = peakDb(runFresh(music, e, &key).l, from, to);
    const double noKey = peakDb(runFresh(music, e).l, from, to);
    INFO("EXT SC: -20 dBFS music with a -6 dBFS key -> %.1f dBFS; with no side-chain connected it uses its own key -> %.1f dBFS (-29 by the curve)",
         ducked, noKey);
    CHECK(ducked < -40.0);
    CHECK_NEAR(noKey, -29.0, 0.5);
    e.extSc = false;
    e.eqEnable = true;
    e.eqToSc = true;
    e.lmfHz = 500.0;
    e.lmfDb = -18.0;
    e.lmfQ = 1.0;
    const double toSc = peakDb(runFresh(music, e).l, from, to);
    e.eqToSc = false;
    const double eqAudio = peakDb(runFresh(music, e).l, from, to);
    INFO("EQ TO SC with LMF -18 dB at 500 Hz: the key is cut so the compressor lets go -> %.1f dBFS; EQ in the audio instead -> %.1f dBFS", toSc, eqAudio);
    CHECK(toSc > -21.0 && eqAudio < -35.0);
}

TEST(cc_gate_and_expander) {
    const std::size_t from = static_cast<std::size_t>(1.5 * kFs), to = static_cast<std::size_t>(2.0 * kFs);
    Settings s = neutral();
    s.dynEnable = true;
    s.compRatio = 1.0;
    s.gateThreshDb = -36.0;
    s.gateRangeDb = 24.0;
    const double loud = peakDb(runFresh(sine(1000.0, -20.0, 2.0), s).l, from, to);
    const double quiet = peakDb(runFresh(sine(1000.0, -50.0, 2.0), s).l, from, to);
    s.gateRangeDb = 60.0;
    const double quiet60 = peakDb(runFresh(sine(1000.0, -50.0, 2.0), s).l, from, to);
    INFO("GATE THR -36: -20 dBFS passes at %.2f; -50 dBFS comes out at %.1f with RANGE 24 (-74 expected) and %.1f with RANGE 60", loud, quiet, quiet60);
    CHECK_NEAR(loud, -20.0, 0.02);
    CHECK_NEAR(quiet, -74.0, 0.3);
    CHECK(quiet60 < -105.0);
    s.gateExpand = true;
    s.gateRangeDb = 60.0;
    const double ex10 = peakDb(runFresh(sine(1000.0, -46.0, 2.0), s).l, from, to);
    const double ex20 = peakDb(runFresh(sine(1000.0, -56.0, 2.0), s).l, from, to);
    INFO("EXPAND 1:2, THR -36: -46 dBFS -> %.1f (-56 expected), -56 dBFS -> %.1f (-76)", ex10, ex20);
    CHECK_NEAR(ex10, -56.0, 1.0);
    CHECK_NEAR(ex20, -76.0, 1.0);
}

TEST(cc_width_protect_lows_maxwidth_reverse_output) {
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs), len = static_cast<std::size_t>(0.5 * kFs);
    // a mid tone at 1 kHz with a side tone at 2 kHz and a side tone at 40 Hz
    Stereo x = sine(1000.0, -12.0, 1.0, 2000.0, -18.0);
    const Stereo lowSide = sine(1.0, -200.0, 1.0, 40.0, -18.0);
    for (std::size_t i = 0; i < x.l.size(); ++i) {
        x.l[i] += lowSide.l[i];
        x.r[i] += lowSide.r[i];
    }
    const auto side = [&](const Stereo& y, double hz) {
        std::vector<float> sd(y.l.size());
        for (std::size_t i = 0; i < sd.size(); ++i) sd[i] = 0.5f * (y.l[i] - y.r[i]);
        return toneDb(sd, hz, from, len);
    };
    Settings s = neutral();
    s.protectLowsHz = 120.0;
    s.widthPct = 0.0;
    const Stereo y0 = runFresh(x, s);
    s.widthPct = 200.0;
    const Stereo y2 = runFresh(x, s);
    INFO("WIDTH 0 %%: 2 kHz side %.1f dB (was -18), 40 Hz side under PROTECT LOWS 120 Hz %.2f dB (kept)", side(y0, 2000.0), side(y0, 40.0));
    INFO("WIDTH 200 %%: 2 kHz side %.2f dB (-12 expected), 40 Hz side %.2f dB", side(y2, 2000.0), side(y2, 40.0));
    CHECK(side(y0, 2000.0) < -60.0);
    CHECK_NEAR(side(y0, 40.0), -18.0, 0.3);
    CHECK_NEAR(side(y2, 2000.0), -18.0 + 6.02, 0.1);
    CHECK_NEAR(side(y2, 40.0), -18.0, 0.3);
    // MAX WIDTH: the side is pushed up until it is as loud as the mid, never further
    s.widthPct = 100.0;
    s.maxWidth = true;
    const Stereo ym = runFresh(sine(1000.0, -12.0, 2.0, 2000.0, -30.0), s);
    const Stereo yw = runFresh(sine(1000.0, -12.0, 2.0, 2000.0, -6.0), s);
    const auto sideAt = [&](const Stereo& y) {
        std::vector<float> sd(y.l.size());
        for (std::size_t i = 0; i < sd.size(); ++i) sd[i] = 0.5f * (y.l[i] - y.r[i]);
        return toneDb(sd, 2000.0, static_cast<std::size_t>(1.5 * kFs), len);
    };
    INFO("MAX WIDTH: a narrow mix (side -30 under a -12 mid) widens to side %.1f dB (2x = -24); an over-wide one (side -6) is pulled in to %.1f dB",
         sideAt(ym), sideAt(yw));
    CHECK_NEAR(sideAt(ym), -30.0 + 6.02, 0.3);
    CHECK(sideAt(yw) < -11.0);
    // REVERSE and the OUTPUT fader
    Settings r = neutral();
    r.reverse = true;
    const Stereo a = noise(0.5, 0.2);
    const Stereo b = runFresh(a, r);
    bool swapped = true;
    for (std::size_t i = 4800; i < a.l.size(); ++i) swapped = swapped && b.l[i] == a.r[i] && b.r[i] == a.l[i];
    INFO("REVERSE: left and right swapped exactly: %s", swapped ? "yes" : "no");
    CHECK(swapped);
    Settings o = neutral();
    o.outputGain = faderGainFromNorm(normFromFaderDb(-6.0));
    const double g = gainAt(o, 1000.0);
    o.outputGain = faderGainFromNorm(normFromFaderDb(12.0));
    const double g12 = gainAt(o, 1000.0);
    INFO("OUTPUT fader at its -6 mark: %+.3f dB, at +12: %+.3f dB", g, g12);
    CHECK_NEAR(g, -6.0, 0.01);
    CHECK_NEAR(g12, 12.0, 0.01);
}

TEST(cc_signal_order_reorders_the_blocks) {
    // EQ +12 dB at 1 kHz then a hard compressor, or the compressor first then the EQ: different levels
    Settings s = neutral();
    s.dynEnable = true;
    s.gateRangeDb = 0.0;
    s.compThreshDb = -30.0;
    s.compRatio = 1e9;
    s.eqEnable = true;
    s.hmfHz = 1000.0;
    s.hmfDb = 12.0;
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs), to = static_cast<std::size_t>(1.5 * kFs);
    const Stereo x = sine(1000.0, -12.0, 1.5);
    double lv[kNumOrders];
    for (int i = 0; i < kNumOrders; ++i) {
        s.order = orderFromIndex(i);
        lv[i] = peakDb(runFresh(x, s).l, from, to);
    }
    const double eqFirst = lv[indexFromOrder({kBlockFilter, kBlockEq, kBlockDynamics, kBlockOutput})];
    const double dynFirst = lv[indexFromOrder({kBlockFilter, kBlockDynamics, kBlockEq, kBlockOutput})];
    INFO("F > E > D > O: %.2f dBFS (EQ then limit at -30); F > D > E > O: %.2f dBFS (limit then +12)", eqFirst, dynFirst);
    CHECK_NEAR(eqFirst, -30.0, 0.5);
    CHECK_NEAR(dynFirst, -18.0, 0.5);
    // the order switch itself fades out and back in (no click): the largest sample step stays small
    ConsoleCoreEngine e;
    e.prepare(kFs, 2);
    s.order = orderFromIndex(0);
    const Stereo first = run(e, sine(100.0, -12.0, 0.5), s);
    s.order = orderFromIndex(13);
    const Stereo second = run(e, sine(100.0, -12.0, 0.5), s);
    double maxStep = std::abs(static_cast<double>(second.l[0]) - first.l.back());
    for (std::size_t i = 1; i < second.l.size(); ++i) maxStep = std::max(maxStep, std::abs(static_cast<double>(second.l[i]) - second.l[i - 1]));
    INFO("changing the order while playing a 100 Hz sine: largest sample-to-sample step %.4f (the sine's own is %.4f)", maxStep,
         2.0 * kPi * 100.0 / kFs * std::pow(10.0, -12.0 / 20.0));
    CHECK(maxStep < 0.02);
}

TEST(cc_vu_and_clip_lamp) {
    Settings s = neutral();
    ConsoleCoreEngine e;
    e.prepare(kFs, 2);
    run(e, sine(1000.0, -18.0, 1.0), s);
    const double v0 = e.vuDb();
    run(e, sine(1000.0, -28.0, 1.0), s);
    const double v10 = e.vuDb();
    s.vuOut = true;
    s.outputGain = 2.0;
    run(e, sine(1000.0, -18.0, 1.0), s);
    const double vOut = e.vuDb();
    INFO("VU: -18 dBFS sine reads %+.2f VU, -28 dBFS reads %+.2f VU; source OUT with the fader at +6 dB reads %+.2f VU", v0, v10, vOut);
    CHECK_NEAR(v0, 0.0, 0.1);
    CHECK_NEAR(v10, -10.0, 0.1);
    CHECK_NEAR(vOut, 6.0, 0.1);
    // VU ballistics: 99 % of a step within 300 ms
    ConsoleCoreEngine b;
    b.prepare(kFs, 2);
    s = neutral();
    run(b, sine(1000.0, -18.0, 0.3), s);
    const double at300 = b.vuDb();
    INFO("VU step response: %.2f VU after 300 ms (99 %% of the way = -0.09)", at300);
    CHECK(at300 > -0.3 && at300 < 0.0);
    CHECK(!b.clipped());
    s.outputGain = 4.0;
    run(b, sine(1000.0, -6.0, 0.1), s);
    const bool lit = b.clipped();
    s.outputGain = 1.0;
    run(b, sine(1000.0, -40.0, 0.5), s);
    const bool held = b.clipped();
    b.resetClip();
    run(b, sine(1000.0, -40.0, 0.1), s);
    INFO("clip lamp: lights on a +6 dBFS peak %s, still lit after it stops %s, off after RESET %s", lit ? "yes" : "no", held ? "yes" : "no",
         !b.clipped() ? "yes" : "no");
    CHECK(lit && held && !b.clipped());
}

TEST(cc_value_laws_defaults_presets_cpu) {
    double worst = 0.0;
    for (std::size_t k = 0; k < kFaderMarksDb.size(); ++k) {
        const double n = faderMarkPos(static_cast<int>(k));
        worst = std::max({worst, std::abs(faderDbFromNorm(n) - kFaderMarksDb[k]), std::abs(normFromFaderDb(kFaderMarksDb[k]) - n)});
    }
    INFO("OUTPUT fader: the 9 printed marks map both ways within %.2g dB; 0 dB at %.3f of the travel; bottom = silence", worst, normFromFaderDb(0.0));
    CHECK(worst < 1e-9 && faderGainFromNorm(0.0) == 0.0);
    CHECK(hpFromNorm(0.0) == 0.0 && lpFromNorm(1.0) == 0.0);
    CHECK_NEAR(ratioFromNorm(normFromRatio(4.0)), 4.0, 1e-9);
    const auto d = defaultParams();
    const Settings def = settingsFromNorm(d.data());
    INFO("default (Neutral): line %.1f dB, drive %.1f dB, THD %.1f %%, comp %.1f dB %.1f:1, gate %.1f dB range %.1f, LF %.0f Hz %+.1f, HMF %.0f Hz "
         "%+.1f Q %.1f, LMF %.0f Hz %+.1f Q %.1f, HF %.0f Hz %+.1f, width %.0f %%, protect %.0f Hz",
         def.lineGainDb, def.driveDb, def.thdPct, def.compThreshDb, def.compRatio, def.gateThreshDb, def.gateRangeDb, def.lfHz, def.lfDb, def.hmfHz,
         def.hmfDb, def.hmfQ, def.lmfHz, def.lmfDb, def.lmfQ, def.hfHz, def.hfDb, def.widthPct, def.protectLowsHz);
    CHECK_NEAR(def.compRatio, 1.0, 1e-9); // Steve: every dial at 0 / neutral on load
    CHECK_NEAR(def.thdPct + def.gateRangeDb + std::abs(def.lfDb) + std::abs(def.lmfDb) + std::abs(def.hmfDb) + std::abs(def.hfDb) + def.compThreshDb, 0.0, 1e-9);
    CHECK_NEAR(settingsFromNorm([] { auto q = defaultParams(); const auto sc = factorySnapshot(kNumFactory - 1);
                                     for (int i = 0; i < kSnapshotParams; ++i) q[static_cast<std::size_t>(i)] = sc[static_cast<std::size_t>(i)];
                                     return q; }().data()).compRatio, 4.0, 1e-9); // "Studio Clean" keeps the painted voicing
    CHECK_NEAR(def.lmfQ, 0.7, 1e-9);
    // a loud mix (drum-like hits on noise, peaks about -1 dBFS) through the default and every factory preset
    Stereo x(static_cast<std::size_t>(6.0 * kFs));
    std::mt19937 rng(9);
    std::normal_distribution<double> nd(0.0, 0.1);
    for (std::size_t i = 0; i < x.l.size(); ++i) {
        const double ph = std::fmod(static_cast<double>(i) / kFs, 0.5);
        const double hit = 0.5 * std::exp(-ph * 20.0) * std::sin(2.0 * kPi * 55.0 * ph);
        x.l[i] = static_cast<float>(std::clamp(hit + nd(rng), -0.9, 0.9));
        x.r[i] = static_cast<float>(std::clamp(hit + nd(rng), -0.9, 0.9));
    }
    float pkIn = 0.0f;
    for (std::size_t i = 0; i < x.l.size(); ++i) pkIn = std::max({pkIn, std::abs(x.l[i]), std::abs(x.r[i])});
    for (int i = 0; i < kNumFactory; ++i) {
        std::array<double, kNumParams> p = defaultParams();
        const Snapshot snap = factorySnapshot(i);
        std::copy(snap.begin(), snap.end(), p.begin());
        ConsoleCoreEngine e;
        e.prepare(kFs, 2);
        std::uint64_t allocs = 1;
        const auto t0 = std::chrono::steady_clock::now();
        const Stereo y = run(e, x, settingsFromNorm(p.data()), nullptr, &allocs);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        float pk = 0.0f;
        for (std::size_t k = 0; k < y.l.size(); ++k) pk = std::max({pk, std::abs(y.l[k]), std::abs(y.r[k])});
        INFO("preset %-19s on a %+.1f dBFS mix: peak %+.1f dBFS, %.1f %% CPU of real time, %llu allocations", kFactory[static_cast<std::size_t>(i)].name,
             20.0 * std::log10(pkIn), 20.0 * std::log10(pk), secs / 6.0 * 100.0, static_cast<unsigned long long>(allocs));
        CHECK(std::isfinite(pk) && pk < 1.0f);
        CHECK(allocs == 0);
        CHECK(secs < 3.0);
    }
}
