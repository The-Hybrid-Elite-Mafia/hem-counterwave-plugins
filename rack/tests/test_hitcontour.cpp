// HEM HitContour - engine tests: neutral defaults / bypass, steady tones untouched, ATTACK boosts / cuts the start of a
// hit, SUSTAIN lengthens / shortens the tail, SENSITIVITY gate, SHAPE and DURATION, MIX / OUTPUT, GUARD clip / limit,
// overs counter, the scrolling screen, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HitContourEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::hitcontour;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<HitContourEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// decaying 200 Hz hits every 0.5 s: 0 dB start, 120 ms decay constant
Buf hits(double peakDb, double seconds = 2.0) {
    const int n = static_cast<int>(seconds * 48000.0);
    Buf b;
    b.ch.assign(2, std::vector<float>(static_cast<std::size_t>(n)));
    const double a = std::pow(10.0, peakDb / 20.0);
    for (int i = 0; i < n; ++i) {
        const int t = i % 24000;
        const double v = a * std::exp(-t / (0.12 * 48000.0)) * std::sin(2.0 * 3.14159265358979 * 200.0 * t / 48000.0);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(v);
    }
    return b;
}
// RMS (dB) of [from, to) seconds after each hit of the last two hits, output relative to input
double region(const Buf& x, const Buf& y, double from, double to) {
    double ex = 0.0, ey = 0.0;
    for (int h = 2; h < 4; ++h)
        for (int i = static_cast<int>((h * 0.5 + from) * 48000.0); i < static_cast<int>((h * 0.5 + to) * 48000.0); ++i) {
            ex += static_cast<double>(x.ch[0][static_cast<std::size_t>(i)]) * x.ch[0][static_cast<std::size_t>(i)];
            ey += static_cast<double>(y.ch[0][static_cast<std::size_t>(i)]) * y.ch[0][static_cast<std::size_t>(i)];
        }
    return 10.0 * std::log10((ey + 1e-30) / (ex + 1e-30));
}
} // namespace

TEST(hitcontour_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kAtkAmount, 80.0}, {kSusAmount, -50.0}, {kMix, 50.0}, {kOutput, 6.0}, {kGuard, kGuardLimit}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(hitcontour_steady_tone_untouched) {
    const Buf x = sine(1000.0, -12.0, 2.0);
    const double g = toneDb(run(info(), x, {{kAtkAmount, 100.0}, {kSusAmount, 100.0}}), 1000.0, 48000) - toneDb(x, 1000.0, 48000);
    INFO("a steady -12 dBFS tone with ATTACK and SUSTAIN +100: %+.3f dB (no hits, nothing to shape)", g);
    CHECK(std::fabs(g) < 0.1);
}

TEST(hitcontour_attack) {
    const Buf x = hits(-6.0, 2.5);
    const Buf up = run(info(), x, {{kAtkAmount, 100.0}, {kGuard, kGuardOff}}), dn = run(info(), x, {{kAtkAmount, -100.0}});
    const double upS = region(x, up, 0.0, 0.015), upT = region(x, up, 0.25, 0.45);
    const double dnS = region(x, dn, 0.0, 0.015), dnT = region(x, dn, 0.25, 0.45);
    INFO("ATTACK +100: first 15 ms %+.1f dB, tail %+.2f dB; ATTACK -100: first 15 ms %+.1f dB, tail %+.2f dB", upS, upT, dnS, dnT);
    CHECK(upS > 4.0 && std::fabs(upT) < 1.0);
    CHECK(dnS < -4.0 && std::fabs(dnT) < 1.0);
    // SHAPE: NEEDLE is thinner (less energy over the start) than BLUNT; DURATION 200 ms reaches further than 5 ms
    const double needle = region(x, run(info(), x, {{kAtkAmount, 100.0}, {kAtkShape, kNeedle}, {kGuard, kGuardOff}}), 0.0, 0.03);
    const double blunt = region(x, run(info(), x, {{kAtkAmount, 100.0}, {kAtkShape, kBlunt}, {kGuard, kGuardOff}}), 0.0, 0.03);
    const double shortD = region(x, run(info(), x, {{kAtkAmount, 100.0}, {kAtkDuration, 5.0}, {kGuard, kGuardOff}}), 0.03, 0.12);
    const double longD = region(x, run(info(), x, {{kAtkAmount, 100.0}, {kAtkDuration, 200.0}, {kGuard, kGuardOff}}), 0.03, 0.12);
    INFO("first 30 ms: NEEDLE %+.1f dB, BLUNT %+.1f dB; 30-120 ms: DURATION 5 ms %+.2f dB, 200 ms %+.1f dB", needle, blunt, shortD, longD);
    CHECK(blunt > needle + 1.5);
    CHECK(longD > shortD + 2.0);
}

TEST(hitcontour_sustain) {
    const Buf x = hits(-6.0, 2.5);
    const Buf up = run(info(), x, {{kSusAmount, 100.0}, {kGuard, kGuardOff}}), dn = run(info(), x, {{kSusAmount, -100.0}});
    const double upS = region(x, up, 0.0, 0.005), upT = region(x, up, 0.2, 0.45);
    const double dnT = region(x, dn, 0.2, 0.45);
    INFO("SUSTAIN +100: first 5 ms %+.2f dB, tail %+.1f dB; SUSTAIN -100: tail %+.1f dB", upS, upT, dnT);
    CHECK(std::fabs(upS) < 1.5);
    CHECK(upT > 4.0);
    CHECK(dnT < -4.0);
    // SHAPE NONLINEAR acts later (less early-tail change than LINEAR); a longer DURATION holds the tail more
    const double lin = region(x, up, 0.05, 0.12);
    const double nl = region(x, run(info(), x, {{kSusAmount, 100.0}, {kSusShape, kNonLinear}, {kGuard, kGuardOff}}), 0.05, 0.12);
    const double d30 = region(x, run(info(), x, {{kSusAmount, 100.0}, {kSusDuration, 30.0}, {kGuard, kGuardOff}}), 0.2, 0.45);
    const double d1000 = region(x, run(info(), x, {{kSusAmount, 100.0}, {kSusDuration, 1000.0}, {kGuard, kGuardOff}}), 0.2, 0.45);
    INFO("early tail 50-120 ms: LINEAR %+.1f dB, NONLINEAR %+.1f dB; late tail: DURATION 30 ms %+.1f dB, 1000 ms %+.1f dB", lin, nl, d30, d1000);
    CHECK(nl < lin - 1.0);
    CHECK(d1000 > d30 + 2.0);
}

TEST(hitcontour_sensitivity_gate) {
    // quiet hits at -50 dBFS: SENSITIVITY 0 (gate -30) leaves them alone, 100 (gate -80) shapes them
    const Buf x = hits(-50.0, 2.5);
    const double s0 = region(x, run(info(), x, {{kAtkAmount, 100.0}, {kAtkSens, 0.0}}), 0.0, 0.015);
    const double s100 = region(x, run(info(), x, {{kAtkAmount, 100.0}, {kAtkSens, 100.0}}), 0.0, 0.015);
    INFO("-50 dBFS hits, ATTACK +100: SENSITIVITY 0 %+.2f dB, 100 %+.1f dB", s0, s100);
    CHECK(std::fabs(s0) < 0.05);
    CHECK(s100 > 4.0);
}

TEST(hitcontour_mix_output) {
    const Buf x = hits(-12.0, 2.5);
    const double full = region(x, run(info(), x, {{kSusAmount, -100.0}}), 0.25, 0.45);
    const double half = region(x, run(info(), x, {{kSusAmount, -100.0}, {kMix, 50.0}}), 0.25, 0.45);
    const double o = region(x, run(info(), x, {{kOutput, -6.0}}), 0.0, 0.45);
    INFO("SUSTAIN -100 tail: MIX 100 %+.1f dB, MIX 50 %+.1f dB; OUTPUT -6 %+.2f dB", full, half, o);
    CHECK(half > full + 3.0 && half < -1.0);
    CHECK(std::fabs(o + 6.0) < 0.05);
}

TEST(hitcontour_guard) {
    const Buf x = hits(-1.0, 2.5);
    const Settings hot{{kAtkAmount, 100.0}};
    Settings off = hot, clip = hot, lim = hot;
    off.push_back({kGuard, kGuardOff});
    lim.push_back({kGuard, kGuardLimit});
    const double pOff = peakDb(run(info(), x, off)), pClip = peakDb(run(info(), x, clip)), pLim = peakDb(run(info(), x, lim));
    INFO("ATTACK +100 on -1 dBFS hits: peak GUARD OFF %.2f, CLIP %.2f, LIMIT %.2f dBFS", pOff, pClip, pLim);
    CHECK(pOff > 3.0);
    CHECK(pClip <= 0.0 && pClip > -1.0);
    CHECK(pLim <= -0.29 && pLim > -0.6);
    auto e = std::make_unique<HitContourEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kAtkAmount, 100.0);
    e->setParam(kGuard, kGuardLimit);
    e->prepare(48000.0, 256, 2);
    run(info(), x, {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    INFO("overs %d, biggest reduction %.1f dB", static_cast<int>(t.get(kTOvers)), t.get(kTMaxRed));
    CHECK(t.get(kTOvers) == 5.0f); // one per hit
    CHECK(t.get(kTMaxRed) > 3.0f);
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTOvers) < 0.5f && t.get(kTMaxRed) < 0.01f);
}

TEST(hitcontour_screen) {
    auto e = std::make_unique<HitContourEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kAtkAmount, 100.0);
    e->prepare(48000.0, 256, 2);
    run(info(), hits(-6.0, 2.0), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    float inMax = -200.0f, gMax = 0.0f;
    for (int k = 0; k < kHistN; ++k) {
        inMax = std::max(inMax, t.get(kTHistIn + k));
        gMax = std::max(gMax, t.get(kTHistGain + k));
    }
    INFO("screen: input peak %.1f dBFS, largest gain change %+.1f dB", inMax, gMax);
    CHECK(std::fabs(inMax + 6.0) < 1.0);
    CHECK(gMax > 6.0);
}

TEST(hitcontour_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) <= 0.0);
    }
}
