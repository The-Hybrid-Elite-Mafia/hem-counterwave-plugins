// HEM Reverb - engine tests: defaults transparent, measured RT60 follows DECAY in every algorithm, PRE-DELAY, SIZE,
// DAMPING (highs die sooner), FREEZE holds, early reflections, SPRING disperses, LOW / HIGH CUT, WIDTH, MIX,
// OUTPUT, BYPASS, MODULATION, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ReverbEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::reverb;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ReverbEngine>(); };
        return p;
    }();
    return i;
}
Buf impulse(double seconds) {
    Buf b = silence(seconds);
    b.ch[0][4800] = b.ch[1][4800] = 0.5f;
    return b;
}
// RT60 from the Schroeder backward integral of channel 0 (fit between -5 and -25 dB), seconds
double rt60(const Buf& o, int from = 4800) {
    const auto& x = o.ch[0];
    std::vector<double> e(x.size() - static_cast<std::size_t>(from) + 1, 0.0);
    for (std::size_t i = x.size(); i-- > static_cast<std::size_t>(from);) e[i - static_cast<std::size_t>(from)] = e[i - static_cast<std::size_t>(from) + 1] + static_cast<double>(x[i]) * x[i];
    const double e0 = e[0];
    int i5 = -1, i25 = -1;
    for (std::size_t i = 0; i < e.size(); ++i) {
        const double db = 10.0 * std::log10(e[i] / e0 + 1e-30);
        if (i5 < 0 && db <= -5.0) i5 = static_cast<int>(i);
        if (i25 < 0 && db <= -25.0) { i25 = static_cast<int>(i); break; }
    }
    if (i5 < 0 || i25 < 0) return 1e9;
    return 3.0 * (i25 - i5) / 48000.0;
}
// first sample (s, after the impulse at 0.1 s) where channel 0 passes -60 dBFS
double onset(const Buf& o) {
    for (int i = 4801; i < o.frames(); ++i)
        if (std::fabs(o.ch[0][static_cast<std::size_t>(i)]) > 1e-3) return (i - 4800) / 48000.0;
    return 1e9;
}
std::vector<std::pair<int, double>> wet(std::vector<std::pair<int, double>> more) {
    std::vector<std::pair<int, double>> s = {{kMix, 100.0}};
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// a band of energy in a window: Goertzel sum of a few frequencies
double band(const Buf& o, double f, int from, int to) { return toneDb(o, f, from, to); }
} // namespace

TEST(reverb_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults (MIX 0) on a real drum clip: largest difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -200.0);
}

TEST(reverb_rt60_follows_decay_in_every_algorithm) {
    for (int a = 0; a < 5; ++a)
        for (double d : {0.6, 2.0, 5.0}) {
            const Buf o = run(info(), impulse(d * 1.6 + 1.0), wet({{kAlgorithm, a}, {kDecay, d}}));
            const double t = rt60(o);
            INFO("%-8s DECAY %.1f s: measured RT60 %.2f s", params()[kAlgorithm].format(a).c_str(), d, t);
            CHECK(t > d * 0.9 && t < d * 1.1);
        }
}

TEST(reverb_predelay_and_size) {
    for (double p : {0.0, 50.0, 150.0}) {
        const double t = onset(run(info(), impulse(1.0), wet({{kPreDelay, p}, {kDiffusion, 0.0}})));
        INFO("PRE-DELAY %.0f ms: first reverb sound after %.1f ms", p, t * 1000.0);
        CHECK(t * 1000.0 > p && t * 1000.0 < p + 60.0);
    }
    // SIZE stretches the space: the first early reflection lands later
    const double t1 = onset(run(info(), impulse(1.0), wet({{kEarly, 100.0}, {kSize, 1.0}}))), t8 = onset(run(info(), impulse(1.0), wet({{kEarly, 100.0}, {kSize, 8.0}})));
    INFO("first reflection: SIZE 1 after %.1f ms, SIZE 8 after %.1f ms", t1 * 1000.0, t8 * 1000.0);
    CHECK(t8 > 6.0 * t1);
}

TEST(reverb_damping_darkens_the_tail) {
    // white noise burst; compare 8 kHz vs 500 Hz in the late tail
    Buf in = noise(-12.0, 2.5);
    for (int c = 0; c < 2; ++c)
        for (int i = 9600; i < in.frames(); ++i) in.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = 0.0f;
    const auto tilt = [&](double damp) {
        const Buf o = run(info(), in, wet({{kDamping, damp}, {kDecay, 3.0}}));
        return band(o, 8000.0, 48000, 72000) - band(o, 500.0, 48000, 72000);
    };
    const double open = tilt(20000.0), dark = tilt(2000.0);
    INFO("late tail 8 kHz vs 500 Hz: DAMPING open %.1f dB, 2 kHz %.1f dB", open, dark);
    CHECK(dark < open - 15.0);
}

TEST(reverb_freeze_holds_the_tail) {
    ReverbEngine e;
    e.prepare(48000.0, 256, 2);
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, params()[static_cast<std::size_t>(i)].def);
    e.setParam(kMix, 100.0);
    e.setParam(kDecay, 1.0);
    const Buf in = noise(-12.0, 4.0);
    Buf o = silence(4.0);
    for (int s = 0; s + 256 <= in.frames(); s += 256) {
        if (s == 48000) e.setParam(kFreeze, 1.0);
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, nullptr, 0);
    }
    const double a = rmsDb(o, 60000, 72000), b = rmsDb(o, 170000, 190000);
    INFO("FREEZE after 1 s (DECAY 1 s, noise keeps playing): tail %.1f dB at 1.3 s, %.1f dB at 3.7 s", a, b);
    CHECK(std::fabs(a - b) < 1.5);
    CHECK(a > -40.0);
}

TEST(reverb_early_reflections_and_spring) {
    // EARLY 100 %: the first 8 ms after the hit (before the ROOM tank's first line returns) carry the reflections
    const Buf e0 = run(info(), impulse(0.6), wet({{kAlgorithm, kRoom}, {kDiffusion, 0.0}}));
    const Buf e1 = run(info(), impulse(0.6), wet({{kAlgorithm, kRoom}, {kDiffusion, 0.0}, {kEarly, 100.0}}));
    INFO("ROOM first 8 ms: EARLY 0 %.1f dB, EARLY 100 %.1f dB", rmsDb(e0, 4800, 5184), rmsDb(e1, 4800, 5184));
    CHECK(rmsDb(e1, 4800, 5184) > rmsDb(e0, 4800, 5184) + 20.0);
    // SPRING disperses: the first pass of a click arrives with the highs before the lows (a chirp)
    const Buf sp = run(info(), impulse(0.5), wet({{kAlgorithm, kSpring}, {kDiffusion, 0.0}, {kDecay, 0.3}}));
    const auto peakAt = [&](double f) {
        // envelope peak time of a narrow band (Goertzel on 2 ms windows) in the first 40 ms
        double best = -400, bt = 0;
        for (int i = 4800; i < 4800 + 1920; i += 48) {
            const double v = toneDb(sp, f, i, i + 192);
            if (v > best) { best = v; bt = (i - 4800) / 48.0; }
        }
        return bt;
    };
    const double tHi = peakAt(6000.0), tLo = peakAt(400.0);
    INFO("SPRING first pass: 6 kHz peaks at %.1f ms, 400 Hz at %.1f ms (dispersion)", tHi, tLo);
    CHECK(tLo > tHi + 0.5);
}

TEST(reverb_cuts_width_mix_output_bypass) {
    Buf in = noise(-12.0, 2.0);
    const double lo = band(run(info(), in, wet({{kLowCut, 600.0}})), 100.0, 24000, 96000) - band(run(info(), in, wet({})), 100.0, 24000, 96000);
    const double hi = band(run(info(), in, wet({{kHighCut, 4000.0}})), 15000.0, 24000, 96000) - band(run(info(), in, wet({})), 15000.0, 24000, 96000);
    INFO("LOW CUT 600 Hz at 100 Hz: %.1f dB, HIGH CUT 4 kHz at 15 kHz: %.1f dB", lo, hi);
    CHECK(lo < -20.0);
    CHECK(hi < -20.0);
    const Buf w0 = run(info(), impulse(1.0), wet({{kWidth, 0.0}}));
    INFO("WIDTH 0: L/R tail difference %.1f dB", diffDb(Buf{48000.0, {w0.ch[0]}}, Buf{48000.0, {w0.ch[1]}}));
    CHECK(diffDb(Buf{48000.0, {w0.ch[0]}}, Buf{48000.0, {w0.ch[1]}}) < -200.0);
    const Buf s = song();
    const Buf o6 = run(info(), s, {{kOutput, -6.0}});
    INFO("OUTPUT -6 dB (dry): %.2f dB change", rmsDb(o6) - rmsDb(s));
    CHECK(std::fabs(rmsDb(o6) - rmsDb(s) + 6.0) < 0.01);
    const Buf by = run(info(), s, {{kMix, 60.0}, {kBypass, 1.0}});
    INFO("BYPASS: largest difference from the input %.1f dB", diffDb(s, by));
    CHECK(diffDb(s, by) < -200.0);
}

TEST(reverb_modulation_moves_the_tail) {
    const Buf in = sine(1000.0, -12.0, 3.0);
    const Buf a = run(info(), in, wet({{kDecay, 4.0}}));
    const Buf b = run(info(), in, wet({{kDecay, 4.0}, {kModulation, 2.0}}));
    INFO("steady 1 kHz through the tail: largest difference with MODULATION 2 Hz %.1f dB", diffDb(a, b));
    CHECK(diffDb(a, b) > -30.0);
    CHECK(allFinite(b));
}

TEST(reverb_every_preset_is_safe) {
    const Buf s = song();
    for (const auto& pr : presets()) {
        const Buf o = run(info(), s, std::vector<std::pair<int, double>>(pr.values.begin(), pr.values.end()));
        INFO("preset %-22s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
