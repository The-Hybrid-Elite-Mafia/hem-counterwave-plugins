// HEM Analog Tube Saturator - engine tests: defaults transparent (48-sample latency), unity small-signal gain,
// DRIVE / SATURATION harmonics, the three tube types and modes differ, 4x oversampling keeps aliasing down, HPF / LPF,
// TONE tilt, MIX, INPUT / OUTPUT, POWER / BYPASS, scope telemetry, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "TubeSaturatorEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::tubesat;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<TubeSaturatorEngine>(); };
        return p;
    }();
    return i;
}
constexpr int kLat = 48;
double lvl(const Buf& o, double f) { return toneDb(o, f, 24000); }
double harm(const Buf& o, double f0, int n) { return lvl(o, f0 * n) - lvl(o, f0); }
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(sat_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB after the %d-sample latency, peak %.2f dBFS", diffDb(s, o, kLat), kLat, peakDb(o));
    CHECK(diffDb(s, o, kLat) < -120.0);
    CHECK(peakDb(o) <= 0.0);
}

TEST(sat_quiet_signals_keep_their_level) {
    // small-signal gain = sqrt(G): DRIVE 0 is unity, DRIVE 10 lifts a quiet signal by 18 dB
    for (double d : {0.0, 5.0, 10.0})
        for (int t = 0; t < 3; ++t) {
            const Buf o = run(info(), sine(200.0, -60.0, 1.0), {{kDrive, d}, {kSaturation, 50.0}, {kTubeType, t}});
            const double want = -60.0 + d * 3.6 / 2.0;
            INFO("DRIVE %.0f, %s, -60 dBFS tone: %.2f dBFS (expected %.1f)", d, params()[kTubeType].format(t).c_str(), lvl(o, 200.0), want);
            CHECK(std::fabs(lvl(o, 200.0) - want) < 0.3);
        }
}

TEST(sat_drive_and_saturation_build_harmonics) {
    double last3 = -400.0;
    for (double d : {2.0, 5.0, 8.0}) {
        const Buf o = run(info(), sine(200.0, -12.0, 1.0), {{kDrive, d}});
        const double h3 = harm(o, 200.0, 3), h2 = harm(o, 200.0, 2);
        INFO("DRIVE %.0f, SATURATION 0: 3rd harmonic %.1f dB, 2nd %.1f dB (symmetric: no even harmonics)", d, h3, h2);
        CHECK(h3 > last3);
        CHECK(h2 < -90.0);
        last3 = h3;
    }
    double last2 = -400.0;
    for (double s : {20.0, 50.0, 100.0}) {
        const Buf o = run(info(), sine(200.0, -12.0, 1.0), {{kDrive, 4.0}, {kSaturation, s}});
        const double h2 = harm(o, 200.0, 2);
        INFO("DRIVE 4, SATURATION %.0f%%: 2nd harmonic %.1f dB", s, h2);
        CHECK(h2 > last2);
        CHECK(h2 > -50.0);
        last2 = h2;
    }
}

TEST(sat_tube_types_and_modes_differ) {
    const Buf in = sine(200.0, -12.0, 1.0);
    double h2[3], h3[3];
    for (int t = 0; t < 3; ++t) {
        const Buf o = run(info(), in, {{kDrive, 5.0}, {kSaturation, 50.0}, {kTubeType, t}});
        h2[t] = harm(o, 200.0, 2);
        h3[t] = harm(o, 200.0, 3);
        INFO("%s: 2nd %.1f dB, 3rd %.1f dB", params()[kTubeType].format(t).c_str(), h2[t], h3[t]);
    }
    CHECK(std::fabs(h2[0] - h2[1]) > 1.0 || std::fabs(h3[0] - h3[1]) > 1.0);
    CHECK(std::fabs(h2[0] - h2[2]) > 1.0 || std::fabs(h3[0] - h3[2]) > 1.0);
    double thd[3];
    for (int m = 0; m < 3; ++m) {
        const Buf o = run(info(), in, {{kDrive, 3.0}, {kMode, m}});
        double e = 0;
        for (int n = 2; n <= 9; ++n) e += std::pow(10.0, harm(o, 200.0, n) / 10.0);
        thd[m] = 10.0 * std::log10(e);
        INFO("MODE %s: harmonics (2nd..9th) %.1f dB under the tone", params()[kMode].format(m).c_str(), thd[m]);
    }
    CHECK(thd[1] > thd[0] + 3.0);
    CHECK(thd[2] > thd[1] - 1.0);
    // FUZZ is the rectifier-style one: by far the strongest even (2nd) harmonic, even with SATURATION at 0
    const double d2 = harm(run(info(), in, {{kDrive, 3.0}, {kMode, kDist}}), 200.0, 2);
    const double f2 = harm(run(info(), in, {{kDrive, 3.0}, {kMode, kFuzz}}), 200.0, 2);
    INFO("2nd harmonic: DIST %.1f dB, FUZZ %.1f dB", d2, f2);
    CHECK(f2 > d2 + 20.0);
}

TEST(sat_oversampling_keeps_aliasing_down) {
    // 7 kHz into FUZZ: its 7th harmonic (49 kHz) folds to 1 kHz when the curve runs at the host rate. The same curve
    // run 4x oversampled (the plugin) must leave far less there.
    const Buf in = sine(7000.0, -12.0, 1.0);
    const std::vector<std::pair<int, double>> set = {{kDrive, 6.0}, {kMode, kFuzz}};
    const Buf o = run(info(), in, set);
    TubeSaturatorEngine e;
    e.prepare(48000.0, 256, 2);
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, params()[static_cast<std::size_t>(i)].def);
    for (auto [k, v] : set) e.setParam(k, v);
    float z = 0.0f, zo = 0.0f;
    const float* zi[2] = {&z, &z};
    float* zp[2] = {&zo, &zo};
    e.process(zi, zp, 2, 1, nullptr, 0); // applies the settings
    Buf naive = silence(1.0);
    for (int i = 0; i < in.frames(); ++i)
        naive.ch[0][static_cast<std::size_t>(i)] = naive.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(e.shape(in.ch[0][static_cast<std::size_t>(i)]));
    const double a = lvl(o, 1000.0) - lvl(o, 7000.0), an = lvl(naive, 1000.0) - lvl(naive, 7000.0);
    INFO("FUZZ on 7 kHz: alias at 1 kHz %.1f dB under the tone oversampled, %.1f dB at the host rate", a, an);
    CHECK(a < an - 15.0);
    CHECK(a < -35.0);
}

TEST(sat_filters_and_tone) {
    const Buf lo = sine(60.0, -20.0, 1.0), hi = sine(12000.0, -20.0, 1.0);
    const double hp = lvl(run(info(), lo, {{kHpf, 240.0}}), 60.0) + 20.0;
    const double lp = lvl(run(info(), hi, {{kLpf, 3000.0}}), 12000.0) + 20.0;
    INFO("HPF 240 Hz on 60 Hz: %.1f dB (2 octaves, 12 dB/oct = -24), LPF 3 kHz on 12 kHz: %.1f dB", hp, lp);
    CHECK(hp < -20.0 && hp > -28.0);
    CHECK(lp < -20.0 && lp > -32.0); // the bilinear LPF falls faster near Nyquist
    for (double t : {-12.0, 12.0}) {
        const double l = lvl(run(info(), sine(60.0, -20.0, 1.0), {{kTone, t}}), 60.0) + 20.0;
        const double h = lvl(run(info(), sine(12000.0, -20.0, 1.0), {{kTone, t}}), 12000.0) + 20.0;
        INFO("TONE %+.0f: 60 Hz %+.1f dB, 12 kHz %+.1f dB", t, l, h);
        CHECK(std::fabs(l + t / 2.0) < 1.0);
        CHECK(std::fabs(h - t / 2.0) < 1.0);
    }
}

TEST(sat_mix_input_output) {
    const Buf in = sine(1000.0, -20.0, 1.0);
    const double io = lvl(run(info(), in, {{kInput, 6.0}, {kOutput, -10.0}}), 1000.0);
    INFO("INPUT +6, OUTPUT -10 (clean): %.2f dBFS (expected -24)", io);
    CHECK(std::fabs(io + 24.0) < 0.05);
    // MIX 0 = the dry signal even with heavy drive
    const Buf dry = run(info(), song(), {{kDrive, 8.0}, {kMode, kDist}, {kMix, 0.0}});
    INFO("MIX 0 with DIST drive 8: largest difference from the input %.1f dB", diffDb(song(), dry, kLat));
    CHECK(diffDb(song(), dry, kLat) < -120.0);
}

TEST(sat_power_and_bypass_pass_dry) {
    const Buf s = song();
    for (int k : {kPower, kBypass}) {
        const Buf o = run(info(), s, {{kDrive, 8.0}, {kMode, kFuzz}, {k, k == kPower ? 0.0 : 1.0}});
        INFO("%s: largest difference from the input %.1f dB", params()[static_cast<std::size_t>(k)].name.c_str(), diffDb(s, o, kLat));
        CHECK(diffDb(s, o, kLat) < -120.0);
    }
}

TEST(sat_scope_shows_the_output) {
    TubeSaturatorEngine e;
    e.prepare(48000.0, 256, 2);
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, params()[static_cast<std::size_t>(i)].def);
    const Buf in = sine(375.0, -6.0, 0.5);
    Buf o = silence(0.5);
    for (int s = 0; s + 256 <= in.frames(); s += 256) {
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, nullptr, 0);
    }
    rack::Telemetry t;
    e.publish(t);
    double mx = 0;
    for (int k = 0; k < kScopeN; ++k) mx = std::max(mx, static_cast<double>(std::fabs(t.get(kTScope + k))));
    INFO("scope of a -6 dBFS sine: peak %.3f (0.501 expected), first point %.3f (starts at a rising zero crossing)", mx,
         static_cast<double>(t.get(kTScope)));
    CHECK(std::fabs(mx - 0.501) < 0.01);
    CHECK(std::fabs(t.get(kTScope)) < 0.05f);
}

TEST(sat_every_preset_is_safe) {
    const Buf s = song();
    for (const auto& pr : presets()) {
        const Buf o = run(info(), s, std::vector<std::pair<int, double>>(pr.values.begin(), pr.values.end()));
        INFO("preset %-32s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
