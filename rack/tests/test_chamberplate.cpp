// HEM ChamberPlate - engine tests: neutral defaults / bypass / sleeping stages, wet levels, tape echo times + feedback,
// tempo SYNC, chamber room size + TIME MULTIPLIER, mic position, plate DAMPER + PREDELAY, ANALOG NOISE, LINK moves,
// presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChamberPlateEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <cmath>

using namespace hem;
using namespace hem::chamberplate;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ChamberPlateEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf impulse(double seconds) {
    Buf b = silence(seconds);
    b.ch[0][2400] = b.ch[1][2400] = 0.5f;
    return b;
}
// energy (dB) of the output between two times (s)
double energyDb(const Buf& b, double t0, double t1, int ch = -1) {
    double e = 0.0;
    for (int c = 0; c < b.channels(); ++c) {
        if (ch >= 0 && c != ch) continue;
        for (int i = static_cast<int>(t0 * 48000); i < std::min(b.frames(), static_cast<int>(t1 * 48000)); ++i)
            e += static_cast<double>(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]) * b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
    }
    return 10.0 * std::log10(e + 1e-30);
}
// first sample (after `from`) whose level passes `thr` on a channel
int firstOver(const Buf& b, int ch, int from, double thr) {
    for (int i = from; i < b.frames(); ++i)
        if (std::fabs(b.ch[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i)]) > thr) return i;
    return -1;
}
const Settings kChamberOnly = {{kChWetDry, 100.0}, {kTapeOn, 0.0}};
const Settings kTapeOnly = {{kChWetDry, 100.0}, {kChamberOn, 0.0}};
const Settings kPlateOnly = {{kPlWetDry, 100.0}};
Settings with(Settings s, const Settings& more) {
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
} // namespace

TEST(chamberplate_defaults_bypass_and_sleep) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kChWetDry, 60.0}, {kPlWetDry, 60.0}, {kFeedback, 8.0}, {kNoise, 10.0}, {kChOutput, 6.0}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
    auto e = info().makeEngine();
    rack::applyDefaults(info(), *e);
    e->prepare(48000.0, 256, 2);
    run(info(), s, {}, 256, e.get());
    auto* cp = static_cast<ChamberPlateEngine*>(e.get());
    CHECK(!cp->chamberRunning() && !cp->plateRunning()); // both WET / DRY 0: no DSP runs
}

TEST(chamberplate_wet_levels) {
    const Buf x = noise(-20.0, 3.0);
    const double in = rmsDb(x, 96000, 144000);
    const double ch = rmsDb(run(info(), x, kChamberOnly), 96000, 144000), pl = rmsDb(run(info(), x, kPlateOnly), 96000, 144000);
    const double tp = rmsDb(run(info(), x, kTapeOnly), 96000, 144000);
    INFO("steady noise at %.1f dB RMS: chamber wet %.1f, plate wet %.1f, tape echo %.1f dB RMS", in, ch, pl, tp);
    CHECK(std::fabs(ch - in) < 4.0);
    CHECK(std::fabs(pl - in) < 4.0);
    CHECK(std::fabs(tp - in) < 0.5);
}

TEST(chamberplate_tape_times_and_feedback) {
    const Buf x = impulse(1.5);
    const Buf y = run(info(), x, kTapeOnly);
    const int l = firstOver(y, 0, 0, 0.1) - 2400, r = firstOver(y, 1, 0, 0.1) - 2400;
    const double rep = energyDb(y, 0.30, 1.2, 0);
    const Buf yf = run(info(), x, with(kTapeOnly, {{kFeedback, 6.0}}));
    const double repF = energyDb(yf, 0.30, 1.2, 0);
    INFO("echo LEFT %d samples (5760 = 120 ms), RIGHT %d (10560 = 220 ms); energy after the first echo: FEEDBACK 0 %.1f, 6 %.1f dB", l, r,
         rep, repF);
    CHECK(std::abs(l - 5760) <= 2);
    CHECK(std::abs(r - 10560) <= 2);
    CHECK(rep < -200.0);
    CHECK(repF > -30.0);
    // stays bounded at FEEDBACK 10 with DRIVE
    const Buf yb = run(info(), noise(-6.0, 3.0), with(kTapeOnly, {{kFeedback, 10.0}, {kTapeDrive, 10.0}}));
    CHECK(allFinite(yb) && peakDb(yb) < 18.0);
}

TEST(chamberplate_sync) {
    CHECK(std::fabs(ChamberPlateEngine::snapToNote(120.0, 120.0) - 125.0) < 1e-9);       // 1/16 at 120 BPM
    CHECK(std::fabs(ChamberPlateEngine::snapToNote(480.0, 120.0) - 500.0) < 1e-9);       // 1/4
    CHECK(std::fabs(ChamberPlateEngine::snapToNote(220.0, 90.0) - 666.67 / 3.0) < 0.01); // 1/8 triplet at 90
    auto e = std::make_unique<ChamberPlateEngine>();
    rack::applyDefaults(info(), *e);
    for (const auto& [i, v] : with(kTapeOnly, {{kTapeSync, 1.0}})) e->setParam(i, v);
    e->setHostTempo(100.0);
    e->prepare(48000.0, 256, 2);
    const Buf y = run(info(), impulse(1.0), {}, 256, e.get());
    const int l = firstOver(y, 0, 0, 0.1) - 2400;
    INFO("SYNC at 100 BPM: LEFT 120 ms -> %.1f ms (nearest note: 3/16 beat = 112.5), echo at %d samples", e->tapeMs(0), l);
    CHECK(std::fabs(e->tapeMs(0) - 112.5) < 1e-9);
    CHECK(std::abs(l - 5400) <= 2);
}

TEST(chamberplate_room_and_time) {
    const Buf x = impulse(5.0);
    const auto tail = [&](const Settings& s) { return energyDb(run(info(), x, with(kChamberOnly, s)), 0.8, 2.0) - energyDb(run(info(), x, with(kChamberOnly, s)), 0.05, 0.4); };
    const double a = tail({{kRoom, kRoomA}}), c = tail({{kRoom, kRoomC}}), c2 = tail({{kRoom, kRoomC}, {kTimeMult, 2.0}});
    INFO("tail energy 0.8-2 s vs early 0.05-0.4 s: ROOM A %.1f, ROOM C %.1f, ROOM C x2 %.1f dB", a, c, c2);
    CHECK(c > a + 6.0);
    CHECK(c2 > c + 3.0);
    // mic position: NEAR hears more of the first moments than FAR
    const auto early = [&](int pos) {
        const Buf y = run(info(), x, with(kChamberOnly, {{kMicPos, pos}}));
        return energyDb(y, 0.05, 0.08) - energyDb(y, 0.3, 1.0);
    };
    const double near = early(kNear), far = early(kFar);
    INFO("first 30 ms vs 0.3-1 s: NEAR %.1f, FAR %.1f dB", near, far);
    CHECK(near > far + 3.0);
}

TEST(chamberplate_plate_damper_predelay) {
    const Buf x = impulse(5.0);
    const auto tail = [&](double damper) {
        const Buf y = run(info(), x, with(kPlateOnly, {{kDamper, damper}}));
        return energyDb(y, 1.0, 2.5) - energyDb(y, 0.05, 0.4);
    };
    const double d0 = tail(0.0), d5 = tail(5.0), d10 = tail(10.0);
    const Buf yp = run(info(), x, with(kPlateOnly, {{kPredelay, 50.0}}));
    const int on = firstOver(yp, 0, 0, 1e-4) - 2400;
    INFO("plate tail vs early: DAMPER 0 %.1f, 5 %.1f, 10 %.1f dB; PREDELAY 50 ms: first sound after %d samples (>= 2400)", d0, d5, d10, on);
    CHECK(d0 > d5 + 4.0);
    CHECK(d5 > d10 + 4.0);
    CHECK(on >= 2400 && on < 2400 + 1200);
}

TEST(chamberplate_noise) {
    const Buf x = silence(2.0);
    const double n0 = peakDb(run(info(), x, kPlateOnly)), n10 = rmsDb(run(info(), x, with(kPlateOnly, {{kNoise, 10.0}})), 48000);
    const double n5 = rmsDb(run(info(), x, with(kPlateOnly, {{kNoise, 5.0}})), 48000);
    INFO("silence in, plate wet: NOISE 0 peak %.1f dB, NOISE 5 %.1f dB RMS, NOISE 10 %.1f dB RMS", n0, n5, n10);
    CHECK(n0 < -200.0);
    CHECK(n10 > -55.0 && n10 < -40.0);
    CHECK(std::fabs((n10 - n5) - 23.0) < 2.0);
}

TEST(chamberplate_links) {
    std::vector<double> v(kNumParams);
    const auto ps = params();
    for (int i = 0; i < kNumParams; ++i) v[static_cast<std::size_t>(i)] = ps[static_cast<std::size_t>(i)].def;
    CHECK(linkedMoves(v, kTapeL, 100.0).empty());
    v[kTapeLink] = 1.0;
    const auto m = linkedMoves(v, kTapeLink, 0.0);
    CHECK(m.size() == 1 && m[0].first == kTapeR && std::fabs(m[0].second - 120.0) < 1e-9);
    v[kPlOutLink] = 1.0;
    v[kPlOutL] = -6.0;
    v[kPlOutR] = 2.0;
    const auto o = linkedMoves(v, kPlOutL, 0.0);
    INFO("OUTPUT LINK: L 0 -> -6 moves R 2 -> %.1f", o.empty() ? 99.0 : o[0].second);
    CHECK(o.size() == 1 && o[0].first == kPlOutR && std::fabs(o[0].second + 4.0) < 1e-9);
    CHECK(linkedMoves(v, kPlInL, 0.0).empty()); // INPUT LINK off
}

TEST(chamberplate_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
