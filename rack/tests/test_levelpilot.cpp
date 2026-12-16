// HEM LevelPilot - engine tests: riding to target, gain limits, bleed guard / idle, speed, look-ahead, music detect,
// voice detect, automation WRITE / READ, bypass, trim, clip lamp.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LevelPilotEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <functional>
#include <numbers>

using namespace hem;
using namespace hem::levelpilot;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kLook = 960; // 20 ms at 48 kHz
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<LevelPilotEngine>(); };
        return p;
    }();
    return i;
}
using Settings = std::vector<std::pair<int, double>>;
struct Phrase { double t0, t1, rmsDb; double f = 220.0; };
// a voice-like tone stack (f, 3f, 6f) with phrases at given RMS levels; silence (or a noise floor) elsewhere
Buf vocal(double seconds, const std::vector<Phrase>& ph, double floorDb = -200.0) {
    Buf b = silence(seconds);
    uint32_t r = 777;
    const double fl = std::pow(10.0, floorDb / 20.0) * std::sqrt(3.0);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = i / 48000.0;
        double v = 0.0;
        for (const auto& p : ph)
            if (t >= p.t0 && t < p.t1) {
                const double a = std::pow(10.0, p.rmsDb / 20.0) / std::sqrt(1.5); // 3 equal sines: RMS = a * sqrt(3/2)
                v = a * (std::sin(2 * kPi * p.f * t) + std::sin(2 * kPi * 3 * p.f * t) + std::sin(2 * kPi * 6 * p.f * t));
            }
        r = r * 1664525u + 1013904223u;
        v += fl * ((static_cast<double>(r >> 8) / 16777216.0) * 2.0 - 1.0);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(v);
    }
    return b;
}
double rmsAt(const Buf& b, double t0, double t1) { return rmsDb(b, static_cast<int>(t0 * 48000), static_cast<int>(t1 * 48000)); }
Buf runFull(const Buf& in, const Settings& s, const Buf* key, LevelPilotEngine* keep = nullptr,
            const std::function<void(LevelPilotEngine&, int)>& afterBlock = {}) {
    LevelPilotEngine own;
    LevelPilotEngine& e = keep ? *keep : own;
    rack::applyDefaults(info(), e);
    for (const auto& [i, v] : s) e.setParam(i, v);
    e.prepare(48000, 256, 2);
    Buf out = in;
    for (int s0 = 0; s0 < in.frames(); s0 += 256) {
        const int m = std::min(256, in.frames() - s0);
        const float* ip[2] = {in.ch[0].data() + s0, in.ch[1].data() + s0};
        float* op[2] = {out.ch[0].data() + s0, out.ch[1].data() + s0};
        if (key) {
            const float* sp[2] = {key->ch[0].data() + s0, key->ch[1].data() + s0};
            e.process(ip, op, 2, m, sp, 2);
        } else {
            e.process(ip, op, 2, m, nullptr, 0);
        }
        if (afterBlock) afterBlock(e, s0);
    }
    return out;
}
} // namespace

TEST(levelpilot_rides_phrases_to_target) {
    // loud and quiet phrases (-15 / -26 dBFS RMS): both come out near the -21 target
    const Buf in = vocal(8.0, {{0.5, 2.5, -15.0}, {3.0, 5.0, -26.0}, {5.5, 7.5, -18.0}});
    const Buf o = runFull(in, {}, nullptr);
    const double a = rmsAt(o, 1.5, 2.4), b = rmsAt(o, 4.0, 4.9), c = rmsAt(o, 6.5, 7.4);
    INFO("phrases at -15 / -26 / -18 dBFS come out at %.1f / %.1f / %.1f dBFS (target -21)", a, b, c);
    CHECK(std::fabs(a + 21.0) < 1.0);
    CHECK(std::fabs(b + 21.0) < 1.0);
    CHECK(std::fabs(c + 21.0) < 1.0);
    // spread before vs after
    CHECK(std::max({a, b, c}) - std::min({a, b, c}) < 1.5);
}

TEST(levelpilot_gain_limits) {
    const Buf in = vocal(6.0, {{0.5, 2.5, -40.0}, {3.0, 5.5, -3.0}});
    const Buf o = runFull(in, {{kBleedGuard, -48.0}}, nullptr);
    const double q = rmsAt(o, 1.5, 2.4) - rmsAt(in, 1.5, 2.4), l = rmsAt(o, 4.0, 5.4) - rmsAt(in, 4.0, 5.4);
    INFO("-40 dBFS phrase pushed %+.2f dB (MAX +6), -3 dBFS phrase pulled %+.2f dB (MIN -6)", q, l);
    CHECK(std::fabs(q - 6.0) < 0.1);
    CHECK(std::fabs(l + 6.0) < 0.1);
    const Buf o2 = runFull(in, {{kMaxGain, 3.0}, {kMinGain, -9.0}}, nullptr);
    CHECK(std::fabs(rmsAt(o2, 1.5, 2.4) - rmsAt(in, 1.5, 2.4) - 3.0) < 0.1);
    CHECK(std::fabs(rmsAt(o2, 4.0, 5.4) - rmsAt(in, 4.0, 5.4) + 9.0) < 0.1);
}

TEST(levelpilot_bleed_guard_and_idle) {
    // phrases with -50 dBFS room bleed between: the bleed is NOT pushed up to the target; it rests at IDLE GAIN
    const Buf in = vocal(6.0, {{0.5, 2.0, -26.0}, {4.0, 5.5, -26.0}}, -50.0);
    for (double idle : {0.0, -6.0}) {
        const Buf o = runFull(in, {{kBleedGuard, -40.0}, {kIdleGain, idle}}, nullptr);
        const double gap = rmsAt(o, 3.0, 3.8) - rmsAt(in, 3.0, 3.8), voc = rmsAt(o, 1.5, 1.9) - rmsAt(in, 1.5, 1.9);
        INFO("IDLE %+.0f: bleed between phrases %+.2f dB, phrase %+.2f dB", idle, gap, voc);
        CHECK(std::fabs(gap - idle) < 0.3);
        CHECK(std::fabs(voc - 5.0) < 1.0);
    }
    // with the guard all the way down (-48) the -50 dBFS bleed is still guarded; a -45 dBFS bleed would be ridden
    LevelPilotEngine e;
    rack::Telemetry t;
    runFull(vocal(2.0, {}, -45.0), {{kBleedGuard, -40.0}}, nullptr, &e);
    e.publish(t);
    CHECK(t.get(kTResting) > 0.5f);
    CHECK(t.get(kTRiding) < 0.5f);
}

TEST(levelpilot_fast_vs_slow) {
    // a step from -21 to -9 dBFS: time until the output is back within 2 dB of the target
    const Buf in = vocal(4.0, {{0.2, 1.5, -21.0}, {1.5, 3.9, -9.0}});
    auto settle = [&](int speed) {
        const Buf o = runFull(in, {{kSpeed, speed}, {kMinGain, -12.0}, {kLowLatency, 1.0}}, nullptr);
        for (double t = 1.5; t < 3.8; t += 0.005)
            if (std::fabs(rmsAt(o, t, t + 0.02) + 21.0) < 2.0) return t - 1.5;
        return 99.0;
    };
    const double f = settle(kFast), s = settle(kSlow);
    INFO("back within 2 dB of target after a +12 dB jump: FAST %.3f s, SLOW %.3f s", f, s);
    CHECK(f < 0.35);
    CHECK(s > 1.5 * f);
    CHECK(s < 1.5);
}

TEST(levelpilot_lookahead_and_low_latency) {
    LevelPilotEngine e;
    rack::applyDefaults(info(), e);
    e.prepare(48000, 256, 2);
    CHECK(e.latencySamples() == kLook);
    e.setParam(kLowLatency, 1.0);
    CHECK(e.latencySamples() == 0);
    // look-ahead: a loud word after a long quiet one: with look-ahead the first 20 ms of the loud word are already
    // turned down (measured on the latency-aligned output), without it they come through hot
    const Buf in = vocal(4.0, {{0.2, 2.0, -27.0}, {2.0, 3.8, -9.0}});
    const Buf la = runFull(in, {{kSpeed, kFast}, {kMinGain, -12.0}}, nullptr), ll = runFull(in, {{kSpeed, kFast}, {kMinGain, -12.0}, {kLowLatency, 1.0}}, nullptr);
    const double front = peakDb(la, 96000 + kLook, 96000 + kLook + 960) , frontLL = peakDb(ll, 96000, 96000 + 960);
    INFO("first 20 ms of the loud word: look-ahead %.1f dBFS, low latency %.1f dBFS", front, frontLL);
    // the ride glides at most 60 dB/s on FAST, so 20 ms of look-ahead buys about 1 dB on the first word's front
    CHECK(frontLL - front > 0.8);
    // the delayed path is exact: with the ride parked at 0 dB (READ, lane at 0) output = input 20 ms later
    CHECK(diffDb(in, runFull(in, {{kAutomation, kAutoRead}}, nullptr), kLook) < -200.0);
}

TEST(levelpilot_music_detect_follows_the_beat) {
    const Buf v = vocal(5.0, {{0.2, 4.8, -24.0}});
    const Buf beat = vocal(5.0, {{0.0, 5.0, -15.0, 60.0}});
    const double alone = rmsAt(runFull(v, {{kMaxGain, 12.0}}, nullptr), 3.0, 4.5);
    LevelPilotEngine e;
    const double with0 = rmsAt(runFull(v, {{kMaxGain, 12.0}}, &beat, &e), 3.0, 4.5);
    rack::Telemetry t;
    e.publish(t);
    const double withM3 = rmsAt(runFull(v, {{kMaxGain, 12.0}, {kMusicDetect, -3.0}}, &beat), 3.0, 4.5);
    INFO("vocal: alone %.1f dBFS, beat at -15 dBFS on the side-chain: MUSIC DETECT 0 -> %.1f, -3 -> %.1f (lamps: SC %.0f, influence %.0f)", alone,
         with0, withM3, t.get(kTSide), t.get(kTMusicInf));
    CHECK(std::fabs(alone + 21.0) < 1.0);
    CHECK(std::fabs(with0 + 15.0) < 1.0);
    CHECK(std::fabs(withM3 + 18.0) < 1.0);
    CHECK(t.get(kTSide) > 0.5f);
    CHECK(t.get(kTMusicInf) > 0.5f);
}

TEST(levelpilot_voice_detect_weighting) {
    // same RMS, one phrase centred in the presence band (500 Hz stack -> 0.5/1.5/3 kHz), one low (80 Hz stack)
    const Buf in = vocal(6.0, {{0.2, 2.8, -24.0, 500.0}, {3.2, 5.8, -24.0, 80.0}});
    auto diff = [&](double vd) {
        const Buf o = runFull(in, {{kVoiceDetect, vd}, {kMaxGain, 12.0}, {kMinGain, -12.0}}, nullptr);
        return rmsAt(o, 4.5, 5.7) - rmsAt(o, 1.5, 2.7);
    };
    const double flat = diff(0.0), voice = diff(12.0);
    INFO("low phrase minus presence phrase after riding: VOICE DETECT 0 %+.1f dB, +12 %+.1f dB", flat, voice);
    CHECK(voice > flat + 3.0);
}

TEST(levelpilot_automation_write_and_read) {
    const Buf in = vocal(4.0, {{0.2, 2.0, -15.0}, {2.0, 3.8, -27.0}});
    // WRITE: every block the engine hands its ride to the host, and that ride is what it plays
    LevelPilotEngine e;
    int writes = 0;
    double maxErr = 0.0;
    runFull(in, {{kAutomation, kAutoWrite}}, nullptr, &e, [&](LevelPilotEngine& en, int) {
        int idx = -1;
        double v = 0.0;
        if (en.outputParam(idx, v)) {
            ++writes;
            CHECK(idx == kRide);
            maxErr = std::max(maxErr, std::fabs(v - std::clamp(en.rideDb(), -12.0, 12.0)));
        }
    });
    INFO("WRITE: %d ride values sent to the host, largest mismatch %.4f dB", writes, maxErr);
    CHECK(writes > 100);
    CHECK(maxErr < 1e-9);
    // OFF never writes
    LevelPilotEngine off;
    int offWrites = 0;
    runFull(in, {}, nullptr, &off, [&](LevelPilotEngine& en, int) { int i; double v; if (en.outputParam(i, v)) ++offWrites; });
    CHECK(offWrites == 0);
    // READ: the Ride lane drives the gain exactly (detection ignored)
    const Buf r = runFull(in, {{kAutomation, kAutoRead}, {kRide, 5.0}}, nullptr);
    const double g = rmsAt(r, 1.0, 1.9) - rmsAt(in, 1.0 - kLook / 48000.0, 1.9 - kLook / 48000.0);
    INFO("READ with the lane at +5 dB: %+.3f dB", g);
    CHECK(std::fabs(g - 5.0) < 0.01);
}

TEST(levelpilot_bypass_trim_clip) {
    const Buf in = vocal(2.0, {{0.0, 2.0, -9.0}});
    const Buf b = runFull(in, {{kBypass, 1.0}}, nullptr);
    CHECK(diffDb(in, b, kLook) < -200.0);
    const Buf t = runFull(in, {{kAutomation, kAutoRead}, {kOutTrim, -4.0}}, nullptr);
    CHECK(std::fabs(rmsAt(t, 1.0, 1.9) - rmsAt(in, 1.0, 1.9) + 4.0) < 0.01);
    LevelPilotEngine e;
    rack::Telemetry tel;
    runFull(in, {{kAutomation, kAutoRead}, {kOutTrim, 12.0}}, nullptr, &e);
    e.publish(tel);
    INFO("+12 trim on a -9 dBFS RMS stack: clip lamp %.0f, output peak %.1f dBFS", tel.get(kTClip), tel.get(kTOutPk));
    CHECK(tel.get(kTClip) > 0.5f);
    const Buf fine = runFull(in, {}, nullptr, &e);
    e.publish(tel);
    CHECK(tel.get(kTClip) < 0.5f);
    CHECK(allFinite(fine));
}
