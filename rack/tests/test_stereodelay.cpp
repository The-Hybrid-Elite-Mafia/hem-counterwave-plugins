// HEM Stereo Delay - engine tests: defaults transparent, echo times per note value (own BPM and host tempo), feedback
// per repeat, routing and the four delay modes, filters / damping / diffusion on the repeats, modulation, width, mix,
// FEEDBACK 100 % stays bounded, smooth time changes, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "StereoDelayEngine.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::stereodelay;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<StereoDelayEngine>(); };
        return p;
    }();
    return i;
}
// a 2 ms 2 kHz click at t=0.1 s on the chosen channels (1 = L, 2 = R, 3 = both)
Buf click(double seconds, int chans = 3, double f = 2000.0) {
    Buf b = silence(seconds);
    for (int i = 0; i < 96; ++i) {
        const float v = static_cast<float>(0.5 * std::sin(2 * kPi * f * i / 48000.0) * std::sin(kPi * i / 96.0));
        if (chans & 1) b.ch[0][static_cast<std::size_t>(4800 + i)] = v;
        if (chans & 2) b.ch[1][static_cast<std::size_t>(4800 + i)] = v;
    }
    return b;
}
// peak level of channel c in a window around time t (s)
double at(const Buf& b, int c, double t, double half = 0.004) {
    double m = 0;
    const int i0 = std::max(0, static_cast<int>((t - half) * 48000)), i1 = std::min(b.frames(), static_cast<int>((t + half) * 48000));
    for (int i = i0; i < i1; ++i) m = std::max(m, static_cast<double>(std::fabs(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)])));
    return 20.0 * std::log10(m + 1e-12);
}
// time (s) of the loudest sample of channel c after t0 (skipping the dry click)
double firstEcho(const Buf& b, int c, double t0) {
    double m = 0, tm = 0;
    for (int i = static_cast<int>(t0 * 48000); i < b.frames(); ++i) {
        const double v = std::fabs(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]);
        if (v > m * 1.0001) { m = v; tm = i / 48000.0; }
        if (m > 0.05 && i / 48000.0 > tm + 0.02) break;
    }
    return tm;
}
const std::vector<std::pair<int, double>> kWet = {{kMix, 100.0}, {kSync, 0.0}};
std::vector<std::pair<int, double>> wet(std::vector<std::pair<int, double>> more) {
    auto s = kWet;
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(delay_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults (MIX 0) on a real drum clip: largest difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -200.0);
}

TEST(delay_times_follow_the_note_values) {
    // own BPM 120: 1/16 = 125 ms, 1/8T = 166.7, 1/8 = 250, 1/8D = 375, 1/4 = 500; BPM 90: 1/4 = 666.7 ms
    struct C { int div; double bpm, ms; } cs[] = {{4, 120, 125.0}, {6, 120, 166.667}, {7, 120, 250.0}, {8, 120, 375.0}, {10, 120, 500.0}, {10, 90, 666.667}};
    for (const auto& c : cs) {
        const Buf o = run(info(), click(1.2), wet({{kTimeL, c.div}, {kTimeR, c.div}, {kBpm, c.bpm}}));
        const double t = (firstEcho(o, 0, 0.11) - 0.1) * 1000.0;
        INFO("%s at %.0f BPM: echo after %.1f ms (expected %.1f)", params()[kTimeL].format(c.div).c_str(), c.bpm, t, c.ms);
        CHECK(std::fabs(t - c.ms) < 1.0);
    }
}

TEST(delay_sync_follows_host_tempo) {
    StereoDelayEngine e;
    e.prepare(48000.0, 256, 2);
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, params()[static_cast<std::size_t>(i)].def);
    e.setHostTempo(100.0);
    INFO("SYNC on, host 100 BPM: 1/8 = %.1f ms (expected 300); SYNC off: %.1f ms (own 120 BPM = 250)", e.delaySeconds(0) * 1000.0,
         [&] { e.setParam(kSync, 0.0); return e.delaySeconds(0) * 1000.0; }());
    CHECK(std::fabs(e.delaySeconds(0) - 0.250) < 1e-9);
    e.setParam(kSync, 1.0);
    CHECK(std::fabs(e.delaySeconds(0) - 0.300) < 1e-9);
    CHECK(std::fabs(e.bpm() - 100.0) < 1e-9);
}

TEST(delay_feedback_sets_each_repeat) {
    for (double fb : {25.0, 50.0, 80.0}) {
        const Buf o = run(info(), click(1.5), wet({{kFeedbackL, fb}, {kFeedbackR, fb}}));
        const double r1 = at(o, 0, 0.35), r2 = at(o, 0, 0.60), r3 = at(o, 0, 0.85);
        const double want = 20.0 * std::log10(fb / 100.0);
        INFO("FEEDBACK %.0f%%: repeat 2 %+.2f dB, repeat 3 %+.2f dB vs the one before (expected %+.2f)", fb, r2 - r1, r3 - r2, want);
        CHECK(std::fabs(r2 - r1 - want) < 0.3);
        CHECK(std::fabs(r3 - r2 - want) < 0.3);
    }
}

TEST(delay_routing_and_modes) {
    // click on the left only
    const auto lr = [](const Buf& o, double t) { return std::pair<double, double>{at(o, 0, t), at(o, 1, t)}; };
    {   // STEREO: repeats stay left
        const Buf o = run(info(), click(1.0, 1), wet({{kFeedbackL, 60.0}, {kFeedbackR, 60.0}}));
        const auto [l2, r2] = lr(o, 0.60);
        INFO("STEREO, left click: repeat 2 left %.1f dB, right %.1f dB", l2, r2);
        CHECK(l2 > -20.0 && r2 < -100.0);
    }
    {   // PING PONG routing: 1st repeat left, 2nd right, 3rd left
        const Buf o = run(info(), click(1.2, 1), wet({{kFeedbackL, 60.0}, {kFeedbackR, 60.0}, {kRouting, kPingPong}}));
        const auto [l1, r1] = lr(o, 0.35);
        const auto [l2, r2] = lr(o, 0.60);
        const auto [l3, r3] = lr(o, 0.85);
        INFO("PING PONG routing: repeats L/R %.0f/%.0f, %.0f/%.0f, %.0f/%.0f dB", l1, r1, l2, r2, l3, r3);
        CHECK(l1 > r1 + 60.0);
        CHECK(r2 > l2 + 60.0);
        CHECK(l3 > r3 + 60.0);
    }
    {   // PING PONG mode: a RIGHT-only click still starts left (mono into the left line) and bounces
        const Buf o = run(info(), click(1.0, 2), wet({{kFeedbackL, 60.0}, {kFeedbackR, 60.0}, {kMode, kModePingPong}}));
        const auto [l1, r1] = lr(o, 0.35);
        const auto [l2, r2] = lr(o, 0.60);
        INFO("PING PONG mode, right click: repeat 1 L/R %.0f/%.0f, repeat 2 %.0f/%.0f dB", l1, r1, l2, r2);
        CHECK(l1 > r1 + 60.0);
        CHECK(r2 > l2 + 60.0);
    }
    {   // DUAL: a left-only click echoes on both sides at their own times
        const Buf o = run(info(), click(1.0, 1), wet({{kMode, kDual}, {kTimeL, 7}, {kTimeR, 10}}));
        const double tl = firstEcho(o, 0, 0.11) - 0.1, tr = firstEcho(o, 1, 0.11) - 0.1;
        INFO("DUAL, left click: left echo %.0f ms, right echo %.0f ms (1/8 and 1/4)", tl * 1000, tr * 1000);
        CHECK(std::fabs(tl - 0.25) < 0.002);
        CHECK(std::fabs(tr - 0.50) < 0.002);
    }
    {   // WIDE: the right side 12 ms later
        const Buf o = run(info(), click(1.0), wet({{kMode, kWide}}));
        const double tl = firstEcho(o, 0, 0.11) - 0.1, tr = firstEcho(o, 1, 0.11) - 0.1;
        INFO("WIDE: left %.1f ms, right %.1f ms", tl * 1000, tr * 1000);
        CHECK(std::fabs((tr - tl) * 1000.0 - 12.0) < 0.5);
    }
}

TEST(delay_filters_damping_diffusion_shape_the_repeats) {
    // 100 Hz and 10 kHz tone bursts: HPF / LPF in the loop take more off each repeat
    const auto burst = [](double f) {
        Buf b = silence(1.5);
        for (int i = 0; i < 4800; ++i) b.ch[0][static_cast<std::size_t>(4800 + i)] = b.ch[1][static_cast<std::size_t>(4800 + i)] =
            static_cast<float>(0.3 * std::sin(2 * kPi * f * i / 48000.0));
        return b;
    };
    const auto rep = [](const Buf& o, int n, double f) { return toneDb(o, f, static_cast<int>((0.1 + 0.25 * n) * 48000) + 600, static_cast<int>((0.1 + 0.25 * n) * 48000) + 4200); };
    const std::vector<std::pair<int, double>> fb = {{kFeedbackL, 70.0}, {kFeedbackR, 70.0}};
    auto base = wet(fb);
    const Buf lo = run(info(), burst(100.0), base), loH = run(info(), burst(100.0), wet({{kFeedbackL, 70.0}, {kFeedbackR, 70.0}, {kHpf, 400.0}}));
    INFO("100 Hz, repeat 2: open %.1f dB, HPF 400 Hz %.1f dB", rep(lo, 2, 100.0), rep(loH, 2, 100.0));
    CHECK(rep(loH, 2, 100.0) < rep(lo, 2, 100.0) - 30.0);
    const Buf hi = run(info(), burst(10000.0), base);
    const Buf hiL = run(info(), burst(10000.0), wet({{kFeedbackL, 70.0}, {kFeedbackR, 70.0}, {kLpf, 2500.0}}));
    const Buf hiD = run(info(), burst(10000.0), wet({{kFeedbackL, 70.0}, {kFeedbackR, 70.0}, {kDamping, 60.0}}));
    const double o1 = rep(hi, 1, 1e4), o2 = rep(hi, 2, 1e4), d1 = rep(hiD, 1, 1e4), d2 = rep(hiD, 2, 1e4);
    INFO("10 kHz: open %.1f / %.1f dB, LPF 2.5k repeat 1 %.1f, DAMPING 60%% %.1f / %.1f dB (repeats 1 / 2)", o1, o2, rep(hiL, 1, 1e4), d1, d2);
    CHECK(rep(hiL, 1, 1e4) < o1 - 18.0);
    CHECK(d1 < o1 - 3.0);
    CHECK((d1 - d2) > (o1 - o2) + 3.0); // each repeat darker than the one before
    // DIFFUSION: the click's repeat is smeared: lower peak, energy kept
    const Buf c0 = run(info(), click(1.0), wet({})), cD = run(info(), click(1.0), wet({{kDiffusion, 100.0}}));
    const double p0 = at(c0, 0, 0.35, 0.03), pD = at(cD, 0, 0.35, 0.03);
    const double e0 = rmsDb(c0, 15600, 18000), eD = rmsDb(cD, 15600, 18000);
    INFO("DIFFUSION 100%%: repeat peak %.1f -> %.1f dB, energy %.1f -> %.1f dB", p0, pD, e0, eD);
    CHECK(pD < p0 - 4.0);
    CHECK(std::fabs(eD - e0) < 3.0);
}

TEST(delay_modulation_wobbles_the_repeats) {
    // a steady 1 kHz tone through the wet path: MOD DEPTH spreads it (FM sidebands at +-rate)
    const Buf in = sine(1000.0, -12.0, 3.0);
    const Buf a = run(info(), in, wet({{kModRate, 4.0}}));
    const Buf b = run(info(), in, wet({{kModRate, 4.0}, {kModDepth, 100.0}}));
    const double sa = toneDb(a, 1004.0, 48000) - toneDb(a, 1000.0, 48000), sb = toneDb(b, 1004.0, 48000) - toneDb(b, 1000.0, 48000);
    INFO("sideband at +4 Hz vs the tone: depth 0 %.1f dB, depth 100 %.1f dB", sa, sb);
    CHECK(sb > sa + 20.0);
}

TEST(delay_width_and_mix) {
    // a left-only click, WIDTH 0 = mono echoes
    const Buf o = run(info(), click(1.0, 1), wet({{kWidth, 0.0}}));
    INFO("WIDTH 0, left click: echo left %.1f dB, right %.1f dB", at(o, 0, 0.35), at(o, 1, 0.35));
    CHECK(std::fabs(at(o, 0, 0.35) - at(o, 1, 0.35)) < 0.01);
    // MIX 50 %: full dry + full echo; MIX 100 %: no dry
    const Buf m50 = run(info(), click(1.0), {{kMix, 50.0}, {kSync, 0.0}}), m100 = run(info(), click(1.0), wet({}));
    INFO("MIX 50%%: dry %.1f dB, echo %.1f dB; MIX 100%%: dry %.1f dB", at(m50, 0, 0.101), at(m50, 0, 0.35), at(m100, 0, 0.101));
    CHECK(std::fabs(at(m50, 0, 0.101) - at(m50, 0, 0.35)) < 0.2);
    CHECK(at(m100, 0, 0.101) < -100.0);
}

TEST(delay_full_feedback_stays_bounded) {
    const Buf o = run(info(), gain(song(), 6.0), wet({{kFeedbackL, 100.0}, {kFeedbackR, 100.0}, {kTimeL, 2}, {kTimeR, 3}}));
    INFO("FEEDBACK 100%% on a hot song: peak %.1f dBFS", peakDb(o));
    CHECK(allFinite(o));
    CHECK(peakDb(o) < 3.0);
}

TEST(delay_time_change_glides_without_clicks) {
    // a 200 Hz tone, the time jumps from 1/8 to 1/4 mid-way: the output never jumps more than the tone itself would
    StereoDelayEngine e;
    e.prepare(48000.0, 256, 2);
    for (int i = 0; i < kNumParams; ++i) e.setParam(i, params()[static_cast<std::size_t>(i)].def);
    e.setParam(kMix, 100.0);
    e.setParam(kSync, 0.0);
    const Buf in = sine(200.0, -6.0, 2.0);
    Buf o = silence(2.0);
    for (int s = 0; s + 256 <= in.frames(); s += 256) {
        if (s == 48000) e.setParam(kTimeL, 10);
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, nullptr, 0);
    }
    double mx = 0;
    for (int i = 47000; i < 96000; ++i) mx = std::max(mx, static_cast<double>(std::fabs(o.ch[0][static_cast<std::size_t>(i)] - o.ch[0][static_cast<std::size_t>(i - 1)])));
    const double toneStep = 0.501 * 2 * kPi * 200.0 / 48000.0;
    INFO("largest sample-to-sample step while the time glides: %.4f (the tone's own %.4f)", mx, toneStep);
    CHECK(mx < 1.5 * toneStep);
}

TEST(delay_every_preset_is_safe) {
    const Buf s = song();
    for (const auto& pr : presets()) {
        const Buf o = run(info(), s, std::vector<std::pair<int, double>>(pr.values.begin(), pr.values.end()));
        INFO("preset %-22s out peak %6.1f dBFS, rms %6.1f dB", pr.name.c_str(), peakDb(o), rmsDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
