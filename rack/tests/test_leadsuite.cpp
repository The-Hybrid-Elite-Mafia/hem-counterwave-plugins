// HEM LeadSuite - engine tests: defaults and BYPASS = the dry vocal, INPUT / OUTPUT gain, GATE closing / HOLD,
// COMPRESSOR static curve and KNEE, each EQ band and its ON switch, DE-ESSER cutting only the top, SATURATION modes
// (harmonics, small-signal level, anti-aliasing), presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LeadSuiteEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::lead;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<LeadSuiteEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(leadsuite_defaults_and_bypass_are_the_dry_vocal) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf b = run(info(), s, {{kCompThr, -30.0}, {kSatDrive, 80.0}, {bandGain(2), 9.0}, {kBypass, 1.0}});
    constexpr int L = LeadSuiteEngine::kLatency;
    INFO("defaults on a real clip: largest difference %.1f dB; BYPASS with everything turned up: %.1f dB (after %d samples)", diffDb(s, o, L),
         diffDb(s, b, L), L);
    CHECK(diffDb(s, o, L) < -200.0);
    CHECK(diffDb(s, b, L) < -200.0);
}

TEST(leadsuite_input_and_output_gain) {
    const Buf in = sine(1000.0, -20.0, 0.5);
    const Buf i6 = run(info(), in, {{kInput, 6.0}}), o6 = run(info(), in, {{kOutput, -6.0}});
    INFO("INPUT +6: %.2f dB, OUTPUT -6: %.2f dB (from -20)", toneDb(i6, 1000.0, 12000), toneDb(o6, 1000.0, 12000));
    CHECK(std::fabs(toneDb(i6, 1000.0, 12000) + 14.0) < 0.05);
    CHECK(std::fabs(toneDb(o6, 1000.0, 12000) + 26.0) < 0.05);
}

TEST(leadsuite_gate_closes_holds_and_opens) {
    // 0.3 s of a loud tone, then quiet noise
    Buf in = sine(300.0, -12.0, 1.0);
    const Buf nz = noise(-60.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 14400; i < in.frames(); ++i) in.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = nz.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
    const Buf off = run(info(), in, {});
    const Buf on = run(info(), in, {{kGateThr, -40.0}, {kGateHold, 0.0}, {kGateRelease, 20.0}});
    const Buf hold = run(info(), in, {{kGateThr, -40.0}, {kGateHold, 200.0}, {kGateRelease, 20.0}});
    const double tone = rmsDb(on, 4800, 14000) - rmsDb(off, 4800, 14000);
    const double tail = rmsDb(on, 33600, 48000) - rmsDb(off, 33600, 48000);
    const double held = rmsDb(hold, 17300, 22000) - rmsDb(off, 17300, 22000), shut = rmsDb(on, 17300, 22000) - rmsDb(off, 17300, 22000);
    INFO("gate -40: tone %.2f dB, noise after 0.4 s %.1f dB; 60-160 ms after the tone: HOLD 200 ms %.1f dB, HOLD 0 %.1f dB", tone, tail, held, shut);
    CHECK(std::fabs(tone) < 0.1);
    CHECK(tail < -60.0);
    CHECK(held > -1.0);
    CHECK(shut < -20.0);
    // ATTACK: quiet noise, then a tone; the first 5 ms of the tone come through at once with ATTACK 0.1 ms and are held
    // back with ATTACK 50 ms. A gate THRESHOLD above the tone keeps it shut
    Buf rise = noise(-70.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 24000; i < rise.frames(); ++i)
            rise.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = static_cast<float>(0.25 * std::sin(2.0 * 3.14159265358979 * 300.0 * i / 48000.0));
    const Buf fast = run(info(), rise, {{kGateThr, -40.0}, {kGateAttack, 0.1}});
    const Buf slow = run(info(), rise, {{kGateThr, -40.0}, {kGateAttack, 50.0}});
    const Buf high = run(info(), rise, {{kGateThr, -6.0}});
    const double f5 = rmsDb(fast, 24032, 24272), s5 = rmsDb(slow, 24032, 24272);
    INFO("tone onset, first 5 ms: ATTACK 0.1 ms %.1f dBFS, ATTACK 50 ms %.1f dBFS; THRESHOLD -6 (above the -12 dBFS tone): %.1f dBFS", f5, s5,
         rmsDb(high, 30000, 48000));
    CHECK(f5 > s5 + 6.0);
    CHECK(rmsDb(high, 30000, 48000) < -80.0);
}

TEST(leadsuite_compressor_curve_and_knee) {
    const Buf in = sine(1000.0, -10.0, 1.0);
    const Buf hard = run(info(), in, {{kCompThr, -30.0}, {kCompRatio, 4.0}, {kCompKnee, kHard}});
    // a tone right at the threshold: HARD = untouched, SOFT = already a little reduction
    const Buf at = sine(1000.0, -20.0, 1.0);
    const Buf atHard = run(info(), at, {{kCompThr, -20.0}, {kCompRatio, 4.0}, {kCompKnee, kHard}});
    const Buf atSoft = run(info(), at, {{kCompThr, -20.0}, {kCompRatio, 4.0}, {kCompKnee, kSoft}});
    INFO("-10 dBFS, THR -30, 4:1 HARD: %.2f dB (want -25); at the threshold: HARD %.2f, SOFT %.2f dB", toneDb(hard, 1000.0, 24000),
         toneDb(atHard, 1000.0, 24000), toneDb(atSoft, 1000.0, 24000));
    CHECK(std::fabs(toneDb(hard, 1000.0, 24000) + 25.0) < 0.3);
    CHECK(std::fabs(toneDb(atHard, 1000.0, 24000) + 20.0) < 0.1);
    CHECK(toneDb(atSoft, 1000.0, 24000) < -20.4);
}

TEST(leadsuite_each_eq_band_and_its_switch) {
    const double f[kBands] = {60.0, 300.0, 1000.0, 3000.0, 14000.0};
    for (int b = 0; b < kBands; ++b) {
        const Buf in = sine(f[b], -20.0, 0.5);
        std::vector<std::pair<int, double>> s = {{bandGain(b), 6.0}};
        if (b == 0) s.push_back({bandFreq(b), 200.0});
        if (b == kBands - 1) s.push_back({bandFreq(b), 5000.0});
        if (b > 0 && b < kBands - 1) s.push_back({bandFreq(b), f[b]});
        const Buf o = run(info(), in, s);
        s.push_back({bandOn(b), 0.0});
        const Buf x = run(info(), in, s);
        INFO("band %d at %.0f Hz: +6 dB -> %.2f dB change; switched off %.2f dB", b + 1, f[b], toneDb(o, f[b], 12000) + 20.0, toneDb(x, f[b], 12000) + 20.0);
        CHECK(std::fabs(toneDb(o, f[b], 12000) + 14.0) < 0.5);
        CHECK(std::fabs(toneDb(x, f[b], 12000) + 20.0) < 0.01);
    }
}

TEST(leadsuite_deesser_cuts_only_the_top) {
    const Buf ess = sine(8500.0, -10.0, 1.0), voice = sine(800.0, -10.0, 1.0);
    const Buf e = run(info(), ess, {{kDsAmount, 80.0}}), v = run(info(), voice, {{kDsAmount, 80.0}});
    const Buf light = run(info(), ess, {{kDsAmount, 30.0}});
    INFO("AMOUNT 80: 8.5 kHz 's' %.1f dB, 800 Hz voice %.2f dB; AMOUNT 30 on the 's': %.1f dB", toneDb(e, 8500.0, 24000) + 10.0,
         toneDb(v, 800.0, 24000) + 10.0, toneDb(light, 8500.0, 24000) + 10.0);
    CHECK(toneDb(e, 8500.0, 24000) < -20.0);
    CHECK(std::fabs(toneDb(v, 800.0, 24000) + 10.0) < 0.3);
    CHECK(toneDb(light, 8500.0, 24000) > toneDb(e, 8500.0, 24000) + 3.0);
}

TEST(leadsuite_saturation_modes) {
    const Buf in = sine(200.0, -10.0, 1.0), nominal = sine(200.0, -12.0, 1.0); // -12 dBFS peak
    const char* names[4] = {"TAPE", "TUBE", "ANALOG", "SOLID"};
    double h2[4], h3[4];
    for (int m = 0; m < 4; ++m) {
        const Buf o = run(info(), in, {{kSatDrive, 70.0}, {kSatMode, static_cast<double>(m)}});
        const Buf q = run(info(), nominal, {{kSatDrive, 70.0}, {kSatMode, static_cast<double>(m)}});
        h2[m] = toneDb(o, 400.0, 24000) - toneDb(o, 200.0, 24000);
        h3[m] = toneDb(o, 600.0, 24000) - toneDb(o, 200.0, 24000);
        INFO("%-6s DRIVE 70: 2nd harmonic %.1f dB, 3rd %.1f dB under the tone; -12 dBFS peak tone keeps its level (%+.2f dB), "
             "-10 dBFS sine peaks at %.2f dBFS", names[m], h2[m], h3[m], toneDb(q, 200.0, 24000) + 12.0, peakDb(o));
        CHECK(std::fabs(toneDb(q, 200.0, 24000) + 12.0) < 0.6);
        CHECK(peakDb(o) < 0.0);
        CHECK(std::max(h2[m], h3[m]) > -40.0);
    }
    CHECK(h2[kTube] > h2[kTape] + 10.0);
    CHECK(h3[kSolid] > -30.0);
    // aliasing: a 7 kHz tone driven hard, nothing far from its harmonics at 48 kHz (first fold-back lands at 13 kHz)
    const Buf hi = sine(7000.0, -6.0, 1.0);
    const Buf so = run(info(), hi, {{kSatDrive, 100.0}, {kSatMode, kSolid}});
    INFO("SOLID DRIVE 100 on 7 kHz: fold-back at 13 kHz %.1f dB under the tone (3rd harmonic 21 kHz %.1f)", toneDb(so, 13000.0, 24000) - toneDb(so, 7000.0, 24000),
         toneDb(so, 21000.0, 24000) - toneDb(so, 7000.0, 24000));
    CHECK(toneDb(so, 13000.0, 24000) - toneDb(so, 7000.0, 24000) < -30.0);
}

TEST(leadsuite_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-22s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
