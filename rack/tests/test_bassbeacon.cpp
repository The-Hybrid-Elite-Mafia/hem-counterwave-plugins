// HEM BassBeacon - engine tests: neutral defaults / bypass, harmonics land at FREQUENCY..5x and match the bass level at
// INTENSITY 0 dB (level-linear), INTENSITY dB steps, DRY BASS OUT removes the fundamental, OUTPUT GAIN / -INF, the peak
// hold + clip lamp + reset, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BassBeaconEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::bassbeacon;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<BassBeaconEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf minus(const Buf& a, const Buf& b) {
    Buf d = a;
    for (std::size_t c = 0; c < d.ch.size(); ++c)
        for (std::size_t i = 0; i < d.ch[c].size(); ++i) d.ch[c][i] -= b.ch[c][i];
    return d;
}
} // namespace

TEST(bassbeacon_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {}), b = run(info(), s, {{kIntensity, 24.0}, {kDryBass, kDryOut}, {kOutput, -20.0}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, b, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, b, 0) < -200.0);
}

TEST(bassbeacon_harmonics) {
    // a 50 Hz tone under an 80 Hz FREQUENCY: harmonics at 100 / 150 / 200 Hz, the tone itself untouched
    const Buf x = sine(50.0, -12.0, 1.0);
    const Buf y = run(info(), x, {{kFrequency, 80.0}, {kIntensity, 0.0}});
    const Buf h = minus(y, x);
    const double fund = toneDb(y, 50.0, 24000) + 12.0;
    INFO("INTENSITY 0 dB: 50 Hz %+.2f dB; added 100 Hz %.1f, 150 Hz %.1f, 200 Hz %.1f, 250 Hz %.1f dB; added RMS %.2f vs bass RMS %.2f dB", fund,
         toneDb(h, 100.0, 24000), toneDb(h, 150.0, 24000), toneDb(h, 200.0, 24000), toneDb(h, 250.0, 24000), rmsDb(h, 24000, 48000),
         rmsDb(x, 24000, 48000));
    CHECK(std::fabs(fund) < 0.8);
    CHECK(toneDb(h, 100.0, 24000) > -30.0);
    CHECK(toneDb(h, 150.0, 24000) > -36.0);
    CHECK(std::fabs(rmsDb(h, 24000, 48000) - rmsDb(x, 24000, 48000)) < 1.0); // 0 dB = as loud as the bass
    // level-linear: 20 dB quieter bass -> 20 dB quieter harmonics
    const Buf xq = sine(50.0, -32.0, 1.0);
    const Buf hq = minus(run(info(), xq, {{kFrequency, 80.0}, {kIntensity, 0.0}}), xq);
    INFO("bass 20 dB quieter: harmonics %.2f dB quieter", rmsDb(h, 24000, 48000) - rmsDb(hq, 24000, 48000));
    CHECK(std::fabs(rmsDb(h, 24000, 48000) - rmsDb(hq, 24000, 48000) - 20.0) < 0.5);
    // INTENSITY steps in dB
    const Buf h6 = minus(run(info(), x, {{kFrequency, 80.0}, {kIntensity, -6.0}}), x);
    INFO("INTENSITY -6: %.2f dB under 0", rmsDb(h, 24000, 48000) - rmsDb(h6, 24000, 48000));
    CHECK(std::fabs(rmsDb(h, 24000, 48000) - rmsDb(h6, 24000, 48000) - 6.0) < 0.1);
    // a 1 kHz tone is above FREQUENCY: nothing added
    const Buf m = sine(1000.0, -12.0, 1.0);
    const Buf hm = minus(run(info(), m, {{kFrequency, 80.0}, {kIntensity, 12.0}}), m);
    INFO("1 kHz tone, INTENSITY +12: added %.1f dB (after the start click)", rmsDb(hm, 24000, 48000));
    CHECK(rmsDb(hm, 24000, 48000) < -70.0);
    // FREQUENCY moves the band: at 32 Hz the 50 Hz tone is above it and gets almost no harmonics
    const Buf h32 = minus(run(info(), x, {{kFrequency, 32.0}, {kIntensity, 0.0}}), x);
    INFO("FREQUENCY 32 Hz: added RMS %.1f dB (80 Hz: %.1f)", rmsDb(h32, 24000, 48000), rmsDb(h, 24000, 48000));
    CHECK(rmsDb(h32, 24000, 48000) < rmsDb(h, 24000, 48000) - 6.0);
}

TEST(bassbeacon_dry_out_and_output) {
    const Buf x = sine(50.0, -12.0, 1.0);
    const Buf o = run(info(), x, {{kFrequency, 120.0}, {kIntensity, 0.0}, {kDryBass, kDryOut}});
    INFO("DRY BASS OUT: 50 Hz %.1f dB, 100 Hz harmonic %.1f dB", toneDb(o, 50.0, 24000), toneDb(o, 100.0, 24000));
    CHECK(toneDb(o, 50.0, 24000) < -30.0);
    CHECK(toneDb(o, 100.0, 24000) > -30.0);
    const Buf t = sine(1000.0, -12.0, 0.5);
    const Buf g = run(info(), t, {{kOutput, -6.0}}), z = run(info(), t, {{kOutput, kOutputOff}});
    INFO("OUTPUT -6: %+.2f dB; -INF: %.1f dB", toneDb(g, 1000.0, 12000) + 12.0, peakDb(z));
    CHECK(std::fabs(toneDb(g, 1000.0, 12000) + 18.0) < 0.05);
    CHECK(peakDb(z) < -200.0);
}

TEST(bassbeacon_peak_hold_and_clip) {
    BassBeaconEngine e;
    e.prepare(48000.0, 512, 2);
    e.setParam(kFrequency, 80.0);
    e.setParam(kIntensity, 24.0);
    e.setParam(kOutput, 0.0);
    e.setParam(kDryBass, kDryIn);
    e.setParam(kBypass, 0.0);
    run(info(), sine(50.0, -3.0, 0.5), {}, 512, &e);
    INFO("hold after a hot 50 Hz with INTENSITY +24: %.1f dB, clip %d", e.holdDb(), e.clipped() ? 1 : 0);
    CHECK(e.clipped());
    run(info(), sine(1000.0, -200.0, 0.5), {{kIntensity, kIntensityOff}}, 512, &e); // let the harmonics die away
    e.action(1);
    run(info(), sine(1000.0, -20.0, 0.2), {}, 512, &e);
    INFO("after CLIP RESET and a -20 dB tone: hold %.1f dB, clip %d", e.holdDb(), e.clipped() ? 1 : 0);
    CHECK(!e.clipped());
    CHECK(std::fabs(e.holdDb() + 20.0) < 0.3);
}

TEST(bassbeacon_presets_on_a_song) {
    const Buf s = song();
    for (std::size_t p = 0; p < info().presets.size(); ++p) {
        Settings st(info().presets[p].values.begin(), info().presets[p].values.end());
        const Buf o = run(info(), s, st);
        INFO("preset %-18s peak %+.1f dBFS", info().presets[p].name.c_str(), peakDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
