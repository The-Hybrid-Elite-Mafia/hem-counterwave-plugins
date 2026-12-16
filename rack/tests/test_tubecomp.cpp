// HEM Tube Compressor - engine tests: defaults transparent, vari-mu ratio grows with level, FET grabs fastest, OPTO
// memory, DRIVE harmonics at unity small-signal gain, OVERSAMPLE cuts aliasing (+ its latency), AUTO GAIN, BYPASS keeps
// the tube, POWER off = dry, KNEE, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "CompTestUtil.h"
#include "TubeCompressorEngine.h"
#include "tests/TestHarness.h"

using namespace hem;
using namespace hem::tubecomp;
using namespace hem::rtest;
using namespace hem::ctest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<TubeCompressorEngine>(); };
        return p;
    }();
    return i;
}
} // namespace

TEST(tube_defaults_are_transparent_and_never_clip) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB, output peak %.2f dBFS", diffDb(s, o), peakDb(o));
    CHECK(diffDb(s, o) < -120.0);
    CHECK(peakDb(o) <= 0.0);
}

TEST(tube_varimu_ratio_grows_with_level) {
    // TUBE, ratio 4:1, thr -30: 3 dB over squeezes far less than 4:1 would; 20 dB over is close to the full 4:1
    const auto red = [](double lvl) {
        const Buf o = run(info(), sine(1000.0, lvl, 3.0), {{kThreshold, -30.0}, {kRatio, 4.0}, {kAttack, 5.0}, {kRelease, 100.0}});
        return lvl - settled(o);
    };
    const double r3 = red(-27.0), r20 = red(-10.0);
    INFO("TUBE 4:1: 3 dB over -> %.2f dB reduction (fixed 4:1 would be 2.25), 20 dB over -> %.2f dB (4:1 = 15)", r3, r20);
    CHECK(r3 < 0.6 * 2.25);
    CHECK(std::fabs(r20 - 15.0) < 0.8);
}

TEST(tube_fet_grabs_fastest) {
    const Buf h = hits(-6.0, 2.0);
    double front[3];
    for (int c = 0; c < 3; ++c)
        front[c] = pk(run(info(), h, {{kThreshold, -30.0}, {kRatio, 8.0}, {kAttack, 0.3}, {kRelease, 100.0}, {kCharacter, c}}), 1.6, 1.602);
    INFO("first 2 ms of a hit: TUBE %.1f, OPTO %.1f, FET %.1f dBFS", front[0], front[1], front[2]);
    CHECK(front[2] < front[0] - 1.0);
    CHECK(front[2] < front[1] - 1.0);
}

TEST(tube_drive_adds_harmonics_at_unity_gain) {
    // a quiet tone keeps its level (unity small-signal gain), a loud one grows 2nd + 3rd harmonics with DRIVE
    const Buf q = run(info(), sine(200.0, -40.0, 1.0), {{kDrive, 10.0}});
    INFO("-40 dBFS tone through DRIVE 10: %.2f dBFS", settled(q, 200.0));
    CHECK(std::fabs(settled(q, 200.0) + 40.0) < 0.3);
    double last = -400.0;
    for (double d : {0.0, 3.0, 6.0, 10.0}) {
        const Buf o = run(info(), sine(200.0, -6.0, 1.0), {{kDrive, d}});
        const double h2 = toneDb(o, 400.0, 24000) - toneDb(o, 200.0, 24000), h3 = toneDb(o, 600.0, 24000) - toneDb(o, 200.0, 24000);
        INFO("DRIVE %.0f: 2nd harmonic %.1f dB, 3rd %.1f dB under the tone", d, h2, h3);
        CHECK(h2 > last);
        if (d > 0) CHECK(h3 > -80.0);
        last = h2;
    }
}

TEST(tube_oversample_cuts_aliasing) {
    // a 9.5 kHz tone driven hard: its 5th harmonic (47.5 kHz) folds back to 48 - 47.5 = 0.5 kHz without oversampling
    const Buf in = sine(9500.0, -3.0, 1.0);
    const Buf off = run(info(), in, {{kDrive, 10.0}});
    const Buf on = run(info(), in, {{kDrive, 10.0}, {kOversample, 1.0}});
    const double a0 = toneDb(off, 500.0, 24000), a1 = toneDb(on, 500.0, 24000);
    INFO("alias at 500 Hz: OVERSAMPLE off %.1f dBFS, on %.1f dBFS", a0, a1);
    CHECK(a1 < a0 - 10.0);
    TubeCompressorEngine e;
    setUp(e, info(), {{kOversample, 1.0}}, 256);
    float z[256] = {}, o2[256] = {};
    const float* ip[2] = {z, z};
    float* op[2] = {o2, o2};
    e.process(ip, op, 2, 256, nullptr, 0);
    INFO("OVERSAMPLE latency %d samples", e.latencySamples());
    CHECK(e.latencySamples() == 32);
}

TEST(tube_auto_gain_gives_back_level) {
    const Buf in = sine(1000.0, -6.0, 2.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -30.0}, {kRatio, 4.0}, {kCharacter, kFet}, {kAttack, 1.0}};
    auto as = set;
    as.push_back({kAutoGain, 1.0});
    const double off = settled(run(info(), in, set)), on = settled(run(info(), in, as));
    INFO("thr -30 4:1: AUTO GAIN off %.2f dBFS, on %.2f dBFS (expects +9 dB = what a -18 dBFS level loses)", off, on);
    CHECK(std::fabs(on - off - 9.0) < 0.3);
}

TEST(tube_bypass_keeps_the_tube_power_off_is_dry) {
    // BYPASS takes out the gain cell only: the result is the same as the tube stage alone (DRIVE, threshold at 0)
    const Buf in = sine(200.0, -6.0, 1.5);
    const Buf by = run(info(), in, {{kThreshold, -30.0}, {kDrive, 6.0}, {kBypass, 1.0}});
    const Buf tube = run(info(), in, {{kDrive, 6.0}});
    const Buf comp = run(info(), in, {{kThreshold, -30.0}, {kDrive, 6.0}});
    const double h2 = toneDb(by, 400.0, 24000) - toneDb(by, 200.0, 24000);
    INFO("BYPASS: %.2f dBFS (tube alone %.2f, compressing %.2f), 2nd harmonic still %.1f dB under the tone", settled(by, 200.0),
         settled(tube, 200.0), settled(comp, 200.0), h2);
    CHECK(diffDb(by, tube) < -120.0);
    CHECK(settled(comp, 200.0) < settled(by, 200.0) - 6.0);
    CHECK(h2 > -60.0);
    const Buf s = song();
    const Buf off = run(info(), s, {{kThreshold, -30.0}, {kDrive, 6.0}, {kPower, 0.0}});
    INFO("POWER off: largest difference from the input %.1f dB", diffDb(s, off, 0, 4800));
    CHECK(diffDb(s, off, 0, 4800) < -120.0);
}

TEST(tube_knee_soft_to_hard) {
    const Buf in = sine(1000.0, -20.0, 3.0);
    const double hard = -20.0 - settled(run(info(), in, {{kThreshold, -20.0}, {kCharacter, kFet}, {kKnee, 100.0}}));
    const double soft = -20.0 - settled(run(info(), in, {{kThreshold, -20.0}, {kCharacter, kFet}, {kKnee, 0.0}}));
    INFO("tone at the threshold, 4:1 FET: KNEE HARD %.2f dB, SOFT %.2f dB (expected 0 / 1.125)", hard, soft);
    CHECK(hard < 0.05);
    CHECK(std::fabs(soft - 1.125) < 0.3);
}

TEST(tube_every_preset_is_safe) {
    const Buf s = song();
    for (const auto& pr : presets()) {
        const Buf o = run(info(), s, std::vector<std::pair<int, double>>(pr.values.begin(), pr.values.end()));
        INFO("preset %-24s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 6.0);
    }
}
