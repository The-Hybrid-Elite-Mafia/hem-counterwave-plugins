// HEM Stereo Phase Lab - engine tests: defaults = the input, WIDTH scales the side, MONO BASS keeps lows centred
// and leaves highs wide, MONO / INVERT / SWAP, BALANCE law, correlation readings, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PhaseLabEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::phaselab;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<PhaseLabEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// a pure side signal at f (L = +x, R = -x)
Buf sideTone(double f, double db) {
    Buf b = sine(f, db, 1.0);
    for (auto& x : b.ch[1]) x = -x;
    return b;
}
double sideDb(const Buf& o, double f) {
    Buf s = o;
    for (int i = 0; i < o.frames(); ++i) s.ch[0][static_cast<std::size_t>(i)] = 0.5f * (o.ch[0][static_cast<std::size_t>(i)] - o.ch[1][static_cast<std::size_t>(i)]);
    return toneDb(s, f, 24000);
}
} // namespace

TEST(phaselab_defaults_are_the_input) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real clip: largest difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -120.0);
}

TEST(phaselab_width_scales_the_side) {
    const Buf in = sideTone(1000.0, -20.0);
    const double w0 = sideDb(run(info(), in, {{kWidth, 0.0}}), 1000.0), w50 = sideDb(run(info(), in, {{kWidth, 50.0}}), 1000.0);
    const double w200 = sideDb(run(info(), in, {{kWidth, 200.0}}), 1000.0);
    INFO("side tone -20: WIDTH 0 %.1f dB, 50 %% %.2f dB, 200 %% %.2f dB", w0, w50, w200);
    CHECK(w0 < -100.0);
    CHECK(std::fabs(w50 + 26.02) < 0.05);
    CHECK(std::fabs(w200 + 13.98) < 0.05);
}

TEST(phaselab_mono_bass_centres_the_lows_only) {
    const Buf lo = sideTone(40.0, -20.0), hi = sideTone(2000.0, -20.0);
    const double l = sideDb(run(info(), lo, {{kMonoBassOn, 1.0}, {kMonoBass, 150.0}}), 40.0);
    const double h = sideDb(run(info(), hi, {{kMonoBassOn, 1.0}, {kMonoBass, 150.0}}), 2000.0);
    const double lOff = sideDb(run(info(), lo, {{kMonoBass, 150.0}}), 40.0);
    INFO("MONO BASS 150 Hz on: 40 Hz side %.1f dB, 2 kHz side %.2f dB; switch off: 40 Hz side %.2f dB", l, h, lOff);
    CHECK(l < -60.0);
    CHECK(std::fabs(h + 20.0) < 0.1);
    CHECK(std::fabs(lOff + 20.0) < 0.05);
}

TEST(phaselab_mono_invert_swap_and_balance) {
    Buf in = sine(500.0, -20.0, 1.0);
    for (auto& x : in.ch[1]) x *= 0.5f; // L louder than R
    const Buf sw = run(info(), in, {{kSwap, 1.0}});
    const Buf inv = run(info(), in, {{kInvertL, 1.0}});
    const Buf mo = run(info(), in, {{kMono, 1.0}});
    const Buf bal = run(info(), sine(500.0, -20.0, 1.0), {{kBalance, 100.0}});
    const Buf half = run(info(), sine(500.0, -20.0, 1.0), {{kBalance, 50.0}});
    INFO("SWAP: L %.2f R %.2f dB; MONO: L %.2f R %.2f; BALANCE +100: L %.1f R %.2f; +50: L %.2f (-3.01)",
         toneDb(sw, 500.0, 24000, -1, 0), toneDb(sw, 500.0, 24000, -1, 1), toneDb(mo, 500.0, 24000, -1, 0), toneDb(mo, 500.0, 24000, -1, 1),
         toneDb(bal, 500.0, 24000, -1, 0), toneDb(bal, 500.0, 24000, -1, 1), toneDb(half, 500.0, 24000, -1, 0));
    CHECK(std::fabs(toneDb(sw, 500.0, 24000, -1, 0) + 26.02) < 0.05);
    CHECK(std::fabs(toneDb(sw, 500.0, 24000, -1, 1) + 20.0) < 0.05);
    CHECK(std::fabs(toneDb(mo, 500.0, 24000, -1, 0) - toneDb(mo, 500.0, 24000, -1, 1)) < 0.01);
    CHECK(std::fabs(toneDb(mo, 500.0, 24000, -1, 0) + 22.5) < 0.1); // (1 + 0.5) / 2 = 0.75
    CHECK(toneDb(bal, 500.0, 24000, -1, 0) < -100.0 && std::fabs(toneDb(bal, 500.0, 24000, -1, 1) + 20.0) < 0.05);
    CHECK(std::fabs(toneDb(half, 500.0, 24000, -1, 0) + 23.01) < 0.05);
    // INVERT L on a correlated pair: correlation goes from +1 to -1
    PhaseLabEngine e, f;
    for (auto* x : {&e, &f}) {
        const auto ps = params();
        for (int k = 0; k < kNumParams; ++k) x->setParam(k, ps[static_cast<std::size_t>(k)].def);
        x->prepare(48000.0, 512, 2);
    }
    f.setParam(kInvertL, 1.0);
    run(info(), in, {}, 256, &e);
    run(info(), in, {{kInvertL, 1.0}}, 256, &f);
    INFO("correlation: as is %+.3f, INVERT L %+.3f; INVERT L level %.2f dB", e.correlation(), f.correlation(), toneDb(inv, 500.0, 24000, -1, 0));
    CHECK(e.correlation() > 0.99);
    CHECK(f.correlation() < -0.99);
}

TEST(phaselab_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-18s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
