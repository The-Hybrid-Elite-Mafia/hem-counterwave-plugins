// HEM Dynamic EQ 6-Band - engine tests: defaults transparent, the static curve (THRESHOLD / RATIO), UPWARD lifts,
// quiet and out-of-band signals untouched, ATTACK / RELEASE timing, SOLO listens to the band, EQ / DYN switches,
// SHELF and NOTCH shapes, INPUT / OUTPUT, BYPASS exact, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq6Engine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::dyneq6;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<DynEq6Engine>(); };
        return p;
    }();
    return i;
}
double gainAt(double f, double level, const std::vector<std::pair<int, double>>& s) {
    const Buf in = sine(f, level, 1.0);
    const Buf o = run(info(), in, s);
    return toneDb(o, f, 24000) - toneDb(in, f, 24000);
}
// band 3 parked on 1 kHz with the dynamics armed
std::vector<std::pair<int, double>> armed(std::vector<std::pair<int, double>> more) {
    // only band 3 on: the others would catch the tone's skirts too
    std::vector<std::pair<int, double>> s = {{bandFreq(2), 1000.0}, {bandQ(2), 1.0}, {kThreshold, -30.0}, {kRatio, 4.0},
                                             {bandOn(0), 0}, {bandOn(1), 0}, {bandOn(3), 0}, {bandOn(4), 0}, {bandOn(5), 0}};
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(dyneq6_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB, peak %.2f dBFS", diffDb(s, o), peakDb(o));
    CHECK(diffDb(s, o) < -120.0);
}

TEST(dyneq6_static_curve_follows_threshold_and_ratio) {
    for (double lvl : {-40.0, -20.0, -10.0})
        for (double ratio : {2.0, 4.0, 8.0}) {
            const double want = -std::max(0.0, lvl + 30.0) * (1.0 - 1.0 / ratio);
            const double m = gainAt(1000.0, lvl, armed({{kRatio, ratio}}));
            INFO("1 kHz tone at %.0f dBFS, THRESHOLD -30, RATIO %.0f:1: %+.2f dB (curve %+.2f)", lvl, ratio, m, want);
            CHECK(std::fabs(m - want) < 1.0);
        }
}

TEST(dyneq6_upward_lifts_instead) {
    const double m = gainAt(1000.0, -20.0, armed({{bandUp(2), 1.0}, {kRatio, 2.0}}));
    INFO("UPWARD, tone 10 dB over at 2:1: %+.2f dB (want +5)", m);
    CHECK(std::fabs(m - 5.0) < 1.0);
}

TEST(dyneq6_out_of_band_and_quiet_signals_untouched) {
    const double off = gainAt(100.0, -10.0, armed({{bandFreq(2), 4000.0}}));
    const double quiet = gainAt(1000.0, -45.0, armed({}));
    INFO("100 Hz tone with the band at 4 kHz: %+.2f dB; 1 kHz tone 15 dB under the threshold: %+.2f dB", off, quiet);
    CHECK(std::fabs(off) < 0.3);
    CHECK(std::fabs(quiet) < 0.1);
}

TEST(dyneq6_attack_and_release_timing) {
    // a 1 kHz tone jumps from -50 to -10 dBFS at 0.5 s and back at 1.5 s; the reduction settles at -15 dB
    const auto measure = [](double att, double rel, double& tA, double& tR) {
        Buf in = sine(1000.0, -10.0, 2.5);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < in.frames(); ++i)
                if (i < 24000 || i >= 72000) in.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] *= 0.01f;
        rack::PluginInfo inf = info();
        DynEq6Engine e;
        e.prepare(48000.0, 256, 2);
        rack::applyDefaults(inf, e);
        for (auto [k, v] : armed({{kAttack, att}, {kRelease, rel}})) e.setParam(k, v);
        tA = tR = -1;
        Buf o = in;
        for (int i = 0; i < in.frames(); i += 64) {
            const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(i)], &in.ch[1][static_cast<std::size_t>(i)]};
            float* op[2] = {&o.ch[0][static_cast<std::size_t>(i)], &o.ch[1][static_cast<std::size_t>(i)]};
            e.process(ip, op, 2, 64, nullptr, 0);
            const double d = e.core().dynDb(2);
            if (i >= 24000 && tA < 0 && d < -15.0 * 0.632) tA = (i - 24000) / 48.0;
            if (i >= 72000 && tR < 0 && d > -15.0 * 0.368) tR = (i - 72000) / 48.0;
        }
    };
    double a1, r1, a2, r2;
    measure(1.0, 50.0, a1, r1);
    measure(20.0, 400.0, a2, r2);
    INFO("ATTACK 1 / RELEASE 50 ms: 63 %% in %.1f ms, back in %.1f ms;  ATTACK 20 / RELEASE 400 ms: %.1f ms, %.1f ms", a1, r1, a2, r2);
    CHECK(a1 >= 0 && a1 < 5.0);
    CHECK(a2 > 12.0 && a2 < 40.0);
    CHECK(r1 > 20.0 && r1 < 120.0);
    CHECK(r2 > 250.0 && r2 < 700.0);
}

TEST(dyneq6_solo_hears_only_the_band) {
    const Buf a = sine(100.0, -20.0, 1.0), b = sine(3000.0, -20.0, 1.0);
    Buf mix = a;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < mix.ch[0].size(); ++i) mix.ch[static_cast<std::size_t>(c)][i] += b.ch[static_cast<std::size_t>(c)][i];
    const Buf o = run(info(), mix, {{bandFreq(3), 3000.0}, {bandQ(3), 2.0}, {bandSolo(3), 1.0}});
    const double lo = toneDb(o, 100.0, 24000) - toneDb(mix, 100.0, 24000), hi = toneDb(o, 3000.0, 24000) - toneDb(mix, 3000.0, 24000);
    INFO("SOLO band 4 at 3 kHz: the 3 kHz tone %+.2f dB, the 100 Hz tone %+.1f dB", hi, lo);
    CHECK(std::fabs(hi) < 0.5);
    CHECK(lo < -30.0); // a 2nd-order band-pass at Q 2 is 35 dB down five octaves away
}

TEST(dyneq6_eq_and_dyn_switches) {
    const auto s = armed({{bandGain(2), 6.0}});
    const double both = gainAt(1000.0, -10.0, s);
    auto noEq = s;
    noEq.push_back({kEq, 0});
    auto noDyn = s;
    noDyn.push_back({kDyn, 0});
    const double dynOnly = gainAt(1000.0, -10.0, noEq), eqOnly = gainAt(1000.0, -10.0, noDyn);
    INFO("GAIN +6 with 15 dB of dynamic cut: both %+.2f, EQ off %+.2f, DYN off %+.2f", both, dynOnly, eqOnly);
    CHECK(std::fabs(both - (6.0 - 15.0)) < 1.0);
    CHECK(std::fabs(dynOnly + 15.0) < 1.0);
    CHECK(std::fabs(eqOnly - 6.0) < 0.3);
}

TEST(dyneq6_shelf_and_notch_shapes) {
    const std::vector<std::pair<int, double>> bell = {{bandFreq(0), 200.0}, {bandGain(0), 9.0}, {bandQ(0), 0.7}};
    auto shelf = bell;
    shelf.push_back({kMode, kShelf});
    const double b40 = gainAt(40.0, -20.0, bell), s40 = gainAt(40.0, -20.0, shelf);
    const std::vector<std::pair<int, double>> n = {{bandFreq(2), 1000.0}, {bandGain(2), -12.0}, {bandQ(2), 1.0}};
    auto notch = n;
    notch.push_back({kMode, kNotch});
    const double nb = gainAt(1400.0, -20.0, n), nn = gainAt(1400.0, -20.0, notch);
    INFO("band 1 +9 dB at 200 Hz, measured at 40 Hz: BELL %+.2f, SHELF %+.2f;  -12 dB at 1 kHz seen at 1.4 kHz: BELL %+.2f, NOTCH %+.2f", b40, s40, nb, nn);
    CHECK(s40 > 8.0 && b40 < 3.0);
    CHECK(nn > nb + 4.0);
}

TEST(dyneq6_input_output_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {{kInput, 6.0}, {kOutput, -6.0}});
    const Buf by = run(info(), s, {{kInput, 9.0}, {bandGain(1), 9.0}, {kThreshold, -40.0}, {kBypass, 1.0}});
    INFO("INPUT +6 / OUTPUT -6: largest difference %.1f dB; BYPASS with everything set: %.1f dB", diffDb(s, o), diffDb(s, by));
    CHECK(diffDb(s, o) < -100.0);
    CHECK(diffDb(s, by) < -200.0);
}

TEST(dyneq6_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-22s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
