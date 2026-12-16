// HEM V.P.R.A - engine tests: defaults / BYPASS = the input (latency aligned), every MAIN VOCAL TONE knob at its
// frequency, EQ FOCUS moving the bands (incl. CUSTOM), PROCESSING MODE scaling, RESONANCE CONTROL (fixed widths and
// DYNAMIC only while the band pokes out), DE-RESONATE finding and notching a ringing tone, SATURATION level + MIX,
// STEREO IMAGE, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "VpraEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::vpra;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<VpraEngine>(); };
        return p;
    }();
    return i;
}
constexpr int L = VpraEngine::kLatency;
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, const std::vector<std::pair<int, double>>& s) {
    const Buf o = run(info(), sine(f, -24.0, 0.6), s);
    return toneDb(o, f, 12000) + 24.0;
}
std::unique_ptr<VpraEngine> engine(const std::vector<std::pair<int, double>>& s) {
    auto e = std::make_unique<VpraEngine>();
    const auto ps = params();
    for (int k = 0; k < kNumParams; ++k) e->setParam(k, ps[static_cast<std::size_t>(k)].def);
    for (const auto& [k, v] : s) e->setParam(k, v);
    e->prepare(48000.0, 512, 2);
    return e;
}
} // namespace

TEST(vpra_defaults_and_bypass_are_the_input) {
    const Buf s = song();
    const Buf o = run(info(), s, {}), b = run(info(), s, {{kPresence, 9.0}, {kSatDrive, 70.0}, {kBypass, 1.0}});
    INFO("defaults: largest difference %.1f dB; BYPASS with everything on %.1f dB (after %d samples)", diffDb(s, o, L), diffDb(s, b, L), L);
    CHECK(diffDb(s, o, L) < -200.0);
    CHECK(diffDb(s, b, L) < -200.0);
}

TEST(vpra_tone_knobs_focus_and_mode) {
    const double body = gainAt(220.0, {{kBody, 6.0}}), mud = gainAt(400.0, {{kMud, 100.0}}), pres = gainAt(4000.0, {{kPresence, 6.0}});
    const double bright = gainAt(12000.0, {{kBrightness, 6.0}}), air = gainAt(18000.0, {{kAir, 6.0}}), lc = gainAt(40.0, {{kLowCut, 150.0}});
    INFO("BODY +6 at 220: %+.2f; MUD 100 at 400: %+.2f; PRESENCE +6 at 4k: %+.2f; BRIGHTNESS +6 at 12k: %+.2f; AIR +6 at 18k: %+.2f; LOW CUT 150 at 40 Hz %+.1f",
         body, mud, pres, bright, air, lc);
    CHECK(std::fabs(body - 6.0) < 0.3);
    CHECK(std::fabs(mud + 10.0) < 0.3);
    CHECK(std::fabs(pres - 6.0) < 0.3);
    CHECK(bright > 5.0);
    CHECK(air > 3.0);
    CHECK(lc < -30.0);
    const double music = gainAt(2500.0, {{kPresence, 6.0}, {kFocus, kMusic}}), custom = gainAt(1500.0, {{kPresence, 6.0}, {kFocus, kCustom}, {kPresF, 1500.0}});
    const double vocalAt1500 = gainAt(1500.0, {{kPresence, 6.0}});
    const double aggr = gainAt(4000.0, {{kPresence, 6.0}, {kProcMode, kAggressiveProc}}), modern = gainAt(4000.0, {{kPresence, 6.0}, {kProcMode, kModern}});
    INFO("EQ FOCUS MUSIC: presence at 2.5k %+.2f; CUSTOM presence 1.5k %+.2f (VOCAL there %+.2f); MODE MODERN %+.2f, AGGRESSIVE %+.2f",
         music, custom, vocalAt1500, modern, aggr);
    CHECK(std::fabs(music - 6.0) < 0.3);
    CHECK(std::fabs(custom - 6.0) < 0.3 && vocalAt1500 < 4.0);
    CHECK(std::fabs(modern - 7.5) < 0.3);
    CHECK(std::fabs(aggr - 9.0) < 0.3);
}

TEST(vpra_resonance_control_fixed_and_dynamic) {
    const double nar = gainAt(2500.0, {{kResAmount, 50.0}}), nar2 = gainAt(2500.0 * 1.12, {{kResAmount, 50.0}});
    const double broad2 = gainAt(2500.0 * 1.12, {{kResAmount, 50.0}, {kResMode, kBroad}});
    INFO("AMOUNT 50 (-9 dB): NARROW at 2.5k %+.2f, a 2nd up %+.2f; BROAD a 2nd up %+.2f", nar, nar2, broad2);
    CHECK(std::fabs(nar + 9.0) < 0.3);
    CHECK(broad2 < nar2 - 2.0);
    // DYNAMIC: a lone 2.5k tone (the band IS the signal) is cut; the same tone 20 dB under pink noise is not
    const double dynAlone = gainAt(2500.0, {{kResAmount, 100.0}, {kResMode, kDynamicRes}});
    Buf mix = pink(-14.0, 1.0);
    const Buf t = sine(2500.0, -40.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < mix.frames(); ++i) mix.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] += t.ch[0][static_cast<std::size_t>(i)];
    auto e = engine({{kResAmount, 100.0}, {kResMode, kDynamicRes}});
    run(info(), mix, {{kResAmount, 100.0}, {kResMode, kDynamicRes}}, 256, e.get());
    INFO("DYNAMIC: a lone 2.5 kHz tone %+.1f dB; a small 2.5 kHz tone inside loud pink noise: cut %.1f dB", dynAlone, e->resCutDb());
    CHECK(dynAlone < -15.0);
    CHECK(e->resCutDb() > -9.0);
}

TEST(vpra_deresonate_finds_and_notches_the_ring) {
    // pink noise with a ringing 2.8 kHz tone poking 15 dB out; DE-RESONATE around 2.5 kHz
    Buf in = pink(-20.0, 2.0);
    const Buf t = sine(2800.0, -30.0, 2.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < in.frames(); ++i) in.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] += t.ch[0][static_cast<std::size_t>(i)];
    const std::vector<std::pair<int, double>> s = {{kDeresMode, kIntelligent}, {kDeresAmount, 100.0}, {kDeresFreq, 2500.0}};
    auto e = engine(s);
    const Buf o = run(info(), in, s, 256, e.get());
    const Buf off = run(info(), in, {});
    const double ring = toneDb(o, 2800.0, 48000) - toneDb(off, 2800.0, 48000);
    const double noise = rmsDb(o, 48000) - rmsDb(off, 48000);
    auto ea = engine({{kDeresMode, kAggressive}, {kDeresAmount, 100.0}, {kDeresFreq, 2500.0}});
    const Buf oa = run(info(), in, {{kDeresMode, kAggressive}, {kDeresAmount, 100.0}, {kDeresFreq, 2500.0}}, 256, ea.get());
    INFO("ringing 2.8 kHz: INTELLIGENT found %.0f Hz, cut %.1f dB, tone %+.1f dB, whole level %+.2f dB; AGGRESSIVE cut %.1f dB, tone %+.1f",
         e->deresHz(), e->deresCutDb(), ring, noise, ea->deresCutDb(), toneDb(oa, 2800.0, 48000) - toneDb(off, 2800.0, 48000));
    CHECK(std::fabs(e->deresHz() / 2800.0 - 1.0) < 0.04);
    CHECK(ring < -3.5);
    CHECK(noise > -1.0);
    CHECK(ea->deresCutDb() < e->deresCutDb() - 2.0);
    // plain noise: nothing rings, nothing is cut
    auto en = engine(s);
    run(info(), pink(-20.0, 2.0), s, 256, en.get());
    INFO("plain pink noise: cut %.2f dB", en->deresCutDb());
    CHECK(en->deresCutDb() > -1.0);
}

TEST(vpra_saturation_and_image) {
    const Buf in = sine(200.0, -12.0, 1.0);
    for (int m = 0; m < 3; ++m) {
        const Buf o = run(info(), in, {{kSatDrive, 70.0}, {kSatMode, static_cast<double>(m)}});
        INFO("mode %d DRIVE 70: level %+.2f dB, 2nd %.1f, 3rd %.1f dB under", m, toneDb(o, 200.0, 24000) + 12.0, toneDb(o, 400.0, 24000) - toneDb(o, 200.0, 24000),
             toneDb(o, 600.0, 24000) - toneDb(o, 200.0, 24000));
        CHECK(std::fabs(toneDb(o, 200.0, 24000) + 12.0) < 0.6);
        CHECK(toneDb(o, 600.0, 24000) - toneDb(o, 200.0, 24000) > -40.0);
    }
    const Buf full = run(info(), in, {{kSatDrive, 100.0}, {kSatMode, kRich}}), half = run(info(), in, {{kSatDrive, 100.0}, {kSatMode, kRich}, {kSatMix, 50.0}});
    INFO("MIX 50: 2nd harmonic %.1f dB vs %.1f at MIX 100", toneDb(half, 400.0, 24000), toneDb(full, 400.0, 24000));
    CHECK(std::fabs(toneDb(half, 400.0, 24000) - toneDb(full, 400.0, 24000) + 6.02) < 0.3);
    // image: MONO kills the side, WIDTH 200 doubles it
    Buf st = sine(1000.0, -20.0, 1.0);
    for (auto& x : st.ch[1]) x = -x;
    const Buf mono = run(info(), st, {{kImageMode, kMonoImg}}), wide = run(info(), st, {{kWidth, 200.0}});
    INFO("side tone: MONO %.1f dB, WIDTH 200 %.2f dB", toneDb(mono, 1000.0, 24000), toneDb(wide, 1000.0, 24000));
    CHECK(toneDb(mono, 1000.0, 24000) < -100.0);
    CHECK(std::fabs(toneDb(wide, 1000.0, 24000) + 13.98) < 0.1);
}

TEST(vpra_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-26s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
