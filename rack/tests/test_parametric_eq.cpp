// HEM Parametric EQ - engine tests: every control measured on test tones, pink noise and real song clips.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ParamEqEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::peq;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ParamEqEngine>(); };
        return p;
    }();
    return i;
}
// gain (dB) the EQ applies to a sine at f with the given settings (measured after the filters settle)
double gainAt(double f, std::vector<std::pair<int, double>> s, double fs = 48000.0) {
    const Buf in = sine(f, -20.0, 1.2, fs);
    const Buf out = run(info(), in, s);
    const int from = static_cast<int>(0.6 * fs);
    return toneDb(out, f, from) - toneDb(in, f, from);
}
} // namespace

TEST(peq_defaults_are_transparent) {
    const Buf in = gain(readWav(dataPath("real_suno/fyi_roll_clean_7.0-9.0s.wav")), 0.0);
    CHECK(in.frames() > 10000);
    const Buf out = run(info(), in, {});
    INFO("default settings: largest difference %.1f dB", diffDb(in, out));
    CHECK(diffDb(in, out) < -120.0);
}

TEST(peq_every_bell_band_hits_its_gain_exactly) {
    for (int b = 1; b <= 3; ++b) {
        const double f = b == 1 ? 120.0 : (b == 2 ? 1000.0 : 4000.0);
        for (double g : {12.0, -9.0}) {
            const double m = gainAt(f, {{bandFreq(b), f}, {bandGain(b), g}, {bandQ(b), 1.0}});
            INFO("band %d at %.0f Hz %+0.f dB -> measured %+.2f dB", b + 1, f, g, m);
            CHECK_NEAR(m, g, 0.15);
        }
    }
    // a bell high up does not cramp (analog-matched): +12 dB at 15 kHz, 44.1 kHz
    const double m = gainAt(15000.0, {{bandFreq(3), 9000.0}, {bandGain(3), 12.0}, {bandQ(3), 1.0}}, 44100.0);
    const double want = targetDb([] { Settings s; s.f[3] = 9000; s.g[3] = 12; s.q = {1, 1, 1, 1, 1, 1}; s.f[0] = 60; s.f[1] = 150; s.f[2] = 600; s.f[4] = 6000; s.f[5] = 12000; return s; }(), 15000.0);
    INFO("9 kHz bell at 15 kHz: measured %+.2f dB, analog %+.2f dB", m, want);
    CHECK_NEAR(m, want, 0.6);
}

TEST(peq_freq_and_q_knobs_move_the_bell) {
    const double at1k = gainAt(1000.0, {{bandFreq(2), 1000.0}, {bandGain(2), 12.0}});
    const double moved = gainAt(1000.0, {{bandFreq(2), 3000.0}, {bandGain(2), 12.0}});
    INFO("bell at 1 kHz: %+.2f dB at 1 kHz; moved to 3 kHz: %+.2f dB at 1 kHz", at1k, moved);
    CHECK(at1k - moved > 6.0);
    const double wide = gainAt(2000.0, {{bandFreq(2), 1000.0}, {bandGain(2), 12.0}, {bandQ(2), 0.5}});
    const double narrow = gainAt(2000.0, {{bandFreq(2), 1000.0}, {bandGain(2), 12.0}, {bandQ(2), 6.0}});
    INFO("one octave above a +12 dB bell: Q 0.5 %+.2f dB, Q 6 %+.2f dB", wide, narrow);
    CHECK(wide > 6.0);
    CHECK(narrow < 1.0);
}

TEST(peq_shelves_and_air) {
    const double low = gainAt(30.0, {{bandFreq(0), 200.0}, {bandGain(0), 8.0}});
    const double high = gainAt(16000.0, {{bandFreq(4), 3000.0}, {bandGain(4), -6.0}});
    const double air = gainAt(18000.0, {{bandFreq(5), 10000.0}, {bandGain(5), 5.0}});
    const double airLow = gainAt(1000.0, {{bandFreq(5), 10000.0}, {bandGain(5), 5.0}});
    INFO("low shelf +8 @200: %+.2f dB at 30 Hz; high shelf -6 @3k: %+.2f at 16k; air +5 @10k: %+.2f at 18k, %+.2f at 1k", low, high, air, airLow);
    CHECK_NEAR(low, 8.0, 0.4);
    CHECK_NEAR(high, -6.0, 0.4);
    CHECK_NEAR(air, 5.0, 0.6);
    CHECK(std::fabs(airLow) < 0.2);
}

TEST(peq_high_and_low_pass_slopes) {
    const double slopes[3] = {6.0, 12.0, 24.0};
    for (int s = 0; s < 3; ++s) {
        const double hp = gainAt(50.0, {{kHpFreq, 200.0}, {kHpSlope, s}});
        const double lp = gainAt(16000.0, {{kLpFreq, 4000.0}, {kLpSlope, s}});
        INFO("%2.0f dB/oct: HP 200 Hz at 50 Hz %+.1f dB, LP 4 kHz at 16 kHz %+.1f dB", slopes[s], hp, lp);
        CHECK_NEAR(hp, -slopes[s] * 2.0, slopes[s] * 0.3 + 1.0);
        CHECK(lp < -slopes[s] * 1.6);
    }
    CHECK(std::fabs(gainAt(50.0, {{kHpFreq, 200.0}, {kHpSlope, 3}})) < 0.01); // OFF
}

TEST(peq_global_gain_and_mix) {
    CHECK_NEAR(gainAt(1000.0, {{kInGain, 6.0}}), 6.0, 0.02);
    CHECK_NEAR(gainAt(1000.0, {{kOutGain, -9.5}}), -9.5, 0.02);
    const double half = gainAt(1000.0, {{bandFreq(2), 1000.0}, {bandGain(2), 12.0}, {kMix, 50.0}});
    const double dry = gainAt(1000.0, {{bandFreq(2), 1000.0}, {bandGain(2), 12.0}, {kMix, 0.0}});
    INFO("+12 dB bell at 50%% wet: %+.2f dB (expected %+.2f), at 0%%: %+.2f", half, 20 * std::log10(0.5 + 0.5 * std::pow(10, 0.6)), dry);
    CHECK_NEAR(half, 20 * std::log10(0.5 + 0.5 * std::pow(10, 0.6)), 0.1);
    CHECK(std::fabs(dry) < 0.01);
}

TEST(peq_linear_and_minimum_phase_modes) {
    for (int mode : {static_cast<int>(kLinearPhase), static_cast<int>(kMinimumPhase)}) {
        const double m = gainAt(1000.0, {{kMode, mode}, {bandFreq(2), 1000.0}, {bandGain(2), 12.0}});
        const double hp = gainAt(50.0, {{kMode, mode}, {kHpFreq, 200.0}, {kHpSlope, 1}});
        INFO("%s: +12 dB bell -> %+.2f dB, 12 dB/oct HP at 2 octaves -> %+.2f dB", mode == kLinearPhase ? "LINEAR PHASE" : "MINIMUM PHASE", m, hp);
        CHECK_NEAR(m, 12.0, 0.3);
        CHECK_NEAR(hp, -24.0, 1.0);
        // impulse response: linear phase is symmetric around its latency, minimum phase peaks near the start
        ParamEqEngine e;
        rack::applyDefaults(info(), e);
        e.setParam(kMode, mode);
        e.setParam(bandFreq(2), 1000.0);
        e.setParam(bandGain(2), 12.0);
        e.prepare(48000.0, 256, 1);
        Buf imp = silence(0.5, 48000.0, 1);
        imp.ch[0][0] = 1.0f;
        const Buf out = run(info(), imp, {}, 256, &e);
        int peak = 0;
        for (int i = 0; i < out.frames(); ++i)
            if (std::fabs(out.ch[0][static_cast<std::size_t>(i)]) > std::fabs(out.ch[0][static_cast<std::size_t>(peak)])) peak = i;
        INFO("  latency %d samples, impulse peak at %d", e.latencySamples(), peak);
        if (mode == kLinearPhase) {
            CHECK(peak == e.latencySamples());
            double asym = 0;
            for (int k = 1; k < 1500; ++k)
                asym = std::max(asym, static_cast<double>(std::fabs(out.ch[0][static_cast<std::size_t>(peak + k)] - out.ch[0][static_cast<std::size_t>(peak - k)])));
            INFO("  symmetry error %.2e", asym);
            CHECK(asym < 1e-5);
        } else {
            CHECK(peak >= e.latencySamples() && peak < e.latencySamples() + 64);
        }
    }
}

TEST(peq_analog_mode_colours_digital_does_not) {
    const Buf in = sine(100.0, -1.0, 1.0, 48000.0);
    const Buf dig = run(info(), in, {});
    const Buf ana = run(info(), in, {{kMode, kAnalog}});
    const int from = 24000;
    const double h3d = toneDb(dig, 300.0, from) - toneDb(dig, 100.0, from);
    const double h3a = toneDb(ana, 300.0, from) - toneDb(ana, 100.0, from);
    INFO("3rd harmonic of a -1 dBFS 100 Hz sine: DIGITAL %.1f dB, ANALOG %.1f dB", h3d, h3a);
    CHECK(h3d < -120.0);
    CHECK(h3a > -50.0 && h3a < -20.0);
    // proportional Q: a small boost is broader than the same Q in DIGITAL
    const double dw = gainAt(2000.0, {{bandFreq(2), 1000.0}, {bandGain(2), 3.0}, {bandQ(2), 2.0}});
    const double aw = gainAt(2000.0, {{kMode, kAnalog}, {bandFreq(2), 1000.0}, {bandGain(2), 3.0}, {bandQ(2), 2.0}});
    INFO("+3 dB Q2 bell, one octave up: DIGITAL %+.2f dB, ANALOG %+.2f dB", dw, aw);
    CHECK(aw > dw + 0.2);
}

TEST(peq_analyzer_sees_the_signal) {
    ParamEqEngine e;
    rack::applyDefaults(info(), e);
    e.setParam(kAnalyzer, 2); // BOTH
    e.prepare(48000.0, 256, 2);
    const Buf in = sine(1000.0, -6.0, 2.0, 48000.0);
    run(info(), in, {{bandFreq(2), 1000.0}, {bandGain(2), -12.0}}, 256, &e);
    rack::Telemetry t;
    e.publish(t);
    int best = 0;
    for (int i = 0; i < dsp::Analyzer::kPoints; ++i)
        if (t.get(kTPre + i) > t.get(kTPre + best)) best = i;
    INFO("pre-EQ spectrum peak %.1f dBFS at %.0f Hz, post-EQ there %.1f dBFS; input meter %.1f dBFS", t.get(kTPre + best),
         dsp::Analyzer::freqOf(best), t.get(kTPost + best), t.get(kTInL));
    CHECK(std::fabs(dsp::Analyzer::freqOf(best) - 1000.0) < 60.0);
    CHECK_NEAR(t.get(kTPre + best), -6.0, 1.5);
    CHECK_NEAR(t.get(kTPost + best), -18.0, 1.5);
    CHECK_NEAR(t.get(kTInL), -6.0, 0.3);
    CHECK_NEAR(t.get(kTOutL), -18.0, 0.5);
    e.setParam(kAnalyzer, 3); // OFF
    run(info(), in, {}, 256, &e);
    e.publish(t);
    CHECK(t.get(kTPre + best) < -150.0 && t.get(kTPost + best) < -150.0);
}

TEST(peq_presets_on_real_song_clips_and_mode_switching) {
    const Buf drums = readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav"));
    const Buf roll = readWav(dataPath("real_suno/fyi_roll_clean_7.0-9.0s.wav"));
    CHECK(drums.frames() > 1000 && roll.frames() > 1000);
    for (const auto& pr : presets()) {
        for (const Buf* b : {&drums, &roll}) {
            const Buf out = run(info(), *b, pr.values);
            CHECK(allFinite(out));
            const double d = rmsDb(out) - rmsDb(*b);
            if (b == &roll) INFO("preset %-14s on the song clip: level change %+.2f dB, peak %.1f dBFS", pr.name.c_str(), d, peakDb(out));
            CHECK(std::fabs(d) < 6.0);
        }
    }
    // switch modes every 0.1 s on a real clip: no blow-ups
    ParamEqEngine e;
    rack::applyDefaults(info(), e);
    e.setParam(bandGain(2), 6.0);
    e.prepare(roll.fs, 512, 2);
    Buf out = roll;
    rack::Telemetry t;
    for (int s = 0, k = 0; s < roll.frames(); s += 512, ++k) {
        if (k % 9 == 0) e.setParam(kMode, k / 9 % 4);
        const int m = std::min(512, roll.frames() - s);
        const float* ip[2] = {roll.ch[0].data() + s, roll.ch[1].data() + s};
        float* op[2] = {out.ch[0].data() + s, out.ch[1].data() + s};
        e.process(ip, op, 2, m, nullptr, 0);
    }
    CHECK(allFinite(out));
    CHECK(peakDb(out) < peakDb(roll) + 9.0);
}
