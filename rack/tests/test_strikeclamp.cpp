// HEM StrikeClamp - engine tests: neutral defaults / bypass, INPUT into the fixed threshold at every RATIO, MAX
// over-compression, ATTACK / RELEASE timing, MODEL colour, COMPRESSION OFF, OUTPUT / MIX / TRIM, AUTO MAKEUP, ANALOG
// NOISE, VU IN/GR/OUT + clip lamp, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "StrikeClampEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::strikeclamp;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<StrikeClampEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, double db, const Settings& s) {
    const Buf x = sine(f, db, 2.0);
    return toneDb(run(info(), x, s), f, 72000) - toneDb(x, f, 72000);
}
// level (dB) of a buffer segment
double segDb(const Buf& b, int from, int to) { return rmsDb(b, from, to); }
} // namespace

TEST(strikeclamp_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kInput, 18.0}, {kOutput, -6.0}, {kRatio, kRMax}, {kMix, 50.0}, {kNoise, kHum60}, {kBypass, 1.0}});
    INFO("song peak %.2f dBFS: defaults difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", peakDb(s), diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(strikeclamp_ratios) {
    // -10 dBFS tone with INPUT +24 = 14 dB over the 0 dBFS threshold (knee start), OUTPUT -24 cancels the drive
    double prev = 0.0;
    for (int r = kR4; r <= kR20; ++r) {
        const double g = gainAt(1000.0, -10.0, {{kInput, 24.0}, {kOutput, -24.0}, {kRatio, r}, {kModel, kModeB}});
        const double ideal = (1.0 - 1.0 / ratioOf(r)) * (14.0 - kneeOf(r, kModeB) / 2);
        INFO("RATIO %.0f: 14 dB over -> reduction %.2f dB (static curve %.2f)", ratioOf(r), -g, ideal);
        // the output-stage colour (MODE B, drive up to 0.5) takes up to ~1.5 dB more off a signal this hot
        CHECK(-g > ideal - 0.2 && -g < ideal + 1.8);
        CHECK(-g > prev);
        prev = -g;
    }
    const double under = gainAt(1000.0, -30.0, {{kInput, 6.0}, {kOutput, -6.0}});
    INFO("a tone 14 dB under the threshold: %+.3f dB", under);
    CHECK(std::fabs(under) < 0.05);
}

TEST(strikeclamp_max_overcompression) {
    // all buttons: the louder the input, the LOWER the output once well over the threshold
    // (gainAt includes the INPUT drive: output level = tone + gain; INPUT +24)
    const double la = -14.0 + gainAt(1000.0, -14.0, {{kInput, 24.0}, {kRatio, kRMax}, {kModel, kModeB}});
    const double lb = -2.0 + gainAt(1000.0, -2.0, {{kInput, 24.0}, {kRatio, kRMax}, {kModel, kModeB}});
    const double l20 = -2.0 + gainAt(1000.0, -2.0, {{kInput, 24.0}, {kRatio, kR20}, {kModel, kModeB}});
    INFO("MAX: 10 dB over -> out %.2f dBFS, 22 dB over -> out %.2f dBFS (RATIO 20 at 22 over: %.2f dBFS)", la, lb, l20);
    CHECK(lb < la - 1.0);
    CHECK(lb < l20 - 2.0);
}

TEST(strikeclamp_attack_release) {
    // a quiet -40 dBFS bed with a 0.5 s burst 20 dB over the threshold: attack 7 grabs within ~1 ms, attack 1 lets more of
    // the first millisecond through; release 7 recovers in ~0.2 s, release 1 is still pulling down after it
    Buf x = sine(1000.0, -40.0, 2.0);
    for (int i = 24000; i < 48000; ++i) for (auto& c : x.ch) c[static_cast<std::size_t>(i)] *= 100.0f;
    auto first = [&](double atk) {
        const Buf y = run(info(), x, {{kInput, 20.0}, {kAttack, atk}, {kRatio, kR20}, {kModel, kModeB}});
        return peakDb(y, 24000, 24048); // first ms of the burst
    };
    auto after = [&](double rel) {
        const Buf y = run(info(), x, {{kInput, 20.0}, {kRelease, rel}, {kRatio, kR20}, {kModel, kModeB}});
        return segDb(y, 48000 + 12000, 48000 + 16800) - segDb(y, 90000, 96000); // 250-350 ms after, vs settled
    };
    const double f1 = first(1.0), f7 = first(7.0), r1 = after(1.0), r7 = after(7.0);
    INFO("first ms of the burst: ATTACK 1 peak %.2f dBFS, ATTACK 7 %.2f dBFS; 300 ms after: RELEASE 1 %.2f dB, RELEASE 7 %.2f dB below settled", f1, f7, r1, r7);
    CHECK(f1 > f7 + 1.5);
    CHECK(r1 < -3.0);
    CHECK(std::fabs(r7) < 0.5);
}

TEST(strikeclamp_model_colour) {
    // 2nd harmonic of a 200 Hz tone under several dB of reduction: MODE A grittier than MODE B; no colour without reduction
    auto h2 = [](const Settings& s) {
        const Buf y = run(info(), sine(200.0, -10.0, 2.0), s);
        return toneDb(y, 400.0, 72000) - toneDb(y, 200.0, 72000);
    };
    const double a = h2({{kInput, 24.0}, {kModel, kModeA}}), bb = h2({{kInput, 24.0}, {kModel, kModeB}});
    const double clean = h2({{kInput, -6.0}, {kModel, kModeA}});
    INFO("2nd harmonic: MODE A %.1f dB, MODE B %.1f dB, under threshold %.1f dB", a, bb, clean);
    CHECK(a > bb + 6.0);
    CHECK(a > -50.0);
    CHECK(clean < -120.0);
}

TEST(strikeclamp_off_output_mix_trim) {
    const double off = gainAt(1000.0, -10.0, {{kInput, 20.0}, {kOutput, -20.0}, {kCompression, 0.0}});
    const double o = gainAt(1000.0, -30.0, {{kOutput, 6.0}});
    const double t = gainAt(1000.0, -30.0, {{kTrim, -6.0}});
    const double full = gainAt(1000.0, -10.0, {{kInput, 20.0}, {kOutput, -20.0}, {kRatio, kR20}, {kModel, kModeB}});
    const double half = gainAt(1000.0, -10.0, {{kInput, 20.0}, {kOutput, -20.0}, {kRatio, kR20}, {kModel, kModeB}, {kMix, 50.0}});
    const double expect = 20.0 * std::log10(0.5 * (1.0 + std::pow(10.0, full / 20.0)));
    INFO("COMPRESSION OFF %+.3f dB; OUTPUT +6 %+.2f; TRIM -6 %+.2f; full %+.2f, MIX 50 %+.2f (expected %+.2f)", off, o, t, full, half, expect);
    CHECK(std::fabs(off) < 0.01);
    CHECK(std::fabs(o - 6.0) < 0.05);
    CHECK(std::fabs(t + 6.0) < 0.05);
    CHECK(std::fabs(half - expect) < 0.4);
}

TEST(strikeclamp_auto_makeup) {
    const Buf x = sine(1000.0, -10.0, 8.0);
    const Buf off = run(info(), x, {{kInput, 24.0}, {kModel, kModeB}});
    const Buf on = run(info(), x, {{kInput, 24.0}, {kModel, kModeB}, {kAutoMakeup, 1.0}});
    const Buf low = run(info(), sine(1000.0, -40.0, 2.0), {{kInput, 12.0}, {kAutoMakeup, 1.0}});
    const double a = toneDb(off, 1000.0, 336000), b = toneDb(on, 1000.0, 336000), l = toneDb(low, 1000.0, 72000);
    INFO("INPUT +24, -10 dBFS tone: no makeup %.2f dBFS, AUTO MAKEUP %.2f dBFS; quiet -40 tone with AUTO %.2f dBFS (INPUT cancelled)", a, b, l);
    CHECK(b - a < -3.0); // the +24 INPUT is cancelled ...
    CHECK(b > -10.0 - 4.0); // ... and most of the reduction comes back
    CHECK(std::fabs(l + 40.0) < 0.1);
}

TEST(strikeclamp_noise) {
    const Buf x = sine(1000.0, -200.0, 2.0);
    const Buf n50 = run(info(), x, {{kNoise, kHum50}}), n60 = run(info(), x, {{kNoise, kHum60}});
    const double h50 = toneDb(n50, 50.0, 48000), h60 = toneDb(n60, 60.0, 48000);
    INFO("ANALOG NOISE: 50 Hz hum %.1f dBFS, 60 Hz hum %.1f dBFS, peak %.1f dBFS", h50, h60, peakDb(n60));
    CHECK(h50 > -84.0 && h50 < -72.0);
    CHECK(h60 > -84.0 && h60 < -72.0);
    CHECK(peakDb(n60) < -60.0);
}

TEST(strikeclamp_vu) {
    auto e = std::make_unique<StrikeClampEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kOutput, 3.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -18.0, 2.0), {}, 256, e.get());
    rack::Telemetry t;
    e->setParam(kMeter, kMeterIn);
    e->publish(t);
    const float vin = t.get(kTVu);
    e->setParam(kMeter, kMeterOut);
    e->publish(t);
    const float vout = t.get(kTVu);
    e->setParam(kOutput, 0.0);
    e->setParam(kInput, 20.0);
    run(info(), sine(1000.0, -10.0, 2.0), {}, 256, e.get());
    e->setParam(kMeter, kMeterGr);
    e->publish(t);
    const float vgr = t.get(kTVu);
    INFO("-18 dBFS sine: VU IN %.2f, OUT %.2f (OUTPUT +3); 20 dB over: VU GR %.2f (GR %.2f dB), clip %.0f", vin, vout, vgr, e->gr(), t.get(kTClip));
    CHECK(std::fabs(vin) < 0.1);
    CHECK(std::fabs(vout - 3.0) < 0.1);
    CHECK(std::fabs(vgr + e->gr()) < 1e-3 && vgr < -4.0);
    CHECK(t.get(kTClip) > 0.5f); // -10 dBFS + 20 dB drive - ~5 dB reduction = +5 dBFS: over 0 dBFS
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTClip) < 0.5f);
}

TEST(strikeclamp_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
