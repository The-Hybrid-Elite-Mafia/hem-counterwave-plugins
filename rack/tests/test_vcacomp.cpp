// HEM VCA Compressor - engine tests: defaults transparent, static curve per ratio, negative makeup, attack / release
// timing, PUNCH, VINTAGE colour, HPF side-chain, EXT key, VU telemetry, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "CompTestUtil.h"
#include "VcaCompressorEngine.h"
#include "tests/TestHarness.h"

using namespace hem;
using namespace hem::vcacomp;
using namespace hem::rtest;
using namespace hem::ctest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<VcaCompressorEngine>(); };
        return p;
    }();
    return i;
}
} // namespace

TEST(vca_defaults_are_transparent_and_never_clip) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB, output peak %.2f dBFS", diffDb(s, o), peakDb(o));
    CHECK(diffDb(s, o) < -120.0);
    CHECK(peakDb(o) <= 0.0);
}

TEST(vca_static_curve_follows_every_ratio) {
    const Buf in = sine(1000.0, -10.0, 2.0);
    for (int r = 0; r < 7; ++r) {
        const Buf o = run(info(), in, {{kThreshold, -30.0}, {kRatio, r}, {kAttack, 1.0}, {kRelease, 50.0}});
        const double want = -30.0 + 20.0 / kRatios[r];
        INFO("RATIO %s: out %.2f dBFS, expected %.2f", params()[kRatio].format(r).c_str(), settled(o), want);
        CHECK(std::fabs(settled(o) - want) < 0.5);
    }
}

TEST(vca_makeup_goes_both_ways) {
    const Buf in = sine(1000.0, -20.0, 1.0);
    for (double m : {-12.0, 12.0}) {
        const Buf o = run(info(), in, {{kMakeup, m}});
        INFO("MAKEUP %+.0f dB on a -20 dBFS tone (no compression): %.2f dBFS", m, settled(o));
        CHECK(std::fabs(settled(o) - (-20.0 + m)) < 0.05);
    }
}

TEST(vca_attack_and_release_times) {
    // -40 -> -10 dBFS into thr -30 at 4:1: 15 dB of reduction
    const Buf in = step(-40.0, -10.0, 0.5, 1.5, 3.0);
    for (double a : {0.3, 10.0, 30.0}) {
        const auto g = grTrace<VcaCompressorEngine>(info(), in, {{kThreshold, -30.0}, {kAttack, a}, {kRelease, 200.0}});
        const double t = settleMs(g, 24000, 0.0, 15.0, 1.0 - std::exp(-1.0));
        INFO("ATTACK %.1f ms: 63%% of the reduction after %.2f ms", a, t);
        CHECK(t > a * 0.6 && t < a * 1.6 + 0.3);
    }
    for (double r : {20.0, 500.0}) {
        const auto g = grTrace<VcaCompressorEngine>(info(), in, {{kThreshold, -30.0}, {kAttack, 1.0}, {kRelease, r}});
        const double t = settleMs(g, 72000 + 480, g[72000], 0.0, 1.0 - std::exp(-1.0));
        INFO("RELEASE %.0f ms: 63%% recovered after %.1f ms (after the 10 ms hold)", r, t);
        CHECK(t > r * 0.6 && t < r * 1.6);
    }
}

TEST(vca_punch_and_vintage) {
    const Buf h = hits(-6.0, 2.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -30.0}, {kRatio, 3}, {kAttack, 3.0}, {kRelease, 100.0}};
    auto ps = set;
    ps.push_back({kMode, kPunch});
    const double fc = pk(run(info(), h, set), 1.6, 1.603), fp = pk(run(info(), h, ps), 1.6, 1.603);
    INFO("first 3 ms of a hit: CLEAN %.1f dBFS, PUNCH %.1f dBFS", fc, fp);
    CHECK(fp - fc > 2.0);
    const Buf t = sine(200.0, -12.0, 2.0);
    const Buf v = run(info(), t, {{kThreshold, -20.0}, {kRatio, 0}, {kMode, kVintage}});
    const double h2 = toneDb(v, 400.0, 48000) - toneDb(v, 200.0, 48000);
    INFO("VINTAGE 2nd harmonic: %.1f dB under the tone", h2);
    CHECK(h2 > -60.0 && h2 < -20.0);
}

TEST(vca_sidechain_hpf_and_ext) {
    const Buf sub = sine(45.0, -6.0, 2.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -24.0}, {kRatio, 3}, {kAttack, 5.0}, {kRelease, 200.0}};
    auto hs = set;
    hs.push_back({kSidechain, kScHpf});
    const double a = settled(run(info(), sub, set), 45.0) + 6.0, b = settled(run(info(), sub, hs), 45.0) + 6.0;
    INFO("45 Hz sub: INT %.1f dB, HPF %.1f dB", a, b);
    CHECK(a < -10.0);
    CHECK(b > a + 6.0);
    const Buf tone = sine(1000.0, -12.0, 2.0);
    const Buf o = runKeyed<VcaCompressorEngine>(info(), tone, keyBurst(2.0, 1.0, 1.5),
                                                {{kThreshold, -30.0}, {kRatio, 3}, {kAttack, 2.0}, {kRelease, 80.0}, {kSidechain, kScExt}});
    const double before = toneDb(o, 1000.0, 24000, 46000), during = toneDb(o, 1000.0, 60000, 71000);
    INFO("EXT: tone before the key %.1f dB, while it plays %.1f dB", before, during);
    CHECK(std::fabs(before + 12.0) < 0.3);
    CHECK(during < before - 15.0);
}

TEST(vca_vu_reads_zero_at_minus_18) {
    VcaCompressorEngine e;
    setUp(e, info(), {}, 256);
    const Buf in = sine(1000.0, -18.0, 2.0);
    Buf o = silence(2.0);
    for (int s = 0; s + 256 <= in.frames(); s += 256) {
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, nullptr, 0);
    }
    rack::Telemetry t;
    e.publish(t);
    INFO("-18 dBFS sine: VU in %.2f, VU out %.2f", static_cast<double>(t.get(rackcomp::kTVuIn)), static_cast<double>(t.get(rackcomp::kTVuOut)));
    CHECK(std::fabs(t.get(rackcomp::kTVuIn)) < 0.2f);
    CHECK(std::fabs(t.get(rackcomp::kTVuOut)) < 0.2f);
}

TEST(vca_every_preset_is_safe) {
    const Buf s = song();
    for (const auto& pr : presets()) {
        const Buf o = run(info(), s, std::vector<std::pair<int, double>>(pr.values.begin(), pr.values.end()));
        INFO("preset %-24s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 6.0);
    }
}
