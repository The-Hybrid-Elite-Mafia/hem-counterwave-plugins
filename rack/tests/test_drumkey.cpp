// HEM DrumKey - engine tests: neutral defaults (exact, delayed by the reported latency) / bypass, the focus band is
// retuned and the rest untouched, the hit gate (THRESHOLD), MONITOR, PROCESSED TRIM / FULL OUTPUT, the FOCUS pitch
// readout, LOW LATENCY mode, the clip lamps, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DrumKeyEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::drumkey;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<DrumKeyEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf mix(const Buf& a, const Buf& b) {
    Buf o = a;
    for (std::size_t c = 0; c < o.ch.size(); ++c)
        for (std::size_t i = 0; i < o.ch[c].size(); ++i) o.ch[c][i] += b.ch[c][i];
    return o;
}
std::unique_ptr<DrumKeyEngine> prepared(const Settings& s) {
    auto e = std::make_unique<DrumKeyEngine>();
    rack::applyDefaults(info(), *e);
    for (const auto& [i, v] : s) e->setParam(i, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
} // namespace

TEST(drumkey_defaults_and_bypass) {
    const Buf s = song();
    auto e = prepared({});
    const int L = e->latencySamples();
    const Buf o = run(info(), s, {}), b = run(info(), s, {{kShift, 700.0}, {kTrim, 6.0}, {kMonitor, 1.0}, {kBypass, 1.0}});
    INFO("latency %d samples; defaults: difference to the delayed input %.1f dB; MASTER BYPASS %.1f dB", L, diffDb(s, o, L), diffDb(s, b, L));
    CHECK(L == 1024);
    CHECK(diffDb(s, o, L) < -120.0);
    CHECK(diffDb(s, b, L) < -120.0);
}

TEST(drumkey_retunes_the_focus_band_only) {
    const Buf tone = sine(200.0, -12.0, 1.5), hat = sine(5000.0, -20.0, 1.5);
    const Buf x = mix(tone, hat);
    const Buf o = run(info(), x, {{kShift, 1200.0}, {kThreshold, -50.0}});
    INFO("200 Hz in the focus +1200 cents: 200 Hz %.1f dB, 400 Hz %.1f dB; 5 kHz outside it %+.2f dB", toneDb(o, 200.0, 36000), toneDb(o, 400.0, 36000),
         toneDb(o, 5000.0, 36000) + 20.0);
    CHECK(toneDb(o, 400.0, 36000) > -16.0);
    CHECK(toneDb(o, 200.0, 36000) < -30.0);
    CHECK(std::fabs(toneDb(o, 5000.0, 36000) + 20.0) < 0.3);
    const Buf d = run(info(), x, {{kShift, -200.0}, {kThreshold, -50.0}});
    INFO("-200 cents: 178.2 Hz %.1f dB", toneDb(d, 178.18, 36000));
    CHECK(toneDb(d, 178.18, 36000) > -16.0);
    // THRESHOLD above the tone: the hit gate stays shut, nothing is retuned
    const Buf g = run(info(), x, {{kShift, 1200.0}, {kThreshold, -3.0}});
    INFO("THRESHOLD -3 over a -12 dB tone: 200 Hz %.1f dB, 400 Hz %.1f dB", toneDb(g, 200.0, 36000), toneDb(g, 400.0, 36000));
    CHECK(std::fabs(toneDb(g, 200.0, 36000) + 12.0) < 0.3);
    CHECK(toneDb(g, 400.0, 36000) < -60.0);
    // moving the FOCUS off the tone leaves it alone
    const Buf f = run(info(), x, {{kShift, 1200.0}, {kThreshold, -50.0}, {kFocusLo, 500.0}, {kFocusHi, 2000.0}});
    INFO("focus 500-2000 Hz: 200 Hz %.1f dB", toneDb(f, 200.0, 36000));
    CHECK(std::fabs(toneDb(f, 200.0, 36000) + 12.0) < 0.5);
}

TEST(drumkey_monitor_trim_output) {
    const Buf x = mix(sine(311.0, -12.0, 1.0), sine(5000.0, -20.0, 1.0));
    const Buf m = run(info(), x, {{kMonitor, 1.0}});
    INFO("MONITOR: 311 Hz %.1f dB, 5 kHz %.1f dB", toneDb(m, 311.0, 24000), toneDb(m, 5000.0, 24000));
    CHECK(std::fabs(toneDb(m, 311.0, 24000) + 12.0) < 0.5);
    CHECK(toneDb(m, 5000.0, 24000) < -60.0);
    const Buf t = run(info(), x, {{kTrim, -6.0}, {kThreshold, -50.0}});
    INFO("PROCESSED TRIM -6: 311 Hz %+.2f dB, 5 kHz %+.2f dB", toneDb(t, 311.0, 24000) + 12.0, toneDb(t, 5000.0, 24000) + 20.0);
    CHECK(std::fabs(toneDb(t, 311.0, 24000) + 18.0) < 0.3);
    CHECK(std::fabs(toneDb(t, 5000.0, 24000) + 20.0) < 0.3);
    const Buf o = run(info(), x, {{kOutput, -10.0}});
    CHECK(std::fabs(toneDb(o, 5000.0, 24000) + 30.0) < 0.1);
}

TEST(drumkey_focus_readout_and_modes) {
    auto e = prepared({});
    run(info(), sine(150.0, -12.0, 1.0), {}, 256, e.get());
    INFO("FOCUS reads %.1f Hz for a 150 Hz drum tone", e->focusHz());
    CHECK(std::fabs(e->focusHz() - 150.0) < 2.0);
    const Buf s = song();
    auto l = prepared({{kMode, kLowLatency}});
    const int L = l->latencySamples();
    const Buf o = run(info(), s, {{kMode, kLowLatency}});
    const Buf r = run(info(), sine(200.0, -12.0, 1.0), {{kMode, kLowLatency}, {kShift, 1200.0}, {kThreshold, -50.0}});
    INFO("LOW LATENCY: %d samples, neutral difference %.1f dB; +1200 cents 400 Hz %.1f dB", L, diffDb(s, o, L), toneDb(r, 400.0, 24000));
    CHECK(L == 256);
    CHECK(diffDb(s, o, L) < -120.0);
    CHECK(toneDb(r, 400.0, 24000) > -16.0);
}

TEST(drumkey_speed_and_gate) {
    // SPEED is the gate's fade time: after one SPEED the retune is 63 % in
    auto f = prepared({{kSpeed, 15.0}}), s = prepared({{kSpeed, 50.0}});
    INFO("retune fade 15 ms after the hit: SPEED 15 ms %.2f, 50 ms %.2f", f->gateAfter(720), s->gateAfter(720));
    CHECK(std::fabs(f->gateAfter(720) - 0.632) < 0.01);
    CHECK(s->gateAfter(720) < 0.3);
    // a drum hit: the gate opens on the hit and closes after it
    Buf hit = silence(1.0);
    for (int i = 0; i < 9600; ++i) {
        const double env = std::exp(-i / 2400.0);
        hit.ch[0][static_cast<std::size_t>(i)] = hit.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(0.5 * env * std::sin(2.0 * 3.14159265358979 * 120.0 * i / 48000.0));
    }
    auto e = prepared({{kShift, 500.0}, {kThreshold, -30.0}});
    run(info(), Buf{48000.0, {std::vector<float>(hit.ch[0].begin(), hit.ch[0].begin() + 4800), std::vector<float>(hit.ch[1].begin(), hit.ch[1].begin() + 4800)}}, {},
        256, e.get());
    const double during = e->gate();
    run(info(), silence(0.6), {}, 256, e.get());
    INFO("gate during the hit %.2f, 0.6 s after it %.3f", during, e->gate());
    CHECK(during > 0.9);
    CHECK(e->gate() < 0.01);
}

TEST(drumkey_clip_and_presets) {
    auto e = prepared({{kOutput, 12.0}});
    run(info(), sine(1000.0, -6.0, 0.3), {}, 256, e.get());
    CHECK(e->outClip());
    CHECK(!e->inClip());
    run(info(), silence(0.2), {}, 256, e.get()); // the delayed hot tone leaves the plugin
    e->action(2);
    run(info(), sine(1000.0, -40.0, 0.3), {}, 256, e.get());
    CHECK(!e->outClip());
    const Buf s = song();
    for (std::size_t p = 0; p < info().presets.size(); ++p) {
        Settings st(info().presets[p].values.begin(), info().presets[p].values.end());
        const Buf o = run(info(), s, st);
        INFO("preset %-24s peak %+.1f dBFS", info().presets[p].name.c_str(), peakDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
