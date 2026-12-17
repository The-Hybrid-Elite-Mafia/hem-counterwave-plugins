// HEM ToneCompass - engine tests: exact bypass and untouched defaults, steering toward the target (AMOUNT, CUT / BOOST,
// zone limits), HEAR CHANGE, DYNAMIC vs STATIC, DETAIL, nodes / types / SOLO / DELETE, HP / LP slopes, TILT / OFFSET,
// stereo modes, MIX AWARE + LISTEN, LEARN / LOCK TARGET / RESET CURVE, LOCK, AUTO MAKEUP + LIMITER, presets on a song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "ToneCompassEngine.h"
#include "dsp/Biquad.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::tonecompass;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ToneCompassEngine>(); };
        p.sidechain = true;
        return p;
    }();
    return i;
}
std::unique_ptr<ToneCompassEngine> make(const Settings& s) {
    auto e = std::make_unique<ToneCompassEngine>();
    rack::applyDefaults(info(), *e);
    for (auto [p, v] : s) e->setParam(p, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
// process through an existing engine, optional side-chain
Buf proc(ToneCompassEngine& e, const Buf& x, const Buf* side = nullptr) {
    Buf y = x;
    const int n = static_cast<int>(x.ch[0].size());
    for (int i = 0; i < n; i += 256) {
        const int f = std::min(256, n - i);
        const float* in[2] = {x.ch[0].data() + i, x.ch[1].data() + i};
        float* out[2] = {y.ch[0].data() + i, y.ch[1].data() + i};
        const float* sc[2] = {nullptr, nullptr};
        if (side) {
            sc[0] = side->ch[0].data() + i;
            sc[1] = side->ch[1].data() + i;
        }
        e.process(in, out, 2, f, side ? sc : nullptr, side ? 2 : 0);
    }
    return y;
}
Buf one(const Buf& b, int c) {
    Buf r;
    r.ch.push_back(b.ch[static_cast<std::size_t>(c)]);
    return r;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf filt(const Buf& x, const dsp::Coefs& c, int order = 1) {
    Buf y = x;
    for (auto& ch : y.ch)
        for (int o = 0; o < order; ++o) {
            dsp::Biquad b;
            b.c = c;
            for (auto& v : ch) v = static_cast<float>(b.tick(v));
        }
    return y;
}
dsp::Coefs bp(double f, double q = 2.0) { return dsp::bilinear(dsp::proto::bandPass(q), 2.0 * std::numbers::pi * f / 48000.0); }
dsp::Coefs lp(double f) { return dsp::bilinear(dsp::proto::lowPass(0.7071), 2.0 * std::numbers::pi * f / 48000.0); }
double bandDb(const Buf& b, double f, int from = 96000) { return rmsDb(filt(b, bp(f)), from); }
double gainAt(double f, const Settings& s) {
    const Buf x = sine(f, -18.0, 1.0);
    return toneDb(run(info(), x, s), f, 24000) - toneDb(x, f, 24000);
}
double cutMin(const ToneCompassEngine& e, int set = 0) {
    double m = 0.0;
    for (int b = 0; b < kBands; ++b) m = std::min(m, e.correction(set, b));
    return m;
}
double boostMax(const ToneCompassEngine& e, int set = 0) {
    double m = 0.0;
    for (int b = 0; b < kBands; ++b) m = std::max(m, e.correction(set, b));
    return m;
}
} // namespace

TEST(tonecompass_bypass_and_untouched_defaults) {
    const Buf s = song();
    const Buf d = run(info(), s, {});
    const Buf by = run(info(), s, {{kAmount, 150.0}, {kTilt, 6.0}, {np(3, kNGain), 9.0}, {kBypass, 1.0}});
    INFO("defaults (AMOUNT 0, nodes flat, filters OFF) vs input %.1f dB; MASTER BYPASS vs input %.1f dB; peak %.2f dBFS", diffDb(s, d), diffDb(s, by),
         peakDb(d));
    CHECK(diffDb(s, d) < -200.0);
    CHECK(diffDb(s, by) < -200.0);
}

TEST(tonecompass_steers_toward_the_target) {
    // pink noise (flat in these bands) toward MIX / NEUTRAL: the wanted correction is the target shape itself
    const Buf x = pink(-20.0, 4.0);
    const auto t = builtInTarget(0, 0);
    double mt = 0.0;
    for (double v : t) mt += v;
    mt /= kBands;
    auto e = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kCut, -24.0}, {kBoost, 24.0}, {zp(0, 0), -24.0}, {zp(1, 0), -24.0}, {zp(2, 0), -24.0},
                   {zp(3, 0), -24.0}, {zp(0, 1), 24.0}, {zp(1, 1), 24.0}, {zp(2, 1), 24.0}, {zp(3, 1), 24.0}, {kDetail, 100.0}});
    const Buf y = proc(*e, x);
    double worst = 0.0;
    for (int b = 2; b < kBands; ++b) worst = std::max(worst, std::fabs(e->correction(0, b) - (t[static_cast<std::size_t>(b)] - mt)));
    const double tilt = (bandDb(y, 10000.0) - bandDb(y, 300.0)) - (bandDb(x, 10000.0) - bandDb(x, 300.0));
    INFO("pink -> MIX target: correction 91 Hz %+.2f (want %+.2f), 1.2 kHz %+.2f (want %+.2f), 10 kHz %+.2f (want %+.2f); worst band error %.2f dB; "
         "output 10 kHz vs 300 Hz moved %+.2f dB",
         e->correction(0, 3), t[3] - mt, e->correction(0, 9), t[9] - mt, e->correction(0, 14), t[14] - mt, worst, tilt);
    CHECK(worst < 2.5); // the analysis band-passes narrow a little near Nyquist, so the top bands read pink slightly low
    CHECK(tilt < -4.0);
    // AMOUNT scales it; CUT / BOOST and the zone limits cap it
    auto h = make({{kAmount, 50.0}, {kDynStatic, 100.0}, {kCut, -24.0}, {kBoost, 24.0}, {zp(3, 0), -24.0}, {kDetail, 100.0}});
    proc(*h, x);
    auto c = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kCut, -2.0}, {kBoost, 1.0}});
    proc(*c, x);
    auto z = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kCut, -24.0}, {zp(3, 0), -1.0}});
    proc(*z, x);
    INFO("AMOUNT 50: 10 kHz %+.2f dB; CUT -2 / BOOST +1: range %+.2f .. %+.2f; HIGH zone cut limit -1: 10 kHz %+.2f, 4.4 kHz %+.2f", h->correction(0, 14),
         cutMin(*c), boostMax(*c), z->correction(0, 14), z->correction(0, 12));
    CHECK(std::fabs(h->correction(0, 14) - 0.5 * e->correction(0, 14)) < 0.8);
    CHECK(cutMin(*c) >= -2.0 - 1e-9 && boostMax(*c) <= 1.0 + 1e-9);
    CHECK(cutMin(*c) < -1.9 && boostMax(*c) > 0.9);
    bool highOk = true;
    for (int b = 0; b < kBands; ++b)
        if (zoneOf(bandFreq(b)) == 3) highOk = highOk && z->correction(0, b) >= -1.0 - 1e-9;
    CHECK(highOk && z->correction(0, 12) < -1.1); // 4.4 kHz is HIGH-MID: not held by the HIGH limit
    // a different INSTRUMENT / CATEGORY gives a different curve
    auto v = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kInstrument, 7}, {kCategory, 2}});
    proc(*v, x);
    INFO("HI-HATS / BRIGHT: 91 Hz %+.2f dB, 10 kHz %+.2f dB", v->correction(0, 3), v->correction(0, 14));
    CHECK(v->correction(0, 14) > v->correction(0, 3) + 3.0);
}

TEST(tonecompass_hear_change) {
    const Buf x = pink(-20.0, 3.0);
    const Settings base = {{kAmount, 100.0}, {kDynStatic, 100.0}};
    Settings hc = base, hb = base;
    hc.push_back({kHearCut, 1.0});
    hb.push_back({kHearBoost, 1.0});
    const Buf yc = run(info(), x, hc), yb = run(info(), x, hb);
    const double c10 = bandDb(yc, 10000.0) - bandDb(x, 10000.0), c100 = bandDb(yc, 100.0) - bandDb(x, 100.0);
    const double b10 = bandDb(yb, 10000.0) - bandDb(x, 10000.0), b100 = bandDb(yb, 100.0) - bandDb(x, 100.0);
    INFO("HEAR CUT: 10 kHz %+.1f dB, 100 Hz %+.1f dB (rel. input); HEAR BOOST: 10 kHz %+.1f, 100 Hz %+.1f", c10, c100, b10, b100);
    CHECK(c10 > c100 + 10.0);   // the MIX target cuts the highs: that is what HEAR CUT plays
    CHECK(b100 > b10 + 10.0);   // and lifts the lows
}

TEST(tonecompass_dynamic_vs_static_and_detail) {
    // 2 s of pink, then the same noise darkened: DYNAMIC re-steers at once, STATIC barely moves in 300 ms
    const Buf a = pink(-20.0, 2.0), dark = filt(pink(-20.0, 0.3, 48000.0, 2, 7), lp(2000.0), 2);
    auto change = [&](double ds) {
        auto e = make({{kAmount, 100.0}, {kDynStatic, ds}, {kAttack, 10.0}, {kRelease, 100.0}});
        proc(*e, a);
        const double c0 = e->correction(0, 13);
        proc(*e, dark);
        return e->correction(0, 13) - c0;
    };
    const double dyn = change(0.0), sta = change(100.0);
    INFO("highs go dark: 6.7 kHz correction moves %+.2f dB (DYNAMIC) vs %+.2f dB (STATIC) in 300 ms", dyn, sta);
    CHECK(dyn > 3.0);
    CHECK(std::fabs(sta) < 2.0);
    // DETAIL 0 = broad strokes: a much smoother curve than DETAIL 100
    auto rough = [&](double det) {
        auto e = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kDetail, det}, {kInstrument, 12}});
        proc(*e, pink(-20.0, 3.0, 48000.0, 2, 3));
        double r = 0.0;
        for (int b = 1; b < kBands - 1; ++b) r += std::fabs(e->correction(0, b + 1) - 2.0 * e->correction(0, b) + e->correction(0, b - 1));
        return r;
    };
    const double r100 = rough(100.0), r0 = rough(0.0);
    INFO("curve roughness (sum of |2nd difference|): DETAIL 100 %.2f, DETAIL 0 %.2f", r100, r0);
    CHECK(r0 < 0.6 * r100);
}

TEST(tonecompass_nodes_solo_delete) {
    const double bell = gainAt(1000.0, {{np(3, kNGain), 6.0}}), off = gainAt(1000.0, {{np(3, kNGain), 6.0}, {np(3, kNOn), 0.0}});
    const double ls = gainAt(100.0, {{np(3, kNGain), 6.0}, {np(3, kNType), kLowShelf}}), hs = gainAt(10000.0, {{np(3, kNGain), 6.0}, {np(3, kNType), kHighShelf}});
    const double b15 = gainAt(1600.0, {{np(3, kNGain), 12.0}}), p15 = gainAt(1600.0, {{np(3, kNGain), 12.0}, {np(3, kNType), kPeaking}});
    const double wideQ = gainAt(1600.0, {{np(3, kNGain), 6.0}, {np(3, kNQ), 0.3}}), narrowQ = gainAt(1600.0, {{np(3, kNGain), 6.0}, {np(3, kNQ), 4.0}});
    INFO("node 4 (1 kHz) +6: BELL at 1 kHz %+.2f dB, ENABLE off %+.2f; LOW SHELF at 100 Hz %+.2f; HIGH SHELF at 10 kHz %+.2f", bell, off, ls, hs);
    INFO("+12 at 1.6 kHz: BELL %+.2f vs PEAKING %+.2f (narrower as it grows); Q 0.3 %+.2f vs Q 4 %+.2f", b15, p15, wideQ, narrowQ);
    CHECK(std::fabs(bell - 6.0) < 0.2 && std::fabs(off) < 1e-6);
    CHECK(std::fabs(ls - 6.0) < 0.5 && std::fabs(hs - 6.0) < 0.5);
    CHECK(p15 < b15 - 2.0);
    CHECK(wideQ > narrowQ + 2.0);
    const double s1k = gainAt(1000.0, {{kSel, 3}, {kSolo, 1.0}}), s100 = gainAt(100.0, {{kSel, 3}, {kSolo, 1.0}}), s60 = gainAt(60.0, {{kSel, 0}, {kSolo, 1.0}});
    INFO("SOLO node 4 (1 kHz): 1 kHz %+.2f dB, 100 Hz %+.2f dB; SOLO node 1 (60 Hz): 60 Hz %+.2f dB", s1k, s100, s60);
    CHECK(std::fabs(s1k) < 0.3 && s100 < -12.0 && std::fabs(s60) < 0.5);
    auto e = make({{kSel, 5}, {np(5, kNGain), 4.0}});
    e->action(2);
    int idx;
    double v;
    std::vector<std::pair<int, double>> w;
    while (e->outputParam(idx, v)) w.emplace_back(idx, v);
    INFO("DELETE node 6 wrote %zu values", w.size());
    CHECK(w.size() == 2 && w[0].first == np(5, kNGain) && w[0].second == 0.0 && w[1].first == np(5, kNOn) && w[1].second == 0.0);
}

TEST(tonecompass_filters_and_tilt) {
    const double h24 = gainAt(50.0, {{kHpFreq, 100.0}, {kHpSlope, k24}}), h48 = gainAt(50.0, {{kHpFreq, 100.0}, {kHpSlope, k48}});
    const double h6 = gainAt(50.0, {{kHpFreq, 100.0}, {kHpSlope, k6}}), h12 = gainAt(50.0, {{kHpFreq, 100.0}, {kHpSlope, k12}});
    const double l6 = gainAt(10000.0, {{kLpFreq, 5000.0}, {kLpSlope, k6}}), l24 = gainAt(10000.0, {{kLpFreq, 5000.0}, {kLpSlope, k24}});
    const double pass = gainAt(1000.0, {{kHpFreq, 100.0}, {kHpSlope, k48}, {kLpFreq, 5000.0}, {kLpSlope, k48}});
    INFO("HIGH PASS 100 Hz at 50 Hz: 6 %+.1f, 12 %+.1f, 24 %+.1f, 48 %+.1f dB; LOW PASS 5 kHz at 10 kHz: 6 %+.1f, 24 %+.1f; 1 kHz between %+.2f", h6, h12,
         h24, h48, l6, l24, pass);
    CHECK(std::fabs(h6 + 7.0) < 1.0 && std::fabs(h12 + 12.3) < 1.0 && std::fabs(h24 + 24.1) < 1.0 && std::fabs(h48 + 48.2) < 1.5);
    CHECK(l6 < -6.0 && l24 < -24.0);
    CHECK(std::fabs(pass) < 0.3);
    const double t10 = gainAt(10000.0, {{kTilt, 6.0}}), t50 = gainAt(50.0, {{kTilt, 6.0}}), t1k = gainAt(1000.0, {{kTilt, 6.0}});
    const double top50 = gainAt(50.0, {{kTilt, 6.0}, {kTiltMode, kTiltTop}}), bot10 = gainAt(10000.0, {{kTilt, 6.0}, {kTiltMode, kTiltBottom}});
    const double flat = gainAt(10000.0, {{kTilt, 6.0}, {kTiltMode, kTiltFlat}}), off = gainAt(3000.0, {{kOffset, 3.0}});
    const double piv = gainAt(1000.0, {{kTilt, 6.0}, {kPivot, 200.0}});
    INFO("TILT +6 FULL (pivot 1k): 10 kHz %+.2f, 1 kHz %+.2f, 50 Hz %+.2f; TOP at 50 Hz %+.2f; BOTTOM at 10 kHz %+.2f; FLAT %+.2f; OFFSET +3 %+.2f; "
         "pivot 200 Hz at 1 kHz %+.2f",
         t10, t1k, t50, top50, bot10, flat, off, piv);
    CHECK(std::fabs(t10 - 4.6) < 1.0 && std::fabs(t50 + 4.6) < 1.0 && std::fabs(t1k) < 0.5);
    CHECK(std::fabs(top50) < 0.5 && std::fabs(bot10) < 0.5 && std::fabs(flat) < 1e-6);
    CHECK(std::fabs(off - 3.0) < 0.3);
    CHECK(piv > 1.5);
}

TEST(tonecompass_stereo_modes) {
    Buf x = pink(-20.0, 3.0);
    const Buf dark = filt(pink(-14.0, 3.0, 48000.0, 2, 5), lp(1500.0), 2);
    x.ch[1] = dark.ch[1];
    // for M/S: mid = bright pink, side = dark noise
    Buf xs = x;
    for (std::size_t i = 0; i < xs.ch[0].size(); ++i) {
        const float m = x.ch[0][i], sd = dark.ch[0][i];
        xs.ch[0][i] = m + sd;
        xs.ch[1][i] = m - sd;
    }
    auto go = [&](int mode) {
        auto e = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kStereo, mode}});
        proc(*e, mode == kMidSide ? xs : x);
        return std::pair{e->bellGain(0, 13), e->bellGain(1, 13)};
    };
    const auto [lk0, lk1] = go(kLinked);
    const auto [sp0, sp1] = go(kSplit);
    const auto [ms0, ms1] = go(kMidSide);
    INFO("bright L / dark R, 6.7 kHz bell: LINKED %+.2f / %+.2f; SPLIT L %+.2f / R %+.2f; M/S M %+.2f / S %+.2f", lk0, lk1, sp0, sp1, ms0, ms1);
    CHECK(lk0 == lk1);
    CHECK(sp1 > sp0 + 2.0);
    CHECK(ms1 > ms0 + 2.0);
}

TEST(tonecompass_mix_aware_and_listen) {
    const Buf x = pink(-20.0, 3.0);
    const Buf side = filt(pink(-14.0, 3.0, 48000.0, 2, 9), bp(1200.0, 1.0), 1);
    auto e0 = make({{kAmount, 100.0}, {kDynStatic, 100.0}});
    auto e1 = make({{kAmount, 100.0}, {kDynStatic, 100.0}, {kScOn, 1.0}, {kScLevel, -40.0}});
    proc(*e0, x, &side);
    proc(*e1, x, &side);
    INFO("busy side-chain around 1.2 kHz: correction 1.2 kHz %+.2f -> %+.2f dB with MIX AWARE; 100 Hz %+.2f -> %+.2f", e0->correction(0, 9),
         e1->correction(0, 9), e0->correction(0, 3), e1->correction(0, 3));
    CHECK(e1->correction(0, 9) < e0->correction(0, 9) - 2.0);
    CHECK(std::fabs(e1->correction(0, 3) - e0->correction(0, 3)) < 1.0);
    auto el = make({{kScListen, 1.0}});
    const Buf y = proc(*el, x, &side);
    Buf mid = side;
    for (std::size_t i = 0; i < mid.ch[0].size(); ++i) mid.ch[0][i] = mid.ch[1][i] = 0.5f * (side.ch[0][i] + side.ch[1][i]);
    INFO("LISTEN: output vs the side-chain %.1f dB", diffDb(mid, y));
    CHECK(diffDb(mid, y) < -100.0);
}

TEST(tonecompass_learn_lock_target_reset) {
    const Buf dark = filt(pink(-10.0, 2.0, 48000.0, 2, 11), lp(1000.0), 2);
    auto e = make({{kTarget, 2}});
    e->setParam(kLearn, 1.0);
    proc(*e, dark);
    e->setParam(kLearn, 0.0);
    proc(*e, silence(0.01));
    int idx;
    double v;
    int n = 0;
    while (e->outputParam(idx, v)) {
        e->setParam(idx, v);  // the host echoes it back
        ++n;
    }
    const auto t = e->target();
    INFO("LEARN into TARGET 3: %d values written, flag %.0f; learned 91 Hz %.1f dB, 10 kHz %.1f dB", n, 0.0 + (n > 0 ? 1 : 0), t[3], t[14]);
    CHECK(n == kBands + 1);
    CHECK(t[3] > t[14] + 20.0);
    // learning steers: pink toward the learned dark target cuts the highs hard
    e->setParam(kAmount, 100.0);
    e->setParam(kDynStatic, 100.0);
    proc(*e, pink(-20.0, 3.0));
    INFO("pink toward the learned target: 10 kHz correction %+.2f dB", e->correction(0, 14));
    CHECK(e->correction(0, 14) < -5.0);
    // LOCK TARGET: neither LEARN nor RESET CURVE may change it
    e->setParam(kLockTarget, 1.0);
    e->setParam(kLearn, 1.0);
    proc(*e, pink(-20.0, 1.0));
    e->setParam(kLearn, 0.0);
    proc(*e, silence(0.01));
    e->action(1);
    int m = 0;
    while (e->outputParam(idx, v)) ++m;
    CHECK(m == 0);
    // unlocked RESET CURVE forgets the slot (back to the built-in curve)
    e->setParam(kLockTarget, 0.0);
    e->action(1);
    m = 0;
    while (e->outputParam(idx, v)) {
        e->setParam(idx, v);
        ++m;
    }
    INFO("RESET CURVE wrote %d value(s); slot flag now %.0f", m, v);
    CHECK(m == 1 && v == 0.0);
    CHECK(e->target() == builtInTarget(0, 0));
}

TEST(tonecompass_lock) {
    auto e = make({{kAmount, 100.0}, {kDynStatic, 0.0}});
    proc(*e, pink(-20.0, 2.0));
    const double c0 = e->correction(0, 13);
    e->setParam(kLock, 1.0);
    proc(*e, filt(pink(-14.0, 1.0, 48000.0, 2, 4), lp(1500.0), 2));
    INFO("LOCK: 6.7 kHz correction %+.2f before, %+.2f after the input went dark", c0, e->correction(0, 13));
    CHECK(e->correction(0, 13) == c0);
}

TEST(tonecompass_makeup_limiter_polarity_balance) {
    const Buf x = pink(-20.0, 4.0);
    const double dn = rmsDb(run(info(), x, {{kOffset, -6.0}}), 96000), mk = rmsDb(run(info(), x, {{kOffset, -6.0}, {kAutoMakeup, 1.0}}), 144000);
    INFO("OFFSET -6: output %.2f dB, with AUTO MAKEUP %.2f dB (input %.2f dB)", dn, mk, rmsDb(x, 144000));
    CHECK(std::fabs(mk - rmsDb(x, 144000)) < 1.0);
    const Buf s = sine(200.0, -6.0, 1.0);
    const double over = peakDb(run(info(), s, {{kOutGain, 12.0}})), lim = peakDb(run(info(), s, {{kOutGain, 12.0}, {kLimiter, 1.0}}));
    INFO("-6 dBFS sine +12 dB OUTPUT: peak %.2f dBFS, with LIMITER %.2f dBFS", over, lim);
    CHECK(over > 5.0 && lim <= -0.3 + 1e-4);
    const Buf y = run(info(), s, {{kPolarity, 1.0}});
    double d = 0.0;
    for (std::size_t i = 0; i < s.ch[0].size(); ++i) d = std::max(d, std::fabs(static_cast<double>(y.ch[0][i]) + s.ch[0][i]));
    const Buf bl = run(info(), s, {{kBalance, -50.0}});
    INFO("POLARITY: |y + x| max %.2e; BALANCE -50: L %.2f dB, R %.2f dB", d, peakDb(one(bl, 0)), peakDb(one(bl, 1)));
    CHECK(d < 1e-6);
    CHECK(std::fabs(peakDb(one(bl, 0)) - peakDb(one(s, 0))) < 0.01 && std::fabs(peakDb(one(bl, 1)) - (peakDb(one(s, 1)) - 6.02)) < 0.05);
}

TEST(tonecompass_presets_on_a_song) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset '%s': peak %.2f dBFS, rms %.1f dB (input %.1f)", p.name.c_str(), peakDb(y), rmsDb(y), rmsDb(s));
        CHECK(allFinite(y));
        CHECK(std::fabs(rmsDb(y) - rmsDb(s)) < 9.0);
        CHECK(peakDb(y) <= -0.3 + 1e-4); // every preset that shapes the tone has the LIMITER on
    }
}
