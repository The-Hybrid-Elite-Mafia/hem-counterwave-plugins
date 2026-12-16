// HEM Tube Preamp - engine tests: defaults transparent (48-sample latency), unity small-signal gain at any DRIVE,
// DRIVE adds harmonics, the three tubes (12AX7 / 12AU7 even harmonics, 6L6 odd only), CHARACTER, GAIN / OUTPUT,
// tone stack at its FREQ knobs, PRESENCE, HPF / LPF, 4x oversampling keeps aliasing down, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "TubePreampEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::tubepre;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<TubePreampEngine>(); };
        return p;
    }();
    return i;
}
constexpr int kLat = TubePreampEngine::kLatency;
double lvl(const Buf& o, double f) { return toneDb(o, f, 24000); }
double gainAt(double f, double level, const std::vector<std::pair<int, double>>& s) {
    const Buf in = sine(f, level, 1.0);
    return lvl(run(info(), in, s), f) - lvl(in, f);
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(tubepre_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB after %d samples of latency", diffDb(s, o, kLat), kLat);
    CHECK(diffDb(s, o, kLat) < -120.0);
}

TEST(tubepre_drive_is_level_matched_at_nominal) {
    // a -18 dBFS RMS sine (-15 dBFS peak) keeps its level at any DRIVE; quieter tones come up, louder ones squash
    for (int t = 0; t < 3; ++t)
        for (double d : {2.0, 6.0, 10.0}) {
            const double g = gainAt(1000.0, -15.0, {{kDrive, d}, {kTube, t}});
            const double q = gainAt(1000.0, -40.0, {{kDrive, d}, {kTube, t}}), l = gainAt(1000.0, -3.0, {{kDrive, d}, {kTube, t}});
            INFO("%s DRIVE %.0f: nominal tone %+.2f dB, -40 dBFS tone %+.2f dB, -3 dBFS tone %+.2f dB", params()[kTube].format(t).c_str(), d, g, q, l);
            CHECK(std::fabs(g) < 1.0);
            CHECK(q >= g - 0.1 && l <= g + 0.1);
        }
}

TEST(tubepre_drive_adds_harmonics_and_tubes_differ) {
    double prev = -300.0;
    for (double d : {1.0, 4.0, 8.0}) {
        const Buf o = run(info(), sine(200.0, -12.0, 1.0), {{kDrive, d}});
        const double h3 = lvl(o, 600.0) - lvl(o, 200.0);
        INFO("12AX7 DRIVE %.0f: 3rd harmonic %.1f dB", d, h3);
        CHECK(h3 > prev);
        prev = h3;
    }
    const auto h2 = [](int tube) {
        const Buf o = run(info(), sine(200.0, -12.0, 1.0), {{kDrive, 6.0}, {kTube, tube}});
        return lvl(o, 400.0) - lvl(o, 200.0);
    };
    const double ax = h2(k12AX7), au = h2(k12AU7), l6 = h2(k6L6);
    INFO("DRIVE 6, 2nd harmonic: 12AX7 %.1f dB, 12AU7 %.1f dB, 6L6 (push-pull) %.1f dB", ax, au, l6);
    CHECK(ax > -40.0 && au > -50.0);
    CHECK(l6 < -80.0);
}

TEST(tubepre_character_changes_bias_and_top) {
    const auto h2 = [](int ch) {
        const Buf o = run(info(), sine(200.0, -12.0, 1.0), {{kDrive, 3.0}, {kTube, k6L6}, {kCharacter, ch}});
        return lvl(o, 400.0) - lvl(o, 200.0);
    };
    const double c = h2(kClean), w = h2(kWarm), v = h2(kVintage);
    const double topW = gainAt(14000.0, -40.0, {{kCharacter, kWarm}}), topV = gainAt(14000.0, -40.0, {{kCharacter, kVintage}});
    const double bump = gainAt(80.0, -40.0, {{kCharacter, kVintage}});
    INFO("6L6 2nd harmonic: CLEAN %.1f, WARM %.1f, VINTAGE %.1f dB; 14 kHz WARM %+.2f, VINTAGE %+.2f; VINTAGE 80 Hz %+.2f", c, w, v, topW, topV, bump);
    CHECK(w > c + 20.0 && v > w);
    CHECK(topW < -1.5 && topV < topW - 2.0);
    CHECK(bump > 1.0);
}

TEST(tubepre_gain_and_output_set_the_level) {
    CHECK(std::fabs(gainAt(1000.0, -40.0, {{kGain, 12.0}}) - 12.0) < 0.05);
    CHECK(std::fabs(gainAt(1000.0, -40.0, {{kOutput, -9.0}}) + 9.0) < 0.05);
    CHECK(std::fabs(gainAt(1000.0, -40.0, {{kGain, 20.0}, {kOutput, -20.0}})) < 0.05);
}

TEST(tubepre_tone_stack_works_at_its_freq_knobs) {
    const double b = gainAt(40.0, -30.0, {{kBass, 9.0}, {kBassFreq, 200.0}});
    const double m = gainAt(3000.0, -30.0, {{kMid, -9.0}, {kMidFreq, 3000.0}});
    const double t = gainAt(16000.0, -30.0, {{kTreble, 9.0}, {kTrebleFreq, 5000.0}});
    const double moved = gainAt(3000.0, -30.0, {{kMid, -9.0}, {kMidFreq, 500.0}});
    const double pr = gainAt(4500.0, -30.0, {{kPresence, 10.0}});
    INFO("BASS +9 @200 seen at 40 Hz %+.2f; MID -9 @3k %+.2f (moved to 500 Hz: %+.2f at 3k); TREBLE +9 @5k at 16 kHz %+.2f; PRESENCE 10 %+.2f",
         b, m, moved, t, pr);
    CHECK(std::fabs(b - 9.0) < 0.8);
    CHECK(std::fabs(m + 9.0) < 0.3);
    CHECK(moved > -1.5);
    CHECK(std::fabs(t - 9.0) < 0.8);
    CHECK(std::fabs(pr - 8.0) < 0.3);
}

TEST(tubepre_filters) {
    const double hp = gainAt(40.0, -30.0, {{kHpf, 160.0}}), lp = gainAt(15000.0, -30.0, {{kLpf, 5000.0}});
    INFO("HPF 160 Hz at 40 Hz %+.1f dB; LPF 5 kHz at 15 kHz %+.1f dB", hp, lp);
    CHECK(hp < -20.0);
    CHECK(lp < -15.0);
}

TEST(tubepre_oversampling_keeps_aliasing_down) {
    // a hard-driven 7.5 kHz tone: its 3rd harmonic (22.5 kHz) and 5th (37.5 kHz) would fold to 25.5 / 10.5 kHz
    // against the same curve run naively at 1x
    const Buf in = sine(7500.0, -6.0, 1.0);
    const Buf o = run(info(), in, {{kDrive, 10.0}});
    TubePreampEngine e;
    e.prepare(48000.0, 256, 2);
    rack::applyDefaults(info(), e);
    e.setParam(kDrive, 10.0);
    Buf warm = silence(0.01);
    run(info(), warm, {}, 256, &e); // the engine applies its settings at the start of a block
    Buf naive = in;
    for (auto& ch : naive.ch)
        for (auto& x : ch) x = static_cast<float>(e.stage(x));
    const double alias = lvl(o, 10500.0) - lvl(o, 7500.0), aliasNaive = lvl(naive, 10500.0) - lvl(naive, 7500.0);
    INFO("DRIVE 10 on 7.5 kHz: folded 5th harmonic at 10.5 kHz %.1f dB below the tone (naive 1x: %.1f dB)", -alias, -aliasNaive);
    CHECK(alias < aliasNaive - 15.0);
}

TEST(tubepre_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-20s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
