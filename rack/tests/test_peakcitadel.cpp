// HEM PeakCitadel - engine tests: exact latency-aligned bypass, flat band split, ceiling never exceeded (every mode /
// profile / domain, sample and true peak), loudness from THRESHOLD, look-ahead per PROFILE, release behaviours,
// MASTER RELEASE, SHARE / ISOLATION / crossovers, band GAIN in MULTIBAND vs ADVANCED, ANALOG knee, AGGRESSIVE clip,
// dither / quantize / noise shaping, THRESHOLD-CEILING LINK, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PeakCitadelEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>
#include <tuple>

using namespace hem;
using namespace hem::peakcitadel;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<PeakCitadelEngine>(); };
        return p;
    }();
    return i;
}
int latency() {
    PeakCitadelEngine e;
    rack::applyDefaults(info(), e);
    e.prepare(48000.0, 256, 2);
    return e.latencySamples();
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf add(const Buf& a, const Buf& b) {
    Buf r = a;
    for (std::size_t c = 0; c < r.ch.size(); ++c)
        for (std::size_t i = 0; i < r.ch[c].size(); ++i) r.ch[c][i] += b.ch[c][i];
    return r;
}
double gainAt(double f, double db, const Settings& s) {
    const Buf x = sine(f, db, 1.5);
    return toneDb(run(info(), x, s), f, 24000, 72000) - toneDb(x, f, 24000, 72000);
}
// 4x true peak (64-tap Hann-windowed sinc), dBFS
double truePeakDb(const Buf& b) {
    double m = 0.0;
    for (const auto& ch : b.ch) {
        const int n = static_cast<int>(ch.size());
        for (int i = 32; i < n - 32; ++i)
            for (int p = 0; p < 4; ++p) {
                const double fr = p * 0.25;
                double s = 0.0;
                for (int k = -31; k <= 32; ++k) {
                    const double t = k - fr;
                    const double sinc = std::fabs(t) < 1e-12 ? 1.0 : std::sin(std::numbers::pi * t) / (std::numbers::pi * t);
                    s += ch[static_cast<std::size_t>(i + k)] * sinc * (0.5 + 0.5 * std::cos(std::numbers::pi * t / 33.0));
                }
                m = std::max(m, std::fabs(s));
            }
    }
    return 20.0 * std::log10(std::max(m, 1e-12));
}
double thd(const Buf& y, double f) {
    const double h1 = toneDb(y, f, 24000), h2 = toneDb(y, 2 * f, 24000), h3 = toneDb(y, 3 * f, 24000);
    return 10.0 * std::log10(std::pow(10.0, (h2 - h1) / 10.0) + std::pow(10.0, (h3 - h1) / 10.0));
}
// quiet tone with a loud burst [b0, b1) seconds; returns the buffer
Buf burst(double f, double quietDb, double loudDb, double b0, double b1, double seconds) {
    Buf x = sine(f, quietDb, seconds);
    const double g = std::pow(10.0, (loudDb - quietDb) / 20.0);
    for (auto& ch : x.ch)
        for (int i = static_cast<int>(b0 * 48000); i < static_cast<int>(b1 * 48000); ++i) ch[static_cast<std::size_t>(i)] *= static_cast<float>(g);
    return x;
}
double lag1Corr(const Buf& b) {
    double s0 = 0.0, s1 = 0.0;
    const auto& x = b.ch[0];
    for (std::size_t i = 1; i < x.size(); ++i) {
        s0 += static_cast<double>(x[i]) * x[i];
        s1 += static_cast<double>(x[i]) * x[i - 1];
    }
    return s0 > 0.0 ? s1 / s0 : 0.0;
}
} // namespace

TEST(peakcitadel_bypass_and_flat_defaults) {
    const Buf s = song();
    const int L = latency();
    const Buf y = run(info(), s, {{kThreshold, -12.0}, {kDither, kTypeA}, {kQuantize, kQ16}, {kBypass, 1.0}});
    INFO("latency %d samples (%.2f ms); MASTER BYPASS vs the delayed input %.1f dB", L, L / 48.0, diffDb(s, y, L));
    CHECK(L == 240 + 48 + 4);
    CHECK(diffDb(s, y, L) < -200.0);
    for (double f : {40.0, 150.0, 700.0, 3000.0, 12000.0}) {
        const double m = gainAt(f, -18.0, {}), a = gainAt(f, -18.0, {{kMode, kAdvanced}}), b = gainAt(f, -18.0, {{kMode, kBasic}});
        INFO("-18 dBFS %.0f Hz through the defaults: MULTIBAND %+.3f dB, ADVANCED %+.3f, BASIC %+.3f", f, m, a, b);
        CHECK(std::fabs(m) < 0.05 && std::fabs(a) < 0.05 && std::fabs(b) < 0.05);
    }
    const Buf d = run(info(), s, {});
    INFO("song peak %.2f dBFS -> defaults %.2f dBFS (ceiling -1)", peakDb(s), peakDb(d));
    CHECK(peakDb(d) <= -1.0 + 0.01);
}

TEST(peakcitadel_ceiling_is_never_exceeded) {
    const Buf s = song();
    for (int mode : {kBasic, kAdvanced, kMultiband})
        for (int prof : {kTransparent, kPunch, kAggressive})
            for (double ceil : {-1.0, -6.0}) {
                const Buf y = run(info(), s, {{kMode, mode}, {kProfile, prof}, {kThreshold, -14.0}, {kCeiling, ceil}, {kIsolation, 80.0},
                                              {bp(0, kBShare), 90.0}, {bp(4, kBShare), 10.0}});
                INFO("mode %d profile %d ceiling %.0f: peak %.3f dBFS, rms %.1f dB (input rms %.1f)", mode, prof, ceil, peakDb(y), rmsDb(y), rmsDb(s));
                CHECK(peakDb(y) <= ceil + 0.01);
                CHECK(allFinite(y));
            }
    const Settings loud = {{kMode, kBasic}, {kThreshold, -12.0}, {kProfile, kTransparent}};
    Settings tp = loud, an = loud;
    tp.push_back({kDomain, kTruePeak});
    an.push_back({kDomain, kAnalog});
    const Buf yd = run(info(), s, loud), yt = run(info(), s, tp), ya = run(info(), s, an);
    INFO("true peak (4x): DIGITAL %.2f dBTP, TRUE PEAK %.2f dBTP, ANALOG %.2f dBTP; sample peaks %.2f / %.2f / %.2f", truePeakDb(yd), truePeakDb(yt),
         truePeakDb(ya), peakDb(yd), peakDb(yt), peakDb(ya));
    CHECK(truePeakDb(yt) <= -1.0 + 0.2);
    CHECK(truePeakDb(yt) < truePeakDb(yd) - 0.1);
    CHECK(peakDb(ya) <= -1.0 + 0.01);
}

TEST(peakcitadel_threshold_makes_it_louder) {
    const Buf s = song();
    const double r0 = rmsDb(run(info(), s, {})), r6 = rmsDb(run(info(), s, {{kThreshold, -6.0}})), r12 = rmsDb(run(info(), s, {{kThreshold, -12.0}}));
    const double up = rmsDb(run(info(), s, {{kThreshold, 6.0}}));
    INFO("song rms: THRESHOLD 0 %.2f dB, -6 %.2f, -12 %.2f, +6 %.2f", r0, r6, r12, up);
    CHECK(r6 > r0 + 3.0);
    CHECK(r12 > r6 + 1.0); // -12 is already deep limiting: louder, but with diminishing returns
    CHECK(std::fabs(up - (r0 - 6.0)) < 0.5);
}

TEST(peakcitadel_look_ahead_per_profile) {
    // THRESHOLD -12: a -30 dBFS 1 kHz tone (-18 after the drive) jumps to 0 dBFS (needs 13 dB of reduction) at 0.5 s: the gain must already be falling before the jump (look-ahead),
    // by 5 ms in TRANSPARENT, 1.5 ms in PUNCH, 0.5 ms in AGGRESSIVE
    const Buf x = burst(1000.0, -30.0, 0.0, 0.5, 0.8, 1.0);
    const int L = latency(), on = 24000;
    auto pre = [&](int prof, double msBefore) {
        const Buf y = run(info(), x, {{kMode, kBasic}, {kProfile, prof}, {kThreshold, -12.0}});
        const int at = on + L - static_cast<int>(msBefore * 48.0);
        return rmsDb(y, at - 48, at) - rmsDb(x, on - static_cast<int>(msBefore * 48.0) - 48, on - static_cast<int>(msBefore * 48.0)) - 12.0;
    };
    const double t3 = pre(kTransparent, 2.5), p3 = pre(kPunch, 2.5), p1 = pre(kPunch, 0.5), a1 = pre(kAggressive, 1.0);
    INFO("gain change before the jump: TRANSPARENT 2.5 ms ahead %+.2f dB, PUNCH 2.5 ms %+.2f / 0.5 ms %+.2f, AGGRESSIVE 1 ms %+.2f", t3, p3, p1, a1);
    CHECK(t3 < -2.5);
    CHECK(std::fabs(p3) < 0.2);
    CHECK(p1 < -1.5);
    CHECK(std::fabs(a1) < 0.2);
}

TEST(peakcitadel_release_behaviour_and_master_release) {
    // 20 ms loud burst then quiet: how much is still turned down 60 ms after the burst (numbers include the +12 dB drive)
    const Buf x = burst(1000.0, -20.0, 0.0, 0.5, 0.52, 1.0);
    const int L = latency();
    auto after = [&](const Settings& s, double ms) {
        const Buf y = run(info(), x, s);
        const int at = 24960 + L + static_cast<int>(ms * 48.0);
        return rmsDb(y, at, at + 96) - rmsDb(x, at - L, at - L + 96);
    };
    const double m150 = after({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kManual}}, 60.0);
    const double m20 = after({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kManual}, {kMasterRelease, 20.0}}, 60.0);
    const double m1k = after({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kManual}, {kMasterRelease, 1000.0}}, 60.0);
    const double au = after({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kAuto}}, 60.0);
    const double au2 = after({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kAuto2}}, 60.0);
    INFO("still down 60 ms after a short burst: MANUAL 150 ms %+.2f dB, 20 ms %+.2f, 1000 ms %+.2f; AUTO %+.2f; AUTO 2 %+.2f", m150, m20, m1k, au, au2);
    CHECK(m1k < m150 - 3.0);
    CHECK(m20 > m150 + 3.0);
    CHECK(au > m150 + 3.0);
    CHECK(std::fabs(au2 - m150) > 1.0);
    // AUTO keeps a SUSTAINED reduction at the set time: a 400 ms burst releases like MANUAL
    const Buf xl = burst(1000.0, -20.0, 0.0, 0.5, 0.9, 1.4);
    auto afterL = [&](const Settings& s) {
        const Buf y = run(info(), xl, s);
        const int at = 43200 + L + 60 * 48;
        return rmsDb(y, at, at + 96) - rmsDb(xl, at - L, at - L + 96);
    };
    const double lm = afterL({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kManual}}), la = afterL({{kMode, kBasic}, {kThreshold, -12.0}, {kRelBehavior, kAuto}});
    INFO("sustained 400 ms burst, 60 ms after: MANUAL %+.2f dB, AUTO %+.2f dB", lm, la);
    CHECK(std::fabs(lm - la) < 1.0);
    // band RELEASE with LINK on follows MASTER RELEASE (multiband)
    const double b1 = after({{kThreshold, -12.0}, {kRelBehavior, kManual}, {kMasterRelease, 20.0}}, 60.0), b2 = after({{kThreshold, -12.0}, {kRelBehavior, kManual}, {kMasterRelease, 1000.0}}, 60.0);
    const double b3 = after({{kThreshold, -12.0}, {kRelBehavior, kManual}, {kMasterRelease, 1000.0}, {bp(2, kBLink), 0.0}, {bp(2, kBRelease), 20.0}}, 60.0);
    INFO("MULTIBAND 1 kHz (band 3): linked to MASTER 20 ms %+.2f dB, 1000 ms %+.2f; unlinked with its own 20 ms %+.2f", b1, b2, b3);
    CHECK(b2 < b1 - 3.0);
    CHECK(b3 > b2 + 3.0);
}

TEST(peakcitadel_share_isolation_and_crossovers) {
    // loud 50 Hz (band 1) + -20 dBFS 3 kHz (band 4)
    const Buf x = add(sine(50.0, -2.0, 1.5), sine(3000.0, -20.0, 1.5));
    auto lv = [&](const Settings& s, double f) { return toneDb(run(info(), x, s), f, 24000, 72000) - toneDb(x, f, 24000, 72000); };
    const Settings base = {{kThreshold, -8.0}, {kProfile, kTransparent}};
    Settings iso0 = base, lowTakes = base, highTakes = base;
    lowTakes.insert(lowTakes.end(), {{kIsolation, 100.0}, {bp(0, kBShare), 100.0}, {bp(3, kBShare), 5.0}});
    highTakes.insert(highTakes.end(), {{kIsolation, 100.0}, {bp(0, kBShare), 5.0}, {bp(3, kBShare), 100.0}});
    const double e50 = lv(iso0, 50.0), e3k = lv(iso0, 3000.0);
    const double l50 = lv(lowTakes, 50.0), l3k = lv(lowTakes, 3000.0);
    const double h50 = lv(highTakes, 50.0), h3k = lv(highTakes, 3000.0);
    INFO("THRESHOLD -8: ISOLATION 0 -> 50 Hz %+.2f dB, 3 kHz %+.2f dB; ISO 100 SHARE low -> %+.2f / %+.2f; SHARE high -> %+.2f / %+.2f", e50, e3k,
         l50, l3k, h50, h3k);
    CHECK(std::fabs(e50 - e3k) < 1.0);    // every band ducks the same
    CHECK(l3k > e3k + 3.0);               // the low band takes it: the 3 kHz tone keeps more of the +8 dB
    CHECK(l50 < l3k - 6.0);
    CHECK(h3k < e3k - 3.0);               // the high band gives way
    // crossovers: a loud 200 Hz tone sits in band 2; moving CROSSOVER 2 to 150 Hz puts it in band 3
    auto grs = [&](double x2) {
        PeakCitadelEngine e;
        rack::applyDefaults(info(), e);
        for (auto [p, v] : Settings{{kThreshold, -6.0}, {kIsolation, 100.0}, {bp(1, kBShare), 100.0}, {bp(2, kBShare), 10.0}, {kXover2, x2}})
            e.setParam(p, v);
        e.prepare(48000.0, 256, 2);
        run(info(), sine(200.0, -3.0, 0.5), {}, 256, &e);
        return std::pair{e.bandGr(1), e.bandGr(2)};
    };
    const auto [a1, a2] = grs(320.0);
    const auto [c1, c2] = grs(150.0);
    INFO("200 Hz tone, band GR: CROSSOVER 2 at 320 Hz -> band 2 %.2f dB, band 3 %.2f dB; at 150 Hz -> %.2f / %.2f", a1, a2, c1, c2);
    CHECK(a1 > a2 + 2.0);
    CHECK(c2 > 3.0 * a2 + 0.5); // the tone's band now takes the full reduction itself
}

TEST(peakcitadel_band_gain_multiband_vs_advanced) {
    // 25 Hz sits well inside BAND 1 (the 80 Hz Linkwitz-Riley crossover still passes ~2 % of it to band 2)
    const double mb = gainAt(25.0, -24.0, {{bp(0, kBGain), 6.0}}), ad = gainAt(25.0, -24.0, {{kMode, kAdvanced}, {bp(0, kBGain), 6.0}});
    const double mid = gainAt(1000.0, -24.0, {{bp(0, kBGain), 6.0}});
    INFO("quiet 25 Hz with BAND 1 GAIN +6: MULTIBAND %+.2f dB (1 kHz %+.2f), ADVANCED %+.2f (detector only)", mb, mid, ad);
    CHECK(std::fabs(mb - 6.0) < 0.3);
    CHECK(std::fabs(mid) < 0.3);
    CHECK(std::fabs(ad) < 0.05);
    // ADVANCED: lowering BAND 1 GAIN makes the look-ahead stage ignore the bass (less bass-driven pumping); the 1 ms
    // safety stage still holds the ceiling on the real broadband audio
    auto grs = [](double g) {
        PeakCitadelEngine e;
        rack::applyDefaults(info(), e);
        for (auto [p, v] : Settings{{kMode, kAdvanced}, {kThreshold, -6.0}, {bp(0, kBGain), g}}) e.setParam(p, v);
        e.prepare(48000.0, 256, 2);
        const Buf y = run(info(), add(sine(30.0, -3.0, 1.0), sine(1000.0, -12.0, 1.0)), {}, 256, &e);
        return std::tuple{e.bandGr(0), peakDb(y)};
    };
    const auto [g0, p0] = grs(0.0);
    const auto [gm, pm] = grs(-12.0);
    INFO("ADVANCED, THRESHOLD -6, loud 30 Hz + 1 kHz: look-ahead GR with BAND 1 GAIN 0 %.2f dB, -12 %.2f dB; output peaks %.2f / %.2f dBFS", g0, gm, p0,
         pm);
    CHECK(gm < g0 - 3.0);
    CHECK(p0 <= -1.0 + 0.01 && pm <= -1.0 + 0.01);
}

TEST(peakcitadel_analog_knee_and_aggressive_clip) {
    const Buf x = sine(200.0, -1.5, 1.0);
    const double dig = thd(run(info(), x, {{kMode, kBasic}}), 200.0), ana = thd(run(info(), x, {{kMode, kBasic}, {kDomain, kAnalog}}), 200.0);
    const Buf xq = sine(200.0, -6.0, 1.0);
    const double pn = thd(run(info(), xq, {{kMode, kBasic}, {kThreshold, -4.0}}), 200.0);
    const double ag = thd(run(info(), xq, {{kMode, kBasic}, {kThreshold, -4.0}, {kProfile, kAggressive}}), 200.0);
    INFO("THD of a -1.5 dBFS 200 Hz tone: DIGITAL %.1f dB, ANALOG %.1f dB; -6 dBFS tone at THRESHOLD -4: PUNCH %.1f dB, AGGRESSIVE %.1f dB", dig, ana,
         pn, ag);
    CHECK(dig < -80.0);
    CHECK(ana > -45.0);
    CHECK(ag > pn + 10.0);
}

TEST(peakcitadel_dither_quantize_shaping) {
    const Buf q = sine(440.0, -60.0, 0.5);
    const Buf y16 = run(info(), q, {{kQuantize, kQ16}});
    double off = 0.0;
    for (float v : y16.ch[0]) off = std::max(off, std::fabs(v * 32768.0 - std::round(v * 32768.0)));
    const Buf y24 = run(info(), q, {});
    double off24 = 0.0;
    for (float v : y24.ch[0]) off24 = std::max(off24, std::fabs(v * 8388608.0 - std::round(v * 8388608.0)));
    INFO("16-bit: largest distance from the 16-bit grid %.2e LSB; 24-bit %.2e LSB", off, off24);
    CHECK(off < 1e-3 && off24 < 2e-2);
    const Buf z = silence(1.0);
    const Buf n0 = run(info(), z, {{kQuantize, kQ16}}), nA = run(info(), z, {{kQuantize, kQ16}, {kDither, kTypeA}});
    const Buf nB = run(info(), z, {{kQuantize, kQ16}, {kDither, kTypeB}});
    const Buf nM = run(info(), z, {{kQuantize, kQ16}, {kDither, kTypeA}, {kShaping, kMedium}});
    const Buf nS = run(info(), z, {{kQuantize, kQ16}, {kDither, kTypeA}, {kShaping, kStrong}});
    const Buf nL = run(info(), z, {{kQuantize, kQ16}, {kDither, kTypeA}, {kShaping, kLight}});
    const Buf n20 = run(info(), z, {{kQuantize, kQ20}, {kDither, kTypeA}});
    INFO("silence, 16-bit: no dither %.1f dBFS; TYPE A %.1f dBFS (lag-1 corr %.2f); TYPE B %.1f (%.2f); LIGHT %.1f (%.2f); MEDIUM %.1f (%.2f); "
         "STRONG %.1f (%.2f); 20-bit TYPE A %.1f",
         rmsDb(n0), rmsDb(nA), lag1Corr(nA), rmsDb(nB), lag1Corr(nB), rmsDb(nL), lag1Corr(nL), rmsDb(nM), lag1Corr(nM), rmsDb(nS), lag1Corr(nS), rmsDb(n20));
    CHECK(rmsDb(n0) < -200.0);
    CHECK(rmsDb(nA) > -102.0 && rmsDb(nA) < -94.0);
    CHECK(std::fabs(lag1Corr(nA)) < 0.1);
    CHECK(lag1Corr(nB) < -0.3);
    CHECK(lag1Corr(nL) < lag1Corr(nA) - 0.15);
    CHECK(lag1Corr(nM) < lag1Corr(nL) - 0.1);
    CHECK(lag1Corr(nS) < lag1Corr(nA) - 0.3 && rmsDb(nS) > rmsDb(nM));
    CHECK(std::fabs(rmsDb(n20) - (rmsDb(nA) - 24.08)) < 1.5);
}

TEST(peakcitadel_link) {
    std::vector<double> v(kNumParams, 0.0);
    v[kThreshold] = -6.0;
    v[kCeiling] = -1.0;
    CHECK(linkedMoves(v, kThreshold, -4.0).empty());
    v[kLink] = 1.0;
    const auto m = linkedMoves(v, kThreshold, -4.0);
    INFO("LINK on, THRESHOLD -4 -> -6: %zu move(s), CEILING -> %.1f", m.size(), m.empty() ? 0.0 : m[0].second);
    CHECK(m.size() == 1 && m[0].first == kCeiling && std::fabs(m[0].second + 3.0) < 1e-9);
    v[kCeiling] = -0.5;
    const auto c = linkedMoves(v, kCeiling, -1.0);
    CHECK(c.size() == 1 && c[0].first == kThreshold && std::fabs(c[0].second + 5.5) < 1e-9);
    v[kCeiling] = 0.0;
    v[kThreshold] = -2.0;
    const auto clamp = linkedMoves(v, kThreshold, -6.0);
    CHECK(clamp.size() == 1 && clamp[0].second == 0.0);
}

TEST(peakcitadel_presets_on_a_song) {
    const Buf s = song();
    const auto pr = presets();
    for (std::size_t k = 0; k < pr.size(); ++k) {
        const Buf y = run(info(), s, pr[k].values);
        double ceil = -1.0;
        for (auto [p, v] : pr[k].values)
            if (p == kCeiling) ceil = v;
        INFO("preset '%s': peak %.2f dBFS (ceiling %.1f), true peak %.2f dBTP, rms %.1f dB (input %.1f)", pr[k].name.c_str(), peakDb(y), ceil, truePeakDb(y),
             rmsDb(y), rmsDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) <= ceil + 0.02);
    }
}
