// HEM Compressor - engine tests: static curve per ratio, knee, attack / release timing, PUNCH vs CLEAN, VINTAGE
// colour, side-chain HPF and EXT key, MIX, inf:1 catch, defaults transparent, a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "CompressorEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::compressor;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<CompressorEngine>(); };
        return p;
    }();
    return i;
}
// steady tone level after the engine settled (last half second)
double settled(const Buf& o, double f = 1000.0) { return toneDb(o, f, o.frames() - 24000); }
// level of the output in a window (s), peak dB
double pk(const Buf& b, double t0, double t1) { return peakDb(b, static_cast<int>(t0 * 48000), static_cast<int>(t1 * 48000)); }
// a tone that jumps from `lo` to `hi` dBFS at t1 and back at t2
Buf step(double lo, double hi, double t1, double t2, double seconds, double f = 1000.0) {
    Buf b = silence(seconds);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = i / 48000.0;
        const double a = std::pow(10.0, ((t >= t1 && t < t2) ? hi : lo) / 20.0);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(a * std::sin(2 * kPi * f * t));
    }
    return b;
}
// drum-like hits: 0.5 ms attack, 80 ms decay, every 0.4 s
Buf hits(double dbfs, double seconds) {
    Buf b = silence(seconds);
    const double a = std::pow(10.0, dbfs / 20.0);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = std::fmod(i / 48000.0, 0.4);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] =
            static_cast<float>(a * std::min(1.0, t / 0.0005) * std::exp(-t / 0.08) * std::sin(2 * kPi * 180.0 * t));
    }
    return b;
}
// time (ms after t0) until the gain-reduction trace reaches `frac` of its final change
double settleMs(const std::vector<double>& gr, int i0, double from, double to, double frac) {
    for (std::size_t i = static_cast<std::size_t>(i0); i < gr.size(); ++i)
        if (std::fabs(gr[i] - from) >= frac * std::fabs(to - from)) return (static_cast<double>(i) - i0) / 48.0;
    return 1e9;
}
// run the engine sample by sample and record its gain reduction
std::vector<double> grTrace(const Buf& in, const std::vector<std::pair<int, double>>& set) {
    CompressorEngine e;
    e.prepare(48000.0, 1, 2);
    const auto ps = params();
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, ps[static_cast<std::size_t>(i)].def);
    for (auto [k, v] : set) e.setParam(k, v);
    std::vector<double> g;
    g.reserve(static_cast<std::size_t>(in.frames()));
    for (int i = 0; i < in.frames(); ++i) {
        const float a = in.ch[0][static_cast<std::size_t>(i)], b = in.ch[1][static_cast<std::size_t>(i)];
        const float* ip[2] = {&a, &b};
        float oa = 0, ob = 0;
        float* op[2] = {&oa, &ob};
        e.process(ip, op, 2, 1, nullptr, 0);
        g.push_back(e.grDb());
    }
    return g;
}
} // namespace

TEST(comp_defaults_are_transparent_and_never_clip) {
    // THRESHOLD 0 dB, MAKEUP 0, MIX 100, CLEAN: a real song passes untouched
    const Buf s = loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0);
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB, output peak %.2f dBFS", diffDb(s, o), peakDb(o));
    CHECK(diffDb(s, o) < -120.0);
    CHECK(peakDb(o) <= 0.0);
}

TEST(comp_static_curve_follows_every_ratio) {
    // -10 dBFS tone, threshold -30: 20 dB over, so the output sits at -30 + 20/ratio
    const Buf in = sine(1000.0, -10.0, 2.0);
    for (int r = 0; r < 7; ++r) {
        const Buf o = run(info(), in, {{kThreshold, -30.0}, {kRatio, r}, {kAttack, 1.0}, {kRelease, 50.0}});
        const double want = kRatios[r] >= 1000.0 ? -30.0 : -30.0 + 20.0 / kRatios[r];
        INFO("RATIO %s: out %.2f dBFS, expected %.2f", params()[kRatio].format(r).c_str(), settled(o), want);
        CHECK(std::fabs(settled(o) - want) < 0.5);
    }
}

TEST(comp_knee_rounds_the_corner) {
    // exactly at the threshold: hard knee does nothing, a 12 dB knee already pulls 12/8 x (1 - 1/4) = 1.125 dB
    const Buf in = sine(1000.0, -20.0, 2.0);
    const Buf hard = run(info(), in, {{kThreshold, -20.0}, {kRatio, 2}});
    const Buf soft = run(info(), in, {{kThreshold, -20.0}, {kRatio, 2}, {kKnee, 12.0}});
    INFO("tone at the threshold: hard knee %.2f dB, 12 dB knee %.2f dB", settled(hard), settled(soft));
    CHECK(std::fabs(settled(hard) + 20.0) < 0.15);
    CHECK(std::fabs(settled(soft) - (-20.0 - 1.125)) < 0.3);
}

TEST(comp_attack_and_release_times) {
    // -40 -> -10 dBFS step into thr -30, 4:1 (20 dB over = 15 dB of reduction): ATTACK / RELEASE set the time constants
    const Buf in = step(-40.0, -10.0, 0.5, 1.5, 3.0);
    for (double a : {1.0, 30.0}) {
        const auto g = grTrace(in, {{kThreshold, -30.0}, {kAttack, a}, {kRelease, 200.0}});
        const double t = settleMs(g, 24000, 0.0, 15.0, 1.0 - std::exp(-1.0));
        INFO("ATTACK %.0f ms: reduction reached 63%% after %.2f ms", a, t);
        CHECK(t > a * 0.6 && t < a * 1.6 + 0.3);
    }
    for (double r : {50.0, 500.0}) {
        const auto g = grTrace(in, {{kThreshold, -30.0}, {kAttack, 1.0}, {kRelease, r}});
        const double t = settleMs(g, 72000 + 480, g[72000], 0.0, 1.0 - std::exp(-1.0));
        INFO("RELEASE %.0f ms: 63%% recovered %.1f ms after the 10 ms hold", r, t);
        CHECK(t > r * 0.6 && t < r * 1.6);
    }
}

TEST(comp_punch_lets_the_hit_through) {
    const Buf in = hits(-6.0, 2.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -30.0}, {kRatio, 3}, {kAttack, 3.0}, {kRelease, 100.0}};
    auto pset = set;
    pset.push_back({kMode, kPunch});
    const Buf clean = run(info(), in, set), punch = run(info(), in, pset);
    const double fc = pk(clean, 1.6, 1.603), fp = pk(punch, 1.6, 1.603);
    INFO("first 3 ms of a hit: CLEAN %.1f dBFS, PUNCH %.1f dBFS", fc, fp);
    CHECK(fp - fc > 2.0);
}

TEST(comp_vintage_adds_warm_harmonics) {
    const Buf in = sine(200.0, -12.0, 2.0);
    const Buf clean = run(info(), in, {{kThreshold, -20.0}, {kRatio, 1}});
    const Buf vint = run(info(), in, {{kThreshold, -20.0}, {kRatio, 1}, {kMode, kVintage}});
    const double h2c = toneDb(clean, 400.0, 48000) - toneDb(clean, 200.0, 48000);
    const double h2v = toneDb(vint, 400.0, 48000) - toneDb(vint, 200.0, 48000);
    INFO("2nd harmonic vs the 200 Hz tone: CLEAN %.1f dB, VINTAGE %.1f dB", h2c, h2v);
    CHECK(h2c < -90.0);
    CHECK(h2v > -60.0 && h2v < -20.0);
}

TEST(comp_sidechain_hpf_ignores_the_808) {
    // a 45 Hz 808-style sub at -6 dBFS: OFF ducks it hard, HPF (100 Hz) barely moves
    const Buf in = sine(45.0, -6.0, 2.0);
    const std::vector<std::pair<int, double>> set = {{kThreshold, -24.0}, {kRatio, 3}, {kAttack, 5.0}, {kRelease, 200.0}};
    auto hset = set;
    hset.push_back({kSidechain, kScHpf});
    const Buf off = run(info(), in, set), hpf = run(info(), in, hset);
    const double a = settled(off, 45.0) + 6.0, b = settled(hpf, 45.0) + 6.0;
    INFO("45 Hz sub at -6 dBFS: SC OFF %.1f dB change, SC HPF %.1f dB", a, b);
    CHECK(a < -10.0);
    CHECK(b > a + 6.0);
}

TEST(comp_external_key_ducks) {
    // EXT: a steady tone, ducked only while the key (kick-style burst on the side-chain bus) plays
    const Buf in = sine(1000.0, -12.0, 2.0);
    Buf key = silence(2.0);
    for (int i = 48000; i < 72000; ++i) key.ch[0][static_cast<std::size_t>(i)] = key.ch[1][static_cast<std::size_t>(i)] =
        static_cast<float>(0.7 * std::sin(2 * kPi * 60.0 * i / 48000.0));
    CompressorEngine e;
    e.prepare(48000.0, 256, 2);
    const auto ps = params();
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, ps[static_cast<std::size_t>(i)].def);
    e.setParam(kThreshold, -30.0);
    e.setParam(kRatio, 4);
    e.setParam(kAttack, 2.0);
    e.setParam(kRelease, 80.0);
    e.setParam(kSidechain, kScExt);
    Buf o = silence(2.0);
    for (int s = 0; s < 96000; s += 256) {
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        const float* kp[2] = {&key.ch[0][static_cast<std::size_t>(s)], &key.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, kp, 2);
    }
    const double before = toneDb(o, 1000.0, 24000, 46000), during = toneDb(o, 1000.0, 60000, 71000);
    INFO("tone -12 dBFS: before the key %.1f dB, while the key plays %.1f dB", before, during);
    CHECK(std::fabs(before + 12.0) < 0.3);
    CHECK(during < before - 15.0);
}

TEST(comp_mix_blends_parallel) {
    // 50% MIX of a dry -10 and a crushed -30 (inf:1 at -30): amplitude average
    const Buf in = sine(1000.0, -10.0, 2.0);
    const Buf o = run(info(), in, {{kThreshold, -30.0}, {kRatio, 6}, {kAttack, 1.0}, {kMix, 50.0}});
    const double want = 20.0 * std::log10(0.5 * std::pow(10.0, -10.0 / 20.0) + 0.5 * std::pow(10.0, -30.0 / 20.0));
    INFO("MIX 50%%: %.2f dB, expected %.2f", settled(o), want);
    CHECK(std::fabs(settled(o) - want) < 0.5);
}

TEST(comp_brickwall_preset_catches_peaks) {
    // inf:1 at -6 with 0.1 ms attack on a real song pushed up 6 dB: peaks held near -6 (a compressor, not a limiter:
    // the first fraction of a millisecond of a hit may get through)
    const Buf s = gain(loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0), 6.0);
    const Buf o = run(info(), s, {{kThreshold, -6.0}, {kRatio, 6}, {kAttack, 0.1}, {kRelease, 50.0}});
    INFO("song +6 dB: in peak %.1f dBFS, out peak %.1f dBFS", peakDb(s), peakDb(o));
    CHECK(peakDb(o) < -3.0);
    CHECK(allFinite(o));
}

TEST(comp_every_preset_is_safe) {
    const Buf s = loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0);
    for (const auto& pr : presets()) {
        std::vector<std::pair<int, double>> set(pr.values.begin(), pr.values.end());
        const Buf o = run(info(), s, set);
        INFO("preset %-26s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 6.0);
    }
}
