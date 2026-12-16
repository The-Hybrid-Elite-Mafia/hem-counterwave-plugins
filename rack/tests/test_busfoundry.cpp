// HEM BusFoundry - engine tests: neutral defaults / bypass, the static curve (ratios, INF, knees), FEEDBACK settles on
// the same curve, attack / release / VAR, detector weight, stereo link + link filter, auto makeup, COMP IN, ANALOG,
// the external side-chain, the clip lamp, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BusFoundryEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::busfoundry;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<BusFoundryEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Settings with(Settings s, const Settings& more) {
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
// hard knee, feed-forward, peak detector, manual makeup: the textbook curve
const Settings kPlain = {{kKnee, kHard}, {kTopology, kFeedforward}, {kWeight, kStrong}, {kAutoMakeup, kManual}};
double gainAt(const Settings& s, double inDb, double f = 1000.0) {
    const Buf o = run(info(), sine(f, inDb, 1.0), s);
    return toneDb(o, f, 24000) - inDb;
}
std::unique_ptr<BusFoundryEngine> prepared(const Settings& s) {
    auto e = std::make_unique<BusFoundryEngine>();
    rack::applyDefaults(info(), *e);
    for (const auto& [i, v] : s) e->setParam(i, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
// runs with a side-chain buffer
Buf runSide(BusFoundryEngine& e, const Buf& in, const Buf& key) {
    Buf out = in;
    for (int s = 0; s < in.frames(); s += 256) {
        const int m = std::min(256, in.frames() - s);
        const float* ip[2] = {in.ch[0].data() + s, in.ch[1].data() + s};
        const float* kp[2] = {key.ch[0].data() + s, key.ch[1].data() + s};
        float* op[2] = {out.ch[0].data() + s, out.ch[1].data() + s};
        e.process(ip, op, 2, m, kp, 2);
    }
    return out;
}
} // namespace

TEST(busfoundry_defaults_and_bypass) {
    const Buf t = sine(1000.0, -12.0, 0.5);
    INFO("defaults on a -12 dB tone: difference %.1f dB", diffDb(t, run(info(), t, {}), 0));
    CHECK(diffDb(t, run(info(), t, {}), 0) < -200.0);
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf b = run(info(), s, {{kThreshold, -40.0}, {kRatio, 6}, {kMakeup, 12.0}, {kAnalog, 1.0}, {kBypass, 1.0}});
    INFO("song peak %.2f dBFS: defaults difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", peakDb(s), diffDb(s, o, 0), diffDb(s, b, 0));
    CHECK(diffDb(s, o, 0) < -40.0);
    CHECK(diffDb(s, b, 0) < -200.0);
}

TEST(busfoundry_static_curve) {
    const double r4 = gainAt(with(kPlain, {{kThreshold, -30.0}}), -10.0);
    const double r2 = gainAt(with(kPlain, {{kThreshold, -30.0}, {kRatio, 1}}), -10.0);
    const double inf = gainAt(with(kPlain, {{kThreshold, -30.0}, {kRatio, 6}}), -10.0);
    INFO("20 dB over: ratio 4 %+.2f (-15), 2 %+.2f (-10), INF %+.2f (-20) dB", r4, r2, inf);
    CHECK(std::fabs(r4 + 15.0) < 0.3);
    CHECK(std::fabs(r2 + 10.0) < 0.3);
    CHECK(std::fabs(inf + 20.0) < 0.3);
    // KNEE 1 dB over the threshold: HARD 0.75 dB, MEDIUM (6) 1.0 dB, SOFT (12) 1.53 dB
    const double h = gainAt(with(kPlain, {{kThreshold, -11.0}}), -10.0);
    const double m = gainAt(with(kPlain, {{kThreshold, -11.0}, {kKnee, kMedium}}), -10.0);
    const double so = gainAt(with(kPlain, {{kThreshold, -11.0}, {kKnee, kSoft}}), -10.0);
    INFO("1 dB over: HARD %+.2f, MEDIUM %+.2f, SOFT %+.2f dB", h, m, so);
    CHECK(std::fabs(h + 0.75) < 0.1);
    CHECK(std::fabs(m + 1.0) < 0.15);
    CHECK(std::fabs(so + 1.53) < 0.15);
    // FEEDBACK settles on the same curve
    const double fb = gainAt({{kKnee, kHard}, {kTopology, kFeedback}, {kWeight, kStrong}, {kAutoMakeup, kManual}, {kThreshold, -30.0}}, -10.0);
    INFO("FEEDBACK ratio 4, 20 dB over: %+.2f dB", fb);
    CHECK(std::fabs(fb + 15.0) < 0.5);
}

TEST(busfoundry_timing) {
    // a tone that jumps 20 dB: GR 1 ms after the jump (ATTACK 0.03 vs 30 ms), then 150 ms after it drops (RELEASE)
    Buf x = sine(1000.0, -30.0, 1.5);
    for (std::size_t i = 24000; i < 48000; ++i) { x.ch[0][i] *= 10.0f; x.ch[1][i] *= 10.0f; }
    const auto grAt = [&](const Settings& s, int at) {
        auto e = prepared(with(kPlain, with({{kThreshold, -25.0}}, s)));
        run(info(), Buf{48000.0, {std::vector<float>(x.ch[0].begin(), x.ch[0].begin() + at), std::vector<float>(x.ch[1].begin(), x.ch[1].begin() + at)}},
            {}, 64, e.get());
        return e->grDb(0);
    };
    const double fast = grAt({{kAttack, 0}}, 24048), slow = grAt({{kAttack, 6}}, 24048);
    INFO("1 ms after the jump: ATTACK 0.03 ms GR %.1f dB, 30 ms GR %.1f dB", fast, slow);
    CHECK(fast > 10.0);
    CHECK(slow < 3.0);
    const double r50 = grAt({{kRelease, 0}}, 55200), r2s = grAt({{kRelease, 5}}, 55200);
    const double var = grAt({{kRelease, kReleaseVar}, {kVarRelease, 3000.0}}, 55200);
    INFO("150 ms after the drop: RELEASE 0.05 s %.2f, 2 s %.2f, VAR 3 s %.2f dB", r50, r2s, var);
    CHECK(r50 < 1.0); // 15 dB x e^-3
    CHECK(r2s > 8.0);
    CHECK(var > r2s);
}

TEST(busfoundry_weight_link_filter) {
    const Buf s = song();
    const auto avgGr = [&](const Settings& st) {
        auto e = prepared(st);
        double sum = 0.0;
        int n = 0;
        for (int p = 0; p < s.frames(); p += 256) {
            const int m = std::min(256, s.frames() - p);
            Buf part{48000.0, {std::vector<float>(s.ch[0].begin() + p, s.ch[0].begin() + p + m), std::vector<float>(s.ch[1].begin() + p, s.ch[1].begin() + p + m)}};
            run(info(), part, {}, 256, e.get());
            sum += e->grDb(0);
            ++n;
        }
        return sum / n;
    };
    const double nrm = avgGr({{kThreshold, -20.0}, {kWeight, kNormal}, {kTopology, kFeedforward}});
    const double str = avgGr({{kThreshold, -20.0}, {kWeight, kStrong}, {kTopology, kFeedforward}});
    INFO("drum loop, threshold -20: average GR NORMAL (RMS) %.2f dB, STRONG (peak) %.2f dB", nrm, str);
    CHECK(str > nrm + 0.5);
    // STEREO LINK: a loud left, silent right
    Buf l = sine(1000.0, -10.0, 1.0);
    std::fill(l.ch[1].begin(), l.ch[1].end(), 0.0f);
    const auto rightGr = [&](int link) {
        auto e = prepared(with(kPlain, {{kThreshold, -30.0}, {kLink, static_cast<double>(link)}}));
        run(info(), l, {}, 256, e.get());
        return std::pair<double, double>(e->grDb(0), e->grDb(1));
    };
    const auto ind = rightGr(0), half = rightGr(1), full = rightGr(6);
    INFO("left 20 dB over: IND L %.1f R %.1f; 50 L %.1f R %.1f; 100 L %.1f R %.1f", ind.first, ind.second, half.first, half.second, full.first, full.second);
    CHECK(ind.second < 0.01);
    CHECK(std::fabs(half.second - 0.5 * half.first) < 0.1);
    CHECK(std::fabs(full.second - full.first) < 1e-9);
    // LINK FILTER HP: an 808-like 50 Hz tone barely drives it
    const double off = gainAt(with(kPlain, {{kThreshold, -30.0}}), -10.0, 50.0);
    const double hp = gainAt(with(kPlain, {{kThreshold, -30.0}, {kLinkFilter, kLfHp}}), -10.0, 50.0);
    const double lp = gainAt(with(kPlain, {{kThreshold, -30.0}, {kLinkFilter, kLfLp}}), -10.0, 8000.0);
    const double bp = gainAt(with(kPlain, {{kThreshold, -30.0}, {kLinkFilter, kLfBp}}), -10.0, 50.0);
    INFO("50 Hz tone: OFF %+.1f, HP %+.1f, BP %+.1f dB; 8 kHz tone with LP %+.1f dB", off, hp, bp, lp);
    CHECK(hp > off + 8.0);
    CHECK(bp > off + 8.0);
    CHECK(lp > -12.0);
}

TEST(busfoundry_makeup_compin_analog) {
    auto e = prepared({{kThreshold, -18.0}, {kKnee, kHard}});
    INFO("AUTO MAKEUP, threshold -18, ratio 4: %+.2f dB (curve at -6 dBFS = 9.0)", e->autoMakeupDb());
    CHECK(std::fabs(e->autoMakeupDb() - 9.0) < 1e-6);
    const double auto0 = gainAt({{kThreshold, -18.0}, {kKnee, kHard}, {kWeight, kStrong}, {kTopology, kFeedforward}}, -6.0);
    INFO("a -6 dB tone with AUTO: %+.2f dB (comes back to level)", auto0);
    CHECK(std::fabs(auto0) < 0.3);
    const double mk = gainAt(with(kPlain, {{kMakeup, 6.0}}), -20.0);
    const double out = gainAt(with(kPlain, {{kThreshold, -40.0}, {kCompIn, kCompOut}}), -10.0);
    INFO("OUTPUT MAKEUP +6: %+.2f dB; COMP IN = OUT with threshold -40: %+.2f dB", mk, out);
    CHECK(std::fabs(mk - 6.0) < 0.05);
    CHECK(std::fabs(out) < 0.05);
    const Buf a = run(info(), sine(200.0, -6.0, 1.0), {{kAnalog, 1.0}});
    INFO("ANALOG ON: 200 Hz %+.2f dB, 2nd %.1f dB, 3rd %.1f dB", toneDb(a, 200.0, 24000) + 6.0, toneDb(a, 400.0, 24000), toneDb(a, 600.0, 24000));
    CHECK(std::fabs(toneDb(a, 200.0, 24000) + 6.0) < 1.0);
    CHECK(toneDb(a, 400.0, 24000) > -60.0);
}

TEST(busfoundry_ext_sidechain) {
    const Buf bass = sine(100.0, -12.0, 1.0), kick = sine(60.0, -6.0, 1.0), quiet = silence(1.0);
    auto e = prepared({{kThreshold, -20.0}, {kExtSc, 1.0}, {kAutoMakeup, kManual}, {kKnee, kHard}, {kWeight, kStrong}});
    const Buf d = runSide(*e, bass, kick);
    auto f = prepared({{kThreshold, -20.0}, {kExtSc, 1.0}, {kAutoMakeup, kManual}, {kKnee, kHard}, {kWeight, kStrong}});
    const Buf n = runSide(*f, bass, quiet);
    auto g = prepared({{kThreshold, -20.0}, {kExtSc, 0.0}, {kAutoMakeup, kManual}, {kKnee, kHard}, {kWeight, kStrong}});
    const Buf i = runSide(*g, bass, kick);
    INFO("bass -12 dB: EXT with a -6 dB kick key %+.2f dB (14 over, 4:1 -> -10.5), EXT silent key %+.2f, EXT OFF %+.2f", toneDb(d, 100.0, 24000) + 12.0,
         toneDb(n, 100.0, 24000) + 12.0, toneDb(i, 100.0, 24000) + 12.0);
    CHECK(std::fabs(toneDb(d, 100.0, 24000) + 12.0 + 10.5) < 0.5);
    CHECK(std::fabs(toneDb(n, 100.0, 24000) + 12.0) < 0.05);
    CHECK(std::fabs(toneDb(i, 100.0, 24000) + 12.0 + 6.0) < 0.5); // its own level: 8 over -> -6
}

TEST(busfoundry_clip_and_presets) {
    auto e = prepared({{kMakeup, 12.0}});
    run(info(), sine(1000.0, -6.0, 0.2), {}, 256, e.get());
    CHECK(e->clipped());
    e->action(1);
    run(info(), sine(1000.0, -40.0, 0.2), {}, 256, e.get());
    CHECK(!e->clipped());
    const Buf s = song();
    for (std::size_t p = 0; p < info().presets.size(); ++p) {
        Settings st(info().presets[p].values.begin(), info().presets[p].values.end());
        const Buf o = run(info(), s, st);
        INFO("preset %-20s peak %+.1f dBFS", info().presets[p].name.c_str(), peakDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
