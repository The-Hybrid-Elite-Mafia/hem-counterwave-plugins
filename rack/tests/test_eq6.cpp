// HEM EQ 6-Band - engine tests: defaults transparent, every band's GAIN lands at its FREQ, NOTCH, shelf SLOPE orders,
// HPF / LPF Butterworth slopes, GRAPHIC widens small moves, DYNAMIC follows the band's level, LINEAR matches the IIR
// magnitude with a symmetric impulse, EQ power off, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Eq6BandEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::eq6;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<Eq6BandEngine>(); };
        return p;
    }();
    return i;
}
// gain (dB) of a -20 dBFS tone at f through the EQ, measured after it settles
double gainAt(double f, const std::vector<std::pair<int, double>>& s, double level = -20.0) {
    const Buf in = sine(f, level, 1.0);
    const Buf o = run(info(), in, s);
    return toneDb(o, f, 24000) - toneDb(in, f, 24000);
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(eq6_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -200.0);
}

TEST(eq6_every_band_gain_lands_at_its_freq) {
    for (int b = 0; b < 6; ++b) {
        const double f = kBands[static_cast<std::size_t>(b)].fDef;
        for (double g : {12.0, -12.0}) {
            // shelves: measure deep inside the shelf (a quarter / four times the corner)
            const int type = kBands[static_cast<std::size_t>(b)].type;
            const double at = type == kTLowShelf ? f / 4 : (type == kTHighShelf ? std::min(f * 2.0, 20000.0) : f);
            const double m = gainAt(at, {{bandGain(b), g}});
            INFO("band %d GAIN %+.0f dB at %.0f Hz: measured %+.2f dB", b + 1, g, at, m);
            CHECK(std::fabs(m - g) < (type == kTBell ? 0.3 : 1.2));
        }
    }
}

TEST(eq6_notch_digs_a_hole) {
    const double m = gainAt(1000.0, {{bandType(2), kTNotch}, {bandFreq(2), 1000.0}, {bandQ(2), 4.0}});
    const double side = gainAt(2000.0, {{bandType(2), kTNotch}, {bandFreq(2), 1000.0}, {bandQ(2), 4.0}});
    INFO("NOTCH at 1 kHz Q 4: %.1f dB at 1 kHz, %.2f dB an octave up", m, side);
    CHECK(m < -30.0);
    CHECK(side > -1.0);
}

TEST(eq6_shelf_slope_sets_the_steepness) {
    // low shelf +12 dB at 100 Hz: deep inside it reaches +12 at every order; an octave above the corner the steeper
    // orders have let go further
    double prev = 1e9;
    for (int o = 0; o < 4; ++o) {
        const std::vector<std::pair<int, double>> s = {{bandFreq(0), 100.0}, {bandGain(0), 12.0}, {kShelfSlope, o}, {bandQ(0), 0.71}};
        const double deep = gainAt(20.0, s), above = gainAt(400.0, s);
        INFO("SLOPE %d dB: +%.2f dB at 20 Hz, +%.2f dB at 400 Hz", 6 * (o + 1), deep, above);
        CHECK(deep > (o == 0 ? 9.0 : 11.0));
        CHECK(above < prev);
        prev = above;
    }
}

TEST(eq6_filters_have_butterworth_slopes) {
    for (int o = 0; o < 4; ++o) {
        const int N = o + 1;
        const double want = -10.0 * std::log10(1.0 + std::pow(2.0, 2.0 * N)); // one octave past the corner
        const double hp = gainAt(100.0, {{kHpOn, 1}, {kHpFreq, 200.0}, {kHpSlope, o}});
        const double lp = gainAt(8000.0, {{kLpOn, 1}, {kLpFreq, 4000.0}, {kLpSlope, o}});
        const double hpPass = gainAt(2000.0, {{kHpOn, 1}, {kHpFreq, 200.0}, {kHpSlope, o}});
        INFO("%d dB/Oct: HPF 200 Hz at 100 Hz %.2f dB, LPF 4 kHz at 8 kHz %.2f dB (Butterworth %.2f), HPF passband %.2f", 6 * N, hp, lp, want, hpPass);
        CHECK(std::fabs(hp - want) < 1.0);
        CHECK(std::fabs(lp - want) < 1.5);
        CHECK(std::fabs(hpPass) < 0.2);
    }
    // OFF = no filter even with FREQ moved
    CHECK(std::fabs(gainAt(100.0, {{kHpFreq, 500.0}})) < 0.01);
}

TEST(eq6_graphic_mode_widens_small_moves) {
    const std::vector<std::pair<int, double>> base = {{bandFreq(2), 1000.0}, {bandGain(2), 3.0}, {bandQ(2), 1.0}};
    auto gr = base;
    gr.push_back({kMode, kGraphic});
    const double p = gainAt(2000.0, base), g = gainAt(2000.0, gr);
    const double pc = gainAt(1000.0, base), gc = gainAt(1000.0, gr);
    INFO("+3 dB bell at 1 kHz: an octave up PARAMETRIC +%.2f dB, GRAPHIC +%.2f dB; centre %.2f / %.2f", p, g, pc, gc);
    CHECK(g > p + 0.3);
    CHECK(std::fabs(gc - 3.0) < 0.3);
}

TEST(eq6_dynamic_mode_follows_the_band_level) {
    const std::vector<std::pair<int, double>> s = {{kMode, kDynamic}, {bandFreq(2), 1000.0}, {bandGain(2), -12.0}, {bandQ(2), 1.0}};
    const double loud = gainAt(1000.0, s, -6.0), quiet = gainAt(1000.0, s, -60.0), mid = gainAt(1000.0, s, -35.0);
    INFO("DYNAMIC -12 dB band: loud tone %.2f dB, -35 dBFS tone %.2f dB, quiet tone %.2f dB", loud, mid, quiet);
    CHECK(loud < -11.0);
    CHECK(quiet > -0.5);
    CHECK(mid < -3.0 && mid > -9.0);
}

TEST(eq6_linear_mode_matches_and_is_symmetric) {
    std::vector<std::pair<int, double>> s = {{bandFreq(1), 200.0}, {bandGain(1), 6.0}, {bandFreq(4), 5000.0}, {bandGain(4), -8.0}, {bandQ(4), 2.0}};
    auto l = s;
    l.push_back({kMode, kLinear});
    for (double f : {200.0, 1000.0, 5000.0}) {
        const double a = gainAt(f, s), b = gainAt(f, l);
        INFO("%.0f Hz: PARAMETRIC %+.2f dB, LINEAR %+.2f dB", f, a, b);
        CHECK(std::fabs(a - b) < 0.3);
    }
    Eq6BandEngine e;
    e.prepare(48000.0, 256, 2);
    rack::applyDefaults(info(), e);
    for (auto [k, v] : l) e.setParam(k, v);
    Buf imp = silence(1.0);
    imp.ch[0][1000] = imp.ch[1][1000] = 1.0f;
    const Buf o = run(info(), imp, l, 256, &e);
    const int L = e.latencySamples();
    double asym = 0.0, peak = 0.0;
    for (int k = 1; k < 1500; ++k) {
        asym = std::max(asym, static_cast<double>(std::fabs(o.ch[0][static_cast<std::size_t>(1000 + L + k)] - o.ch[0][static_cast<std::size_t>(1000 + L - k)])));
        peak = std::max(peak, static_cast<double>(std::fabs(o.ch[0][static_cast<std::size_t>(1000 + L + k)])));
    }
    INFO("LINEAR: latency %d samples, impulse asymmetry %.2e (largest tail sample %.3f)", L, asym, peak);
    CHECK(L == 2304);
    CHECK(asym < 1e-5);
}

TEST(eq6_power_off_passes_the_input) {
    const Buf s = song();
    const Buf o = run(info(), s, {{bandGain(0), 9.0}, {bandGain(3), -9.0}, {kHpOn, 1}, {kPower, 0}});
    INFO("EQ off with bands set: largest difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -200.0);
}

TEST(eq6_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-18s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(diffDb(s, o) > -60.0);
    }
}
