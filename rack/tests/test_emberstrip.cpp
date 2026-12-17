// HEM EmberStrip - engine tests: neutral defaults / bypass, polarity + HP, DRIVE adds harmonics without changing the
// level, the EQ bands, EXPAND / GATE on quiet parts, COMPRESS reduction + makeup, SIGNAL PATH order, VU calibration,
// clip lamp, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EmberStripEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::emberstrip;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<EmberStripEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, double db, const Settings& s) {
    const Buf x = sine(f, db, 1.0);
    return toneDb(run(info(), x, s), f, 24000) - toneDb(x, f, 24000);
}
} // namespace

TEST(emberstrip_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kDrive, 80.0}, {kCompress, 80.0}, {kExpand, 50.0}, {kBass, 6.0}, {kOutput, 6.0}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(emberstrip_polarity_hp) {
    const Buf x = sine(1000.0, -12.0, 0.5);
    const Buf y = run(info(), x, {{kPolarity, 1.0}});
    double maxSum = 0.0;
    for (std::size_t i = 0; i < x.ch[0].size(); ++i) maxSum = std::max(maxSum, static_cast<double>(std::fabs(x.ch[0][i] + y.ch[0][i])));
    INFO("POLARITY: input + output peaks at %.2e (exact flip = 0)", maxSum);
    CHECK(maxSum < 1e-6);
    const double h60 = gainAt(30.0, -12.0, {{kHp, kHp60}}), h110 = gainAt(30.0, -12.0, {{kHp, kHp110}}), pass = gainAt(1000.0, -12.0, {{kHp, kHp110}});
    INFO("HP at 30 Hz: 60 Hz %+.1f dB, 110 Hz %+.1f dB; 1 kHz %+.2f dB", h60, h110, pass);
    CHECK(h60 < -10.0 && h110 < h60 - 8.0);
    CHECK(std::fabs(pass) < 0.1);
}

TEST(emberstrip_drive) {
    const Buf x = sine(200.0, -12.0, 1.0);
    const Buf y = run(info(), x, {{kDrive, 80.0}});
    const double fund = toneDb(y, 200.0, 24000) + 12.0, h3 = toneDb(y, 600.0, 24000) - toneDb(y, 200.0, 24000);
    const double h3clean = toneDb(run(info(), x, {}), 600.0, 24000);
    INFO("DRIVE 80 on a -12 dBFS 200 Hz tone: fundamental %+.2f dB, 3rd harmonic %.1f dB under it (clean: %.1f dBFS)", fund, h3, h3clean);
    CHECK(std::fabs(fund) < 1.5);
    CHECK(h3 > -40.0);
    CHECK(h3clean < -120.0);
    // SENSITIVITY pushes harder into the same drive: more harmonics
    const Buf ys = run(info(), x, {{kDrive, 80.0}, {kSensitivity, 9.0}});
    CHECK(toneDb(ys, 600.0, 24000) - toneDb(ys, 200.0, 24000) > h3 + 4.0);
}

TEST(emberstrip_eq) {
    const double bass = gainAt(50.0, -18.0, {{kBass, 6.0}}), bell = gainAt(100.0, -18.0, {{kBass, 6.0}, {kBassShape, kBell}});
    const double mid = gainAt(2000.0, -18.0, {{kMidGain, -6.0}, {kMidFreq, 2000.0}}), high = gainAt(15000.0, -18.0, {{kHigh, 6.0}});
    const double bellAbove = gainAt(1000.0, -18.0, {{kBass, 6.0}, {kBassShape, kBell}});
    INFO("BASS shelf +6 at 50 Hz %+.2f; BASS bell +6 at 100 Hz %+.2f (1 kHz %+.2f); MID -6 at 2 kHz %+.2f; HIGH +6 at 15 kHz %+.2f", bass, bell,
         bellAbove, mid, high);
    CHECK(std::fabs(bass - 6.0) < 0.6);
    CHECK(std::fabs(bell - 6.0) < 0.3 && std::fabs(bellAbove) < 0.5);
    CHECK(std::fabs(mid + 6.0) < 0.3);
    CHECK(std::fabs(high - 6.0) < 0.8);
}

TEST(emberstrip_expand_gate) {
    // a loud part then a quiet part: EXPAND turns the quiet part down, GATE closes it, the loud part stays
    Buf x = sine(1000.0, -12.0, 3.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 48000; i < 144000; ++i) x.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] *= 0.01f; // -52 dBFS
    const auto quiet = [&](const Settings& s) {
        const Buf y = run(info(), x, s);
        return std::make_pair(toneDb(y, 1000.0, 12000, 36000) + 12.0, toneDb(y, 1000.0, 120000, 144000) + 52.0);
    };
    const auto ex = quiet({{kExpand, 100.0}}), gt = quiet({{kExpand, 100.0}, {kExpMode, kGate}}), lo = quiet({{kExpand, 20.0}});
    INFO("loud / quiet part: EXPAND 100 %+.2f / %+.1f dB (thr -30), GATE %+.2f / %+.1f dB, EXPAND 20 (thr -66) %+.2f / %+.2f dB", ex.first,
         ex.second, gt.first, gt.second, lo.first, lo.second);
    CHECK(std::fabs(ex.first) < 0.1 && std::fabs(ex.second + 20.0) < 1.0);
    CHECK(gt.second < -60.0);
    CHECK(std::fabs(lo.second) < 0.1);
}

TEST(emberstrip_compress) {
    const double g = gainAt(1000.0, -6.0, {{kCompress, 100.0}});
    auto e = std::make_unique<EmberStripEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kCompress, 100.0);
    e->prepare(48000.0, 256, 2);
    const double quiet = gainAt(1000.0, -50.0, {{kCompress, 100.0}});
    const double aggr = gainAt(1000.0, -6.0, {{kCompress, 100.0}, {kAggressive, 1.0}});
    INFO("COMPRESS 100 (thr %.0f): a -6 dBFS tone %+.2f dB, a -50 dBFS tone %+.2f dB (makeup only); AGGRESSIVE %+.2f dB", e->compThreshold(), g, quiet,
         aggr);
    CHECK(g < -4.0);
    CHECK(quiet > 3.0); // the quiet one only gets the makeup
    CHECK(aggr < g - 1.5);
}

TEST(emberstrip_order) {
    // DRIVE + a big bass boost: EQ > DYNAMICS compresses the boosted bass, DYNAMICS > EQ boosts after the compressor
    const Settings s{{kBass, 12.0}, {kCompress, 80.0}};
    Settings d = s;
    d.push_back({kOrder, kDynFirst});
    const double eqFirst = gainAt(50.0, -12.0, s), dynFirst = gainAt(50.0, -12.0, d);
    INFO("50 Hz with BASS +12 and COMPRESS 80: EQ > DYN %+.2f dB, DYN > EQ %+.2f dB", eqFirst, dynFirst);
    CHECK(dynFirst > eqFirst + 3.0);
}

TEST(emberstrip_vu_clip) {
    auto e = std::make_unique<EmberStripEngine>();
    rack::applyDefaults(info(), *e);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -18.0, 2.0), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    const float vu = t.get(kTVu);
    e->setParam(kCalibration, -12.0);
    e->publish(t);
    const float vu12 = t.get(kTVu);
    INFO("a -18 dBFS sine: VU %.2f (CALIBRATION -18), %.2f (CALIBRATION -12)", vu, vu12);
    CHECK(std::fabs(vu) < 0.1);
    CHECK(std::fabs(vu12 + 6.0) < 0.1);
    CHECK(t.get(kTClip) < 0.5f);
    run(info(), sine(1000.0, -3.0, 0.2), {{kOutput, 6.0}}, 256, e.get());
    e->setParam(kOutput, 6.0);
    run(info(), sine(1000.0, -3.0, 0.2), {}, 256, e.get());
    e->publish(t);
    CHECK(t.get(kTClip) > 0.5f);
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTClip) < 0.5f);
}

TEST(emberstrip_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
