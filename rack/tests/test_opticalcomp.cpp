// HEM Optical Compressor - engine tests: defaults transparent, the feedback cell settles on every ratio, knee steps,
// program-dependent attack, two-stage (memory) release, SMOOTH, HPF / EXT side-chain, lamp telemetry, presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "CompTestUtil.h"
#include "OpticalCompressorEngine.h"
#include "tests/TestHarness.h"

using namespace hem;
using namespace hem::opticalcomp;
using namespace hem::rtest;
using namespace hem::ctest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<OpticalCompressorEngine>(); };
        return p;
    }();
    return i;
}
// ms after sample i0 until the reduction falls under `below` dB
double recoverMs(const std::vector<double>& g, int i0, double below) {
    for (std::size_t i = static_cast<std::size_t>(i0); i < g.size(); ++i)
        if (g[i] < below) return (static_cast<double>(i) - i0) / 48.0;
    return 1e9;
}
} // namespace

TEST(opto_defaults_are_transparent_and_never_clip) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB, output peak %.2f dBFS", diffDb(s, o), peakDb(o));
    CHECK(diffDb(s, o) < -120.0);
    CHECK(peakDb(o) <= 0.0);
}

TEST(opto_cell_settles_on_every_ratio) {
    // the cell sees the output (feedback) yet settles on the same static curve: -10 dBFS, thr -30 -> -30 + 20/ratio
    const Buf in = sine(1000.0, -10.0, 4.0);
    for (int r = 0; r < 5; ++r) {
        const Buf o = run(info(), in, {{kThreshold, -30.0}, {kRatio, r}, {kAttack, 5.0}, {kRelease, 100.0}});
        const double want = -30.0 + 20.0 / kRatios[r];
        INFO("RATIO %s: out %.2f dBFS, expected %.2f", params()[kRatio].format(r).c_str(), settled(o), want);
        CHECK(std::fabs(settled(o) - want) < 0.6);
    }
}

TEST(opto_knee_steps) {
    // a tone exactly at the threshold: HARD 0 dB, MED 6/8 x (1 - 1/4) = 0.56 dB, SOFT 12/8 x 0.75 = 1.125 dB
    const Buf in = sine(1000.0, -20.0, 4.0);
    const double want[3] = {1.125, 0.5625, 0.0};
    for (int k = 0; k < 3; ++k) {
        const Buf o = run(info(), in, {{kThreshold, -20.0}, {kKnee, k}, {kAttack, 5.0}});
        INFO("KNEE %s: %.2f dB of reduction at the threshold (expected %.2f)", params()[kKnee].format(k).c_str(), -20.0 - settled(o), want[k]);
        CHECK(std::fabs(-20.0 - settled(o) - want[k]) < 0.3);
    }
}

TEST(opto_attack_is_program_dependent) {
    // the lamp needs light first: a small push (2 dB of reduction) is grabbed slower than a big one (15 dB)
    const auto t63 = [](double hi, double want) {
        const Buf in = step(-40.0, hi, 0.5, 1.5, 2.0);
        const auto g = grTrace<OpticalCompressorEngine>(info(), in, {{kThreshold, -30.0}, {kRatio, 2}, {kAttack, 10.0}, {kRelease, 300.0}});
        return settleMs(g, 24000, 0.0, want, 1.0 - std::exp(-1.0));
    };
    const double small = t63(-27.333, 2.0), big = t63(-10.0, 15.0);
    INFO("ATTACK 10 ms: 63%% of a 2 dB reduction after %.1f ms, of a 15 dB reduction after %.1f ms", small, big);
    CHECK(small > 1.6 * big);
    CHECK(big < 20.0);
}

TEST(opto_memory_release_after_long_compression) {
    // same 15 dB of reduction, held 0.1 s or 3 s: after the long one the photo resistor stays dim and lets go slower
    const auto rec = [](double hold) {
        const Buf in = step(-40.0, -10.0, 0.5, 0.5 + hold, 0.5 + hold + 4.0);
        const auto g = grTrace<OpticalCompressorEngine>(info(), in, {{kThreshold, -30.0}, {kRatio, 2}, {kAttack, 5.0}, {kRelease, 300.0}});
        return recoverMs(g, static_cast<int>((0.5 + hold) * 48000), 3.0);
    };
    const double shortRel = rec(0.1), longRel = rec(3.0);
    INFO("RELEASE 300 ms, time to get back under 3 dB: after 0.1 s of compression %.0f ms, after 3 s %.0f ms", shortRel, longRel);
    CHECK(longRel > 2.0 * shortRel);
}

TEST(opto_smooth_lets_go_slower) {
    const Buf in = step(-40.0, -10.0, 0.5, 0.8, 3.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -30.0}, {kRatio, 2}, {kAttack, 5.0}, {kRelease, 200.0}};
    auto ss = set;
    ss.push_back({kMode, kSmooth});
    const double c = recoverMs(grTrace<OpticalCompressorEngine>(info(), in, set), 38400, 3.0);
    const double s = recoverMs(grTrace<OpticalCompressorEngine>(info(), in, ss), 38400, 3.0);
    INFO("back under 3 dB: CLEAN %.0f ms, SMOOTH %.0f ms", c, s);
    CHECK(s > 1.3 * c);
}

TEST(opto_sidechain_hpf_and_ext) {
    const Buf sub = sine(45.0, -6.0, 3.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -24.0}, {kRatio, 2}, {kAttack, 5.0}, {kRelease, 300.0}};
    auto hs = set;
    hs.push_back({kSidechain, kScHpf});
    const double a = settled(run(info(), sub, set), 45.0) + 6.0, b = settled(run(info(), sub, hs), 45.0) + 6.0;
    INFO("45 Hz sub: INT %.1f dB, HPF %.1f dB", a, b);
    CHECK(a < -8.0);
    CHECK(b > a + 5.0);
    const Buf tone = sine(1000.0, -12.0, 2.0);
    const Buf o = runKeyed<OpticalCompressorEngine>(info(), tone, keyBurst(2.0, 1.0, 1.5),
                                                    {{kThreshold, -30.0}, {kRatio, 3}, {kAttack, 2.0}, {kRelease, 80.0}, {kSidechain, kScExt}});
    const double before = toneDb(o, 1000.0, 24000, 46000), during = toneDb(o, 1000.0, 62000, 71000);
    INFO("EXT: tone before the key %.1f dB, while it plays %.1f dB", before, during);
    CHECK(std::fabs(before + 12.0) < 0.3);
    CHECK(during < before - 12.0);
}

TEST(opto_lamps_follow_the_cell) {
    OpticalCompressorEngine e;
    setUp(e, info(), {{kThreshold, -30.0}, {kRatio, 2}}, 256);
    const Buf in = sine(1000.0, -10.0, 3.0);
    Buf o = silence(3.0);
    for (int s = 0; s + 256 <= in.frames(); s += 256) {
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, nullptr, 0);
    }
    rack::Telemetry t;
    e.publish(t);
    INFO("15 dB of reduction for 3 s: lamp %.2f, photo resistor memory %.2f, GR %.1f dB", static_cast<double>(t.get(rackcomp::kTCell)),
         static_cast<double>(t.get(rackcomp::kTMemory)), static_cast<double>(t.get(rackcomp::kTGr)));
    CHECK(t.get(rackcomp::kTCell) > 0.99f);
    CHECK(t.get(rackcomp::kTMemory) > 0.9f);
}

TEST(opto_every_preset_is_safe) {
    const Buf s = song();
    for (const auto& pr : presets()) {
        const Buf o = run(info(), s, std::vector<std::pair<int, double>>(pr.values.begin(), pr.values.end()));
        INFO("preset %-24s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 6.0);
    }
}
