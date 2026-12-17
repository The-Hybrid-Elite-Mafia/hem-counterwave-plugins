// HEM VoicePress - engine tests: neutral defaults / bypass, GATE open / close with hysteresis + hold, COMPRESSION curve,
// OUTPUT CEILING never passed, COMP + CEILING LINK makeup, SIGNAL PATH stage switches, meters + RESET, presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "VoicePressEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::voicepress;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<VoicePressEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, double db, const Settings& s) {
    const Buf x = sine(f, db, 2.0);
    return toneDb(run(info(), x, s), f, 72000) - toneDb(x, f, 72000);
}
// a "phrase": 0.5 s of tone at `loud` dBFS, then 0.5 s at `quiet` dBFS (breath / room level)
Buf phrase(double loud, double quiet) {
    Buf x = sine(300.0, loud, 1.0);
    const float k = static_cast<float>(std::pow(10.0, (quiet - loud) / 20.0));
    for (auto& c : x.ch) for (std::size_t i = 24000; i < c.size(); ++i) c[i] *= k;
    return x;
}
} // namespace

TEST(voicepress_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kGate, -20.0}, {kComp, -24.0}, {kCeiling, -9.0}, {kLink, 1.0}, {kBypass, 1.0}});
    INFO("song peak %.2f dBFS: defaults difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", peakDb(s), diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(voicepress_gate) {
    // phrase at -12 dBFS, pause at -50: GATE -30 shuts the pause by ~60 dB, GATE OFF leaves it; the phrase itself is untouched
    const Buf x = phrase(-12.0, -50.0);
    const Buf g = run(info(), x, {{kGate, -30.0}});
    const Buf n = run(info(), x, {});
    const double pause = rmsDb(g, 36000, 48000) - rmsDb(n, 36000, 48000);
    const double loud = rmsDb(g, 4800, 22000) - rmsDb(n, 4800, 22000);
    INFO("GATE -30: pause %.1f dB, phrase %+.3f dB", pause, loud);
    CHECK(pause < -50.0);
    CHECK(std::fabs(loud) < 0.01);
    // hysteresis: a level 2 dB under the threshold keeps an open gate open (closes 4 dB under)
    const Buf h = run(info(), phrase(-12.0, -32.0), {{kGate, -30.0}});
    const Buf hn = run(info(), phrase(-12.0, -32.0), {});
    const double band = rmsDb(h, 36000, 48000) - rmsDb(hn, 36000, 48000);
    // ... but a tone that STARTS 2 dB under never opens it
    const Buf c = run(info(), sine(300.0, -32.0, 1.0), {{kGate, -30.0}});
    INFO("2 dB under after a phrase: %+.2f dB (stays open); 2 dB under from the start: %.1f dBFS (shut)", band, rmsDb(c, 24000, 48000));
    CHECK(std::fabs(band) < 0.05);
    CHECK(rmsDb(c, 24000, 48000) < -85.0);
    // hold: 40 ms after the drop the gate has not started closing
    const double at20 = rmsDb(g, 24000 + 480, 24000 + 960) - rmsDb(n, 24000 + 480, 24000 + 960);
    INFO("10-20 ms after the drop: %+.2f dB (held open)", at20);
    CHECK(std::fabs(at20) < 0.1);
}

TEST(voicepress_compression) {
    // threshold -18, 3:1, knee 6: a -6 dBFS tone is 12 dB over -> 8 dB reduction (ceiling moved out of the way)
    const double a = gainAt(1000.0, -6.0, {{kComp, -18.0}, {kCeiling, 0.0}});
    const double under = gainAt(1000.0, -30.0, {{kComp, -18.0}});
    INFO("COMPRESSION -18: -6 dBFS tone %+.2f dB (8 expected), -30 dBFS tone %+.3f dB", a, under);
    CHECK(std::fabs(a + 8.0) < 0.3);
    CHECK(std::fabs(under) < 0.02);
}

TEST(voicepress_ceiling_and_link) {
    const Buf s = gain(song(), 8.0); // peaks at +3.5 dBFS
    const Buf c1 = run(info(), s, {});
    const Buf c6 = run(info(), s, {{kCeiling, -6.0}});
    INFO("song +8 dB (peak %.2f dBFS): CEILING -1 -> peak %.3f dBFS; CEILING -6 -> %.3f dBFS", peakDb(s), peakDb(c1), peakDb(c6));
    CHECK(peakDb(c1) <= -1.0 + 1e-4);
    CHECK(peakDb(c6) <= -6.0 + 1e-4);
    CHECK(peakDb(c6) > -6.2);
    // LINK: COMPRESSION -18 -> makeup 12 dB + ceiling (-1) = +11 dB on a quiet tone
    const double off = gainAt(1000.0, -40.0, {{kComp, -18.0}});
    const double on = gainAt(1000.0, -40.0, {{kComp, -18.0}, {kLink, 1.0}});
    INFO("quiet tone: LINK off %+.2f dB, on %+.2f dB (expected %+.2f)", off, on, linkMakeupDb(-18.0, -1.0));
    CHECK(std::fabs(on - linkMakeupDb(-18.0, -1.0)) < 0.05);
    // a 0 dBFS peak tone lands near the ceiling (just under, the knee and the limiter share the last bit)
    const double full = 0.0 + gainAt(1000.0, 0.0, {{kComp, -18.0}, {kLink, 1.0}});
    INFO("0 dBFS tone with LINK: out %.2f dBFS", full);
    CHECK(full < -1.0 + 1e-3 && full > -2.0);
}

TEST(voicepress_signal_path) {
    const Buf x = phrase(-6.0, -50.0);
    const Settings base = {{kGate, -30.0}, {kComp, -10.0}, {kCeiling, -12.0}};
    auto with = [&](int k, double v) { Settings s = base; s.emplace_back(k, v); return run(info(), x, s); };
    const Buf all = run(info(), x, base), ng = with(kGateOn, 0.0), nc = with(kCompOn, 0.0), nl = with(kLimitOn, 0.0);
    INFO("pause: all %.1f dBFS, GATE out %.1f; phrase peak: all %.2f, COMPRESS out %.2f (ceiling still -12), LIMIT out %.2f",
         rmsDb(all, 36000, 48000), rmsDb(ng, 36000, 48000), peakDb(all, 4800, 22000), peakDb(nc, 4800, 22000), peakDb(nl, 4800, 22000));
    CHECK(rmsDb(ng, 36000, 48000) > rmsDb(all, 36000, 48000) + 40.0);
    CHECK(peakDb(nl, 4800, 22000) > -12.0 + 1.0);
    CHECK(peakDb(all, 4800, 22000) <= -12.0 + 1e-4);
    CHECK(diffDb(all, nc, 0) > -60.0); // without the compressor the limiter alone does all the work: a different sound
}

TEST(voicepress_meters) {
    auto e = std::make_unique<VoicePressEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kGate, -30.0);
    e->setParam(kComp, -10.0);
    e->setParam(kCeiling, -12.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -6.0, 1.0), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    INFO("-6 dBFS: IN %.2f (hold %.2f), GATE %.2f, COMP %.2f, LIM %.2f, TOTAL %.2f, OUT L %.2f R %.2f (hold %.2f)", t.get(kTIn), t.get(kTInHold),
         t.get(kTGate), t.get(kTComp), t.get(kTLim), t.get(kTTotal), t.get(kTOutL), t.get(kTOutR), t.get(kTOutHoldL));
    CHECK(std::fabs(t.get(kTIn) + 6.0f) < 0.1f);
    CHECK(std::fabs(t.get(kTInHold) + 6.0f) < 0.01f);
    CHECK(std::fabs(t.get(kTGate)) < 0.01f);
    CHECK(std::fabs(t.get(kTComp) - (2.0f / 3.0f) * 4.0f) < 0.4f); // 4 dB over a 6 dB knee: ~2.5 dB
    CHECK(std::fabs(t.get(kTTotal) - (t.get(kTComp) + t.get(kTLim) + t.get(kTGate))) < 1e-3f);
    CHECK(t.get(kTLim) > 3.0f);
    CHECK(t.get(kTOutHoldL) <= -12.0f + 1e-3f);
    run(info(), sine(1000.0, -60.0, 1.0), {}, 256, e.get());
    e->publish(t);
    const float gateGr = t.get(kTGate), hold = t.get(kTInHold);
    e->action(1);
    e->action(2);
    e->publish(t);
    INFO("quiet: GATE reduction %.1f dB; input hold %.2f -> after RESET %.1f; output hold after RESET %.1f", gateGr, hold, t.get(kTInHold), t.get(kTOutHoldL));
    CHECK(gateGr > 50.0f);
    CHECK(std::fabs(hold + 6.0f) < 0.01f);
    CHECK(t.get(kTInHold) < -200.0f);
    CHECK(t.get(kTOutHoldL) < -200.0f);
}

TEST(voicepress_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
