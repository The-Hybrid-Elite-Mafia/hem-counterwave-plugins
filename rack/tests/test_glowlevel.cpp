// HEM GlowLevel - engine tests: neutral defaults / bypass, COMPRESSION reduction (COMPRESS 3:1 vs LIMITER 20:1), GAIN
// makeup, HI FREQ emphasis, MIX / TRIM, AUTO MAKEUP, ANALOG NOISE, VU IN/GR/OUT, clip lamp, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GlowLevelEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::glowlevel;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<GlowLevelEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// steady-state gain on the last half second of a 2 s tone
double gainAt(double f, double db, const Settings& s) {
    const Buf x = sine(f, db, 2.0);
    return toneDb(run(info(), x, s), f, 72000) - toneDb(x, f, 72000);
}
} // namespace

TEST(glowlevel_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kGain, 50.0}, {kCompression, 80.0}, {kMix, 50.0}, {kTrim, 6.0}, {kNoise, kHum60}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(glowlevel_compression_modes) {
    // COMPRESSION 50 = threshold -20 dBFS. A -6 dBFS tone is 14 dB over: 3:1 takes ~9.3 dB, 20:1 ~13.3 dB
    const double c = gainAt(1000.0, -6.0, {{kCompression, 50.0}});
    const double l = gainAt(1000.0, -6.0, {{kCompression, 50.0}, {kMode, kLimiter}});
    const double under = gainAt(1000.0, -40.0, {{kCompression, 50.0}});
    INFO("COMPRESSION 50 (thr -20): -6 dBFS tone COMPRESS %+.2f dB, LIMITER %+.2f dB; -40 dBFS tone %+.3f dB", c, l, under);
    CHECK(std::fabs(c + 9.33) < 1.0);
    CHECK(std::fabs(l + 13.3) < 1.0);
    CHECK(std::fabs(under) < 0.05);
}

TEST(glowlevel_gain_mix_trim) {
    const double g = gainAt(1000.0, -30.0, {{kGain, 50.0}});
    const double t = gainAt(1000.0, -30.0, {{kTrim, -6.0}});
    // half MIX of a 20 dB reduction: 0.5 * (1 + 0.1) = -5.2 dB
    const double full = gainAt(1000.0, -6.0, {{kCompression, 100.0}, {kMode, kLimiter}});
    const double half = gainAt(1000.0, -6.0, {{kCompression, 100.0}, {kMode, kLimiter}, {kMix, 50.0}});
    const double expect = 20.0 * std::log10(0.5 * (1.0 + std::pow(10.0, full / 20.0)));
    INFO("GAIN 50 %+.2f dB (+15 expected); TRIM -6 %+.2f dB; LIMITER full %+.2f dB, MIX 50 %+.2f dB (expected %+.2f)", g, t, full, half, expect);
    CHECK(std::fabs(g - 15.0) < 0.05);
    CHECK(std::fabs(t + 6.0) < 0.05);
    CHECK(std::fabs(half - expect) < 0.3);
}

TEST(glowlevel_hifreq_emphasis) {
    // a bright 8 kHz tone just over the threshold: with EMPHASIS (knob 0) the detector hears it +12 dB louder
    const double flat = gainAt(8000.0, -18.0, {{kCompression, 50.0}});
    const double emph = gainAt(8000.0, -18.0, {{kCompression, 50.0}, {kHiFreq, 0.0}});
    const double low = gainAt(100.0, -18.0, {{kCompression, 50.0}, {kHiFreq, 0.0}});
    const double lowFlat = gainAt(100.0, -18.0, {{kCompression, 50.0}});
    INFO("8 kHz -18 dBFS: FLAT %+.2f dB, EMPHASIS max %+.2f dB; 100 Hz: FLAT %+.2f, EMPHASIS %+.2f", flat, emph, lowFlat, low);
    CHECK(emph < flat - 5.0);
    CHECK(std::fabs(low - lowFlat) < 0.5);
}

TEST(glowlevel_auto_makeup) {
    auto e = std::make_unique<GlowLevelEngine>();
    rack::applyDefaults(info(), *e);
    e->prepare(48000.0, 256, 2);
    const Buf x = sine(1000.0, -6.0, 8.0);
    const Buf off = run(info(), x, {{kCompression, 50.0}});
    const Buf on = run(info(), x, {{kCompression, 50.0}, {kAutoMakeup, 1.0}});
    const double a = toneDb(off, 1000.0, 336000), b = toneDb(on, 1000.0, 336000);
    INFO("8 s at -6 dBFS, COMPRESSION 50: no makeup %.2f dBFS, AUTO MAKEUP %.2f dBFS (adds %.2f dB of ~9.3 reduced)", a, b, b - a);
    CHECK(b - a > 5.0 && b - a < 8.0);
}

TEST(glowlevel_noise) {
    const Buf x = sine(1000.0, -200.0, 2.0);
    const Buf n0 = run(info(), x, {});
    const Buf n50 = run(info(), x, {{kNoise, kHum50}}), n60 = run(info(), x, {{kNoise, kHum60}});
    const double h50 = toneDb(n50, 50.0, 48000), h60 = toneDb(n60, 60.0, 48000), x50 = toneDb(n60, 50.0, 48000);
    INFO("ANALOG NOISE: 50 Hz hum %.1f dBFS, 60 Hz hum %.1f dBFS (60 mode at 50 Hz %.1f); OFF peak %.1f dBFS, 60 mode peak %.1f", h50, h60, x50,
         peakDb(n0), peakDb(n60));
    CHECK(h50 > -84.0 && h50 < -72.0);
    CHECK(h60 > -84.0 && h60 < -72.0);
    CHECK(x50 < h60 - 20.0);
    CHECK(peakDb(n0) < -150.0);
    CHECK(peakDb(n60) < -60.0);
}

TEST(glowlevel_vu) {
    auto e = std::make_unique<GlowLevelEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kCompression, 25.0); // threshold -10 dBFS: the -18 dBFS tone stays below the knee
    e->setParam(kGain, 10.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -18.0, 2.0), {}, 256, e.get());
    rack::Telemetry t;
    e->setParam(kMeter, kMeterIn);
    e->publish(t);
    const float vin = t.get(kTVu);
    e->setParam(kMeter, kMeterOut);
    e->publish(t);
    const float vout = t.get(kTVu);
    run(info(), sine(1000.0, 4.0, 2.0), {}, 256, e.get());
    e->setParam(kMeter, kMeterGr);
    e->publish(t);
    const float vgr = t.get(kTVu);
    INFO("-18 dBFS sine: VU IN %.2f, OUT %.2f (GAIN +3 dB, under thr); +4 dBFS: VU GR %.2f (GR %.2f dB)", vin, vout, vgr, e->gr());
    CHECK(std::fabs(vin) < 0.1);
    CHECK(std::fabs(vout - 3.0) < 0.1);
    CHECK(std::fabs(vgr + e->gr()) < 1e-3 && vgr < -8.0);
    e->action(1); // the +4 dBFS attack overshoot lit the lamp: clear it
    e->publish(t);
    CHECK(t.get(kTClip) < 0.5f);
    e->setParam(kGain, 100.0);
    e->setParam(kCompression, 0.0);
    run(info(), sine(1000.0, -12.0, 0.3), {}, 256, e.get());
    e->publish(t);
    CHECK(t.get(kTClip) > 0.5f);
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTClip) < 0.5f);
}

TEST(glowlevel_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
