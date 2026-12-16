// HEM Tape Saturator - engine tests: hysteresis calibration and harmonics, bias, speed (head bump / gap loss), HF
// roll-off, formulas, wow & flutter, tape in/out, mix alignment, output, stability, meters.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "TapeEngine.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::tape;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<TapeEngine>(); };
        return p;
    }();
    return i;
}
using Settings = std::vector<std::pair<int, double>>;
constexpr int kLat = 32 + 96; // 2x oversampler + 2 ms tape path at 48 kHz
// level of the n-th harmonic of f relative to the fundamental, measured on the second half
double harm(const Buf& o, double f, int n) {
    const int a = o.frames() / 2, b = o.frames();
    return toneDb(o, f * n, a, b) - toneDb(o, f, a, b);
}
double gainAt(const Settings& s, double f, double dbfs = -30.0) {
    const Buf in = sine(f, dbfs, 1.0);
    const Buf o = run(info(), in, s);
    return toneDb(o, f, 24000, 48000) - toneDb(in, f, 24000, 48000);
}
} // namespace

TEST(tape_latency_reported) {
    TapeEngine e;
    rack::applyDefaults(info(), e);
    e.prepare(48000, 256, 2);
    CHECK(e.latencySamples() == kLat);
}

TEST(tape_hysteresis_calibrated_and_saturates) {
    // every stock at every DRIVE keeps a -18 dBFS 1 kHz tone at its level (CLEAN formula, flat roll-off, no bias)
    for (int t = 0; t < 3; ++t) {
        for (double drive : {0.0, 50.0, 100.0}) {
            const double g = gainAt({{kTapeType, t}, {kDrive, drive}, {kFormula, kClean}, {kHfRolloff, 20000.0}}, 1000.0, -18.0);
            INFO("stock %d drive %.0f: level change at -18 dBFS %+.2f dB", t, drive, g);
            CHECK(std::fabs(g) < 0.6);
        }
    }
    // harmonics grow with level and with DRIVE; tape is mostly odd-order (symmetric loop)
    double prev = -300.0;
    for (double drive : {0.0, 50.0, 100.0}) {
        const Buf o = run(info(), sine(100.0, -6.0, 1.0), {{kDrive, drive}, {kFormula, kClean}});
        const double h3 = harm(o, 100.0, 3), h2 = harm(o, 100.0, 2);
        INFO("100 Hz at -6 dBFS, drive %.0f: 3rd harmonic %.1f dB, 2nd %.1f dB", drive, h3, h2);
        CHECK(h3 > prev + 3.0);
        CHECK(h2 < h3 - 15.0);
        prev = h3;
    }
    const double quiet = harm(run(info(), sine(100.0, -30.0, 1.0), {{kFormula, kClean}}), 100.0, 3);
    INFO("3rd harmonic at -30 dBFS %.1f dB (vs %.1f at -6 with drive 100)", quiet, prev);
    CHECK(quiet < -45.0);
}

TEST(tape_stock_and_bias_change_the_sound) {
    double h3[3];
    for (int t = 0; t < 3; ++t) h3[t] = harm(run(info(), sine(100.0, -6.0, 1.0), {{kTapeType, t}, {kFormula, kClean}}), 100.0, 3);
    INFO("3rd harmonic at -6 dBFS: A 456 %.1f, GP9 %.1f, QTR %.1f dB", h3[0], h3[1], h3[2]);
    CHECK(h3[1] < h3[0] - 2.0); // GP9 has more headroom
    CHECK(h3[2] > h3[0] + 2.0); // QTR the least
    // BIAS: under-bias is grittier and brighter, over-bias cleaner and duller
    const double under = harm(run(info(), sine(100.0, -6.0, 1.0), {{kBias, -12.0}, {kFormula, kClean}}), 100.0, 3);
    const double over = harm(run(info(), sine(100.0, -6.0, 1.0), {{kBias, 12.0}, {kFormula, kClean}}), 100.0, 3);
    const double hfU = gainAt({{kBias, -12.0}, {kHfRolloff, 20000.0}}, 12000.0), hfO = gainAt({{kBias, 12.0}, {kHfRolloff, 20000.0}}, 12000.0);
    INFO("BIAS -12: 3rd %.1f dB, 12 kHz %+.1f dB;  BIAS +12: 3rd %.1f dB, 12 kHz %+.1f dB", under, hfU, over, hfO);
    CHECK(under > over + 3.0);
    CHECK(hfU > hfO + 4.0);
}

TEST(tape_speed_head_bump_and_gap_loss) {
    const Settings s15 = {{kSpeed, kIps15}, {kFormula, kClean}, {kHfRolloff, 20000.0}}, s75 = {{kSpeed, kIps75}, {kFormula, kClean}, {kHfRolloff, 20000.0}};
    const double b15 = gainAt(s15, 52.0), b75 = gainAt(s75, 32.0), d15 = gainAt(s15, 105.0), k15 = gainAt(s15, 1000.0);
    const double hf15 = gainAt(s15, 12000.0), hf75 = gainAt(s75, 12000.0);
    INFO("15 IPS: bump 52 Hz %+.1f dB, dip 105 Hz %+.1f dB, 1 kHz %+.1f, 12 kHz %+.1f | 7.5 IPS: bump 32 Hz %+.1f dB, 12 kHz %+.1f", b15, d15, k15, hf15, b75,
         hf75);
    CHECK(b15 > 1.2);
    CHECK(b75 > 1.5);
    CHECK(d15 < -0.3);
    CHECK(std::fabs(k15) < 0.5);
    CHECK(hf75 < hf15 - 2.0);
}

TEST(tape_hf_rolloff_and_formulas) {
    const double open = gainAt({{kHfRolloff, 20000.0}, {kFormula, kClean}}, 6000.0), shut = gainAt({{kHfRolloff, 3000.0}, {kFormula, kClean}}, 6000.0);
    INFO("6 kHz: HF ROLLOFF 20k %+.1f dB, 3k %+.1f dB", open, shut);
    CHECK(open - shut > 8.0);
    const double c120 = gainAt({{kFormula, kClean}}, 120.0), w120 = gainAt({{kFormula, kWarm}}, 120.0), t120 = gainAt({{kFormula, kThick}}, 120.0);
    INFO("120 Hz: CLEAN %+.1f, WARM %+.1f, THICK %+.1f dB", c120, w120, t120);
    CHECK(w120 > c120 + 0.5);
    CHECK(t120 > w120 + 0.5);
}

TEST(tape_wow_and_flutter) {
    // pitch of a 1 kHz tone, measured by zero crossings in 50 ms windows: steady with 0 %, wobbling with 100 %
    auto spread = [](const Buf& o) {
        double lo = 1e9, hi = 0;
        for (double t = 0.5; t < 3.9; t += 0.05) {
            const int a = static_cast<int>(t * 48000), b = static_cast<int>((t + 0.05) * 48000);
            int first = -1, last = -1, n = 0;
            for (int i = a + 1; i < b; ++i)
                if (o.ch[0][static_cast<std::size_t>(i - 1)] < 0.0f && o.ch[0][static_cast<std::size_t>(i)] >= 0.0f) {
                    const double fr = o.ch[0][static_cast<std::size_t>(i - 1)] / (o.ch[0][static_cast<std::size_t>(i - 1)] - o.ch[0][static_cast<std::size_t>(i)]);
                    const double x = i - 1 + fr;
                    if (first < 0) first = static_cast<int>(x * 1000);
                    last = static_cast<int>(x * 1000);
                    ++n;
                }
            const double f = (n - 1) / ((last - first) / 1000.0 / 48000.0);
            lo = std::min(lo, f);
            hi = std::max(hi, f);
        }
        return hi - lo;
    };
    const Buf in = sine(1000.0, -18.0, 4.0);
    const double s0 = spread(run(info(), in, {})), s100 = spread(run(info(), in, {{kWow, 100.0}})), s30 = spread(run(info(), in, {{kWow, 30.0}}));
    INFO("1 kHz pitch spread: wow 0 %% %.2f Hz, 30 %% %.2f Hz, 100 %% %.2f Hz", s0, s30, s100);
    CHECK(s0 < 0.2);
    CHECK(s30 > 0.5);
    CHECK(s100 > s30 * 2.0);
    CHECK(s100 < 12.0); // about 0.5 % peak to peak at most: tape, not a vibrato
}

TEST(tape_out_mix_output_alignment) {
    const Buf in = sine(997.0, -12.0, 1.0);
    // TAPE out = the input delayed by the reported latency, exactly
    CHECK(diffDb(in, run(info(), in, {{kTapeIn, 0.0}}), kLat) < -200.0);
    CHECK(diffDb(in, run(info(), in, {{kMix, 0.0}}), kLat) < -200.0);
    // OUTPUT
    const double o = toneDb(run(info(), in, {{kOutput, -6.0}, {kTapeIn, 0.0}}), 997.0, 24000, 48000) - toneDb(in, 997.0, 24000, 48000);
    INFO("OUTPUT -6: %+.2f dB", o);
    CHECK(std::fabs(o + 6.0) < 0.02);
    // dry and tape are time-aligned: MIX 50 % of a quiet 1 kHz tone loses nothing to comb filtering
    const Buf q = sine(997.0, -30.0, 1.0);
    const double m = toneDb(run(info(), q, {{kMix, 50.0}, {kFormula, kClean}, {kHfRolloff, 20000.0}}), 997.0, 24000, 48000) - toneDb(q, 997.0, 24000, 48000);
    INFO("MIX 50 %% at 1 kHz: %+.2f dB", m);
    CHECK(std::fabs(m) < 0.5);
}

TEST(tape_stable_on_hot_material_and_presets) {
    // +6 dBFS square-ish bursts and white noise, every preset: finite, bounded
    Buf hot = silence(2.0);
    uint32_t r = 12345;
    for (int i = 0; i < hot.frames(); ++i) {
        r = r * 1664525u + 1013904223u;
        const double n = (static_cast<double>(r >> 8) / 16777216.0) * 2.0 - 1.0;
        const double sq = (i / 240) % 2 ? 2.0 : -2.0;
        const float v = static_cast<float>(i < 48000 ? sq : n * 2.0);
        hot.ch[0][static_cast<std::size_t>(i)] = hot.ch[1][static_cast<std::size_t>(i)] = v;
    }
    for (const auto& p : info().presets) {
        Settings st(p.values.begin(), p.values.end());
        const Buf o = run(info(), hot, st);
        INFO("preset %s on +6 dBFS abuse: peak %.1f dBFS", p.name.c_str(), peakDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 18.0);
    }
    // default load on a real drum clip: no clipping
    const Buf s = loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0);
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: input peak %.1f dBFS, output peak %.1f dBFS", peakDb(s), peakDb(o));
    CHECK(peakDb(o) < 0.0);
    CHECK(allFinite(o));
}

TEST(tape_meters_and_reels) {
    TapeEngine e;
    rack::Telemetry t;
    rack::applyDefaults(info(), e);
    e.prepare(48000, 256, 2);
    run(info(), sine(1000.0, -6.0, 1.0), {{kDrive, 90.0}}, 256, &e);
    e.publish(t);
    INFO("meters: in %.1f, out %.1f dBFS, VU in %.1f, tape hit %.1f dB, reels running %.0f, reel angle %.0f", t.get(kTInL), t.get(kTOutL), t.get(kTInVu),
         t.get(kTSat), t.get(kTRunning), t.get(kTReel));
    CHECK(std::fabs(t.get(kTInL) + 6.0) < 0.5);
    CHECK(std::fabs(t.get(kTInVu) - 12.0) < 0.5);
    CHECK(t.get(kTSat) > 1.0);
    CHECK(t.get(kTRunning) > 0.5f);
    CHECK(t.get(kTReel) > 0.0f);
}
