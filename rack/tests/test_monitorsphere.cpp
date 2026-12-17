// HEM MonitorSphere - engine tests: bypass exact, a centre source reaches both ears equally, a side speaker reaches the
// near ear first and louder (Woodworth delay, head shadow), ROTATION / tracking move the image, head size scales the
// delay, systems fold missing speakers, solo / mute, format decoding, headphone correction / EQ ONLY / SOLO, output
// gains, scenes and user head presets, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MonitorSphereEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::monitorsphere;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<MonitorSphereEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// an impulse in L only (or both): returns arrival sample and peak per ear
struct Ear {
    int at[2];
    double pk[2];
};
Ear impulse(const Settings& s, bool both = false, bool leftOnly = true) {
    Buf x = silence(0.2);
    x.ch[0][1000] = 0.5f;
    if (both) x.ch[1][1000] = 0.5f;
    else if (!leftOnly) { x.ch[0][1000] = 0.0f; x.ch[1][1000] = 0.5f; }
    const Buf y = run(info(), x, s);
    Ear e{};
    for (int c = 0; c < 2; ++c) {
        int best = 0;
        double bv = 0.0;
        for (int i = 0; i < y.frames(); ++i)
            if (std::fabs(y.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]) > bv) { bv = std::fabs(y.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]); best = i; }
        e.at[c] = best - 1000;
        e.pk[c] = bv;
    }
    return e;
}
double earDb(const Buf& y, double f, int ch) { return toneDb(y, f, 24000, -1, ch); }
} // namespace

TEST(monitorsphere_bypass_and_level) {
    const Buf s = song();
    const Buf y = run(info(), s, {{kAmbience, 60.0}, {kRotation, 90.0}, {kBypass, 1.0}});
    INFO("MASTER BYPASS %.1f dB", diffDb(s, y, 0));
    CHECK(diffDb(s, y, 0) < -200.0);
    // a centred (mono) low tone comes out at the same level in both ears, near unity
    const Buf x = sine(100.0, -12.0, 1.0);
    const Buf o = run(info(), x, {});
    INFO("mono 100 Hz on L+R speakers: L %.2f R %.2f dBFS", earDb(o, 100.0, 0), earDb(o, 100.0, 1));
    CHECK(std::fabs(earDb(o, 100.0, 0) - earDb(o, 100.0, 1)) < 0.01);
    CHECK(std::fabs(earDb(o, 100.0, 0) + 12.0) < 1.0);
    CHECK(peakDb(run(info(), s, {})) < 0.0);
}

TEST(monitorsphere_itd_ild) {
    // the L speaker (30 deg left): the left ear hears it first and louder
    const Ear e = impulse({{kSystem, kSys20}});
    const double a = 0.5 * (57.0 / (2.0 * std::numbers::pi) + 28.0 / std::numbers::pi) * 0.01;
    const double th = std::numbers::pi / 2 + 30.0 * std::numbers::pi / 180.0; // right ear angle to the source
    const double expect = a / 343.0 * (1.0 + th - std::numbers::pi / 2) * 48000.0 - a / 343.0 * (1.0 - std::cos(std::numbers::pi / 2 - 30.0 * std::numbers::pi / 180.0)) * 48000.0;
    INFO("L speaker impulse: left ear at %d, right ear at %d samples (difference expected %.1f); peaks %.3f / %.3f", e.at[0], e.at[1], expect, e.pk[0],
         e.pk[1]);
    CHECK(e.at[0] < e.at[1]);
    CHECK(std::fabs((e.at[1] - e.at[0]) - expect) < 2.5);
    CHECK(e.pk[0] > e.pk[1] * 1.3);
    // high tones are shadowed more than low ones at the far ear
    Buf hi = sine(6000.0, -12.0, 1.0), lo = sine(200.0, -12.0, 1.0);
    for (auto& v : hi.ch[1]) v = 0.0f;
    for (auto& v : lo.ch[1]) v = 0.0f;
    const Buf yh = run(info(), hi, {{kSystem, kSys20}}), yl = run(info(), lo, {{kSystem, kSys20}});
    const double ildHi = earDb(yh, 6000.0, 0) - earDb(yh, 6000.0, 1), ildLo = earDb(yl, 200.0, 0) - earDb(yl, 200.0, 1);
    INFO("ILD of the L speaker: 200 Hz %.1f dB, 6 kHz %.1f dB", ildLo, ildHi);
    CHECK(ildHi > ildLo + 3.0);
}

TEST(monitorsphere_rotation_head) {
    // ROTATION 30 (turned to face the L speaker): both ears equal; -60: L speaker now hard left
    const Ear face = impulse({{kSystem, kSys20}, {kRotation, 30.0}});
    const Ear away = impulse({{kSystem, kSys20}, {kRotation, -60.0}});
    INFO("facing L: arrivals %d / %d; turned away: %d / %d", face.at[0], face.at[1], away.at[0], away.at[1]);
    CHECK(face.at[0] == face.at[1] && std::fabs(face.pk[0] - face.pk[1]) < 1e-3);
    CHECK(away.at[1] - away.at[0] > 20);
    // a bigger head = a longer delay between the ears
    const Ear small = impulse({{kSystem, kSys20}, {kRotation, -60.0}, {kHeadSize, 50.0}, {kEarToEar, 20.0}});
    const Ear big = impulse({{kSystem, kSys20}, {kRotation, -60.0}, {kHeadSize, 65.0}, {kEarToEar, 40.0}});
    INFO("hard-left source: small head %d samples, big head %d samples", small.at[1] - small.at[0], big.at[1] - big.at[0]);
    CHECK(big.at[1] - big.at[0] > small.at[1] - small.at[0] + 8);
}

TEST(monitorsphere_tracking) {
    // host automation: TRACK YAW 30 turns the head like ROTATION 30
    auto e = std::make_unique<MonitorSphereEngine>();
    rack::applyDefaults(info(), *e);
    for (auto [k, v] : Settings{{kSystem, kSys20}, {kTracking, 1.0}, {kDevice, kDevHost}, {kTrackYaw, 30.0}}) e->setParam(k, v);
    e->prepare(48000.0, 256, 2);
    run(info(), silence(0.5), {}, 256, e.get());
    INFO("TRACK YAW 30 by automation: yaw %.2f", e->yaw());
    CHECK(std::fabs(e->yaw() - 30.0) < 0.1);
    // LOCK Y holds it
    e->setParam(kLockY, 1.0);
    run(info(), silence(0.5), {}, 256, e.get());
    CHECK(std::fabs(e->yaw()) < 0.1);
    e->setParam(kLockY, 0.0);
    // MIDI CC 16 (yaw) 0.75 = +90; CENTER CALIBRATE makes that straight ahead
    e->setParam(kDevice, kDevCc16);
    e->midiCC(16, 0.75);
    run(info(), silence(0.5), {}, 256, e.get());
    INFO("CC16 0.75: yaw %.2f", e->yaw());
    CHECK(std::fabs(e->yaw() - 90.0) < 0.5);
    int idx = -1;
    double v = 0.0;
    bool sawYaw = false;
    while (e->outputParam(idx, v)) sawYaw = sawYaw || (idx == kTrackYaw && std::fabs(v - 90.0) < 1e-9);
    CHECK(sawYaw);
    e->action(3);
    run(info(), silence(0.5), {}, 256, e.get());
    while (e->outputParam(idx, v)) {}
    INFO("after CENTER CALIBRATE: center yaw %.1f, yaw %.2f", e->paramValue(kCenterYaw), e->yaw());
    CHECK(std::fabs(e->paramValue(kCenterYaw) - 90.0) < 1e-9);
    CHECK(std::fabs(e->yaw()) < 0.5);
    // RATE: a slow rate is still on its way after 50 ms
    auto s = std::make_unique<MonitorSphereEngine>();
    rack::applyDefaults(info(), *s);
    for (auto [k, val] : Settings{{kTracking, 1.0}, {kDevice, kDevHost}, {kRate, 500.0}}) s->setParam(k, val);
    s->prepare(48000.0, 256, 2);
    run(info(), silence(0.1), {}, 256, s.get());
    s->setParam(kTrackYaw, 60.0);
    run(info(), silence(0.05), {}, 256, s.get());
    INFO("RATE 500 ms: 50 ms after a 60 deg turn yaw is %.1f", s->yaw());
    CHECK(s->yaw() > 2.0 && s->yaw() < 15.0);
}

TEST(monitorsphere_systems_solo_mute) {
    // SURROUND upmix: a pure side signal goes to the surrounds (heard) on 7.1; MUTE all surrounds and it mostly goes
    Buf s = sine(1000.0, -12.0, 1.0);
    for (auto& v : s.ch[1]) v = -v;
    const Buf y71 = run(info(), s, {{kFormat, kFmtSurround}});
    Settings mute{{kFormat, kFmtSurround}};
    for (int k : {kL, kR, kLs, kRs, kLr, kRr}) mute.push_back({kMute0 + k, 1.0});
    const Buf ym = run(info(), s, mute);
    INFO("side tone, SURROUND upmix: 7.1 L ear %.1f dBFS; everything muted but C/LFE: %.1f dBFS", earDb(y71, 1000.0, 0), earDb(ym, 1000.0, 0));
    CHECK(earDb(y71, 1000.0, 0) > -30.0);
    CHECK(earDb(ym, 1000.0, 0) < -80.0);
    // SOLO C on a MONO input passes, SOLO L silences the centre
    const Buf m = sine(1000.0, -12.0, 1.0);
    const double c = earDb(run(info(), m, {{kFormat, kFmtMono}, {kSolo0 + kC, 1.0}}), 1000.0, 0);
    const double l = earDb(run(info(), m, {{kFormat, kFmtMono}, {kSolo0 + kL, 1.0}}), 1000.0, 0);
    // 2.0: the centre folds into L / R
    // (at 200 Hz: higher up the two speakers' paths to one ear comb, as a real phantom centre does)
    const double c20 = earDb(run(info(), sine(200.0, -12.0, 1.0), {{kFormat, kFmtMono}, {kSystem, kSys20}}), 200.0, 0);
    INFO("MONO: SOLO C %.1f, SOLO L %.1f dBFS; on 2.0 (folded) %.1f dBFS", c, l, c20);
    CHECK(std::fabs(c + 12.0) < 1.5 && l < -100.0 && std::fabs(c20 + 12.0) < 1.0);
    // level trim
    const double c6 = earDb(run(info(), m, {{kFormat, kFmtMono}, {kLevel0 + kC, -6.0}}), 1000.0, 0);
    const double ct = earDb(run(info(), m, {{kFormat, kFmtMono}, {kCenterTrim, -6.0}}), 1000.0, 0);
    CHECK(std::fabs(c6 - (c - 6.0)) < 0.05 && std::fabs(ct - (c - 6.0)) < 0.05);
}

TEST(monitorsphere_ambix) {
    // AMBIX: W only (left channel) -> all speakers equal -> centred image; W + Y -> pulled left
    Buf w = sine(500.0, -12.0, 1.0);
    for (auto& v : w.ch[1]) v = 0.0f;
    Buf wy = sine(500.0, -12.0, 1.0);
    const Buf yw = run(info(), w, {{kFormat, kFmtAmbix}}), ywy = run(info(), wy, {{kFormat, kFmtAmbix}});
    const double dW = earDb(yw, 500.0, 0) - earDb(yw, 500.0, 1), dWy = earDb(ywy, 500.0, 0) - earDb(ywy, 500.0, 1);
    INFO("AMBIX: W only L-R ear difference %.2f dB, W + Y %.2f dB", dW, dWy);
    CHECK(std::fabs(dW) < 0.3);
    CHECK(dWy > 1.5);
}

TEST(monitorsphere_correction) {
    const Buf x = sine(120.0, -12.0, 1.0);
    const double base = earDb(run(info(), x, {{kHpProfile, kHpClosed}}), 120.0, 0);
    const double cor = earDb(run(info(), x, {{kHpProfile, kHpClosed}, {kCorrection, 1.0}}), 120.0, 0);
    const double eqo = earDb(run(info(), x, {{kHpProfile, kHpClosed}, {kEqOnly, 1.0}}), 120.0, 0);
    const double solo = earDb(run(info(), x, {{kHpProfile, kHpClosed}, {kCorrection, 1.0}, {kCorrSolo, 1.0}}), 120.0, 0);
    INFO("120 Hz, CLOSED-BACK: plain %.2f, CORRECTION %.2f, EQ ONLY %.2f (input -12 -2 = -14), SOLO %.1f dBFS", base, cor, eqo, solo);
    CHECK(std::fabs(cor - base + 2.0) < 0.1);
    CHECK(std::fabs(eqo + 14.0) < 0.1);
    CHECK(solo < base - 6.0);
    const double g = earDb(run(info(), x, {{kOutL, -6.0}}), 120.0, 0) - earDb(run(info(), x, {}), 120.0, 0);
    CHECK(std::fabs(g + 6.0) < 0.02);
    const Buf amb = run(info(), sine(1000.0, -12.0, 1.0), {{kAmbience, 100.0}});
    CHECK(diffDb(run(info(), sine(1000.0, -12.0, 1.0), {}), amb, 0) > -30.0);
}

TEST(monitorsphere_scenes_slots) {
    auto e = std::make_unique<MonitorSphereEngine>();
    rack::applyDefaults(info(), *e);
    e->prepare(48000.0, 256, 2);
    run(info(), silence(0.05), {}, 256, e.get());
    int idx = -1;
    double v = 0.0;
    const auto drain = [&] { while (e->outputParam(idx, v)) {} };
    // scene A: rotation 45; switch to B (empty: keeps the current), set rotation -20, back to A -> 45 again
    e->setParam(kRotation, 45.0);
    e->setParam(kScene, 1.0);
    run(info(), silence(0.02), {}, 256, e.get());
    drain();
    CHECK(e->paramValue(kSceneUsed) > 0.5 && std::fabs(e->paramValue(kSceneData + 2) - 45.0) < 1e-9);
    e->setParam(kRotation, -20.0);
    e->setParam(kScene, 0.0);
    run(info(), silence(0.02), {}, 256, e.get());
    drain();
    INFO("back on scene A: rotation %.1f (B stored %.1f)", e->paramValue(kRotation), e->paramValue(kSceneData + kSceneVals + 2));
    CHECK(std::fabs(e->paramValue(kRotation) - 45.0) < 1e-9);
    CHECK(std::fabs(e->paramValue(kSceneData + kSceneVals + 2) + 20.0) < 1e-9);
    // user head preset: SAVE slot 1, change, pick slot 2 then 1 again -> restored; DELETE empties it
    e->setParam(kHeadSize, 61.0);
    e->action(4);
    run(info(), silence(0.02), {}, 256, e.get());
    drain();
    e->setParam(kHeadSize, 52.0);
    e->setParam(kUserSlot, 1.0);
    run(info(), silence(0.02), {}, 256, e.get());
    e->setParam(kUserSlot, 0.0);
    run(info(), silence(0.02), {}, 256, e.get());
    drain();
    CHECK(std::fabs(e->paramValue(kHeadSize) - 61.0) < 1e-9);
    e->action(5);
    run(info(), silence(0.02), {}, 256, e.get());
    drain();
    CHECK(e->paramValue(kSlotUsed) < 0.5);
    // loading a project (hidden storage arriving with the scene) does not overwrite anything
    e->setParam(kSceneData + 2, 10.0);
    e->setParam(kScene, 2.0);
    run(info(), silence(0.02), {}, 256, e.get());
    CHECK(!e->outputParam(idx, v));
}

TEST(monitorsphere_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
