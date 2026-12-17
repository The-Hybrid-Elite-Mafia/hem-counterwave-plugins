// HEM BandMotion - engine tests: neutral defaults / bypass, static band gains match the drawn curve, the dynamic cut
// (RANGE, THRESHOLD, 4:1 knee) only when the band is loud, BAND ONLY vs FULL RANGE detection, external side-chain +
// SC SOLO, STEREO / MID / SIDE bands, HP / LP slopes and SOLO, ATTACK / RELEASE / AUTO release, LINK ALL BANDS,
// the analyzer telemetry, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandMotionEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <cmath>

using namespace hem;
using namespace hem::bandmotion;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<BandMotionEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
std::unique_ptr<BandMotionEngine> make(const Settings& s) {
    auto e = std::make_unique<BandMotionEngine>();
    rack::applyDefaults(info(), *e);
    for (const auto& [i, v] : s) e->setParam(i, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
Buf runSide(BandMotionEngine& e, const Buf& in, const Buf& key) {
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
Buf add(const Buf& a, const Buf& b) {
    Buf d = a;
    for (std::size_t c = 0; c < d.ch.size(); ++c)
        for (std::size_t i = 0; i < d.ch[c].size(); ++i) d.ch[c][i] += b.ch[c][i];
    return d;
}
// the level change of a tone at f through the given settings (steady part)
double toneGain(double f, double db, const Settings& s, int ch = 0) {
    const Buf x = sine(f, db, 1.0);
    return toneDb(run(info(), x, s), f, 24000, -1, ch) - toneDb(x, f, 24000, -1, ch);
}
int B(int band, int k) { return bp(band - 1, k); }
} // namespace

TEST(bandmotion_defaults_and_bypass) {
    const Buf s = song();
    Settings all{{kHpOn, 1.0}, {kLpOn, 1.0}, {kOutput, -6.0}, {kMix, 50.0}};
    for (int b = 1; b <= kBands; ++b) {
        all.push_back({B(b, kGain), 6.0});
        all.push_back({B(b, kRange), -12.0});
        all.push_back({B(b, kThr), -40.0});
    }
    all.push_back({kBypass, 1.0});
    const Buf o = run(info(), s, {}), y = run(info(), s, all);
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -100.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(bandmotion_static_gain_matches_curve) {
    const Settings s{{B(3, kGain), 6.0}, {B(1, kGain), -4.0}, {B(6, kGain), 3.0}, {B(4, kGain), -8.0}, {B(4, kQ), 3.0}};
    std::vector<double> plain(kNumParams);
    const auto ps = params();
    for (int i = 0; i < kNumParams; ++i) plain[static_cast<std::size_t>(i)] = ps[static_cast<std::size_t>(i)].def;
    for (const auto& [i, v] : s) plain[static_cast<std::size_t>(i)] = v;
    for (double f : {40.0, 600.0, 2500.0, 15000.0}) {
        const double g = toneGain(f, -18.0, s), c = BandMotionEngine::curveDb(plain, nullptr, f, 48000.0);
        INFO("%g Hz: measured %+.2f dB, drawn curve %+.2f dB", f, g, c);
        CHECK(std::fabs(g - c) < 0.15);
    }
    CHECK(std::fabs(toneGain(600.0, -18.0, s) - 6.0) < 0.6);
}

TEST(bandmotion_dynamic_cut) {
    const Settings s{{B(4, kRange), -6.0}, {B(4, kThr), -30.0}};
    const double loud = toneGain(2500.0, -12.0, s), quiet = toneGain(2500.0, -50.0, s), off = toneGain(600.0, -12.0, s);
    const double half = toneGain(2500.0, -12.0, {{B(4, kRange), -6.0}, {B(4, kThr), -16.0}});
    INFO("2.5 kHz at -12 dBFS, 18 dB over: %+.2f dB (RANGE -6); at -50: %+.2f; 600 Hz loud: %+.2f; 4 dB over (4:1): %+.2f (-3)", loud,
         quiet, off, half);
    CHECK(std::fabs(loud + 6.0) < 0.3);
    CHECK(std::fabs(quiet) < 0.1);
    CHECK(std::fabs(off) < 0.6);
    CHECK(std::fabs(half + 3.0) < 0.5);
    // RANGE 0 = nothing moves however loud
    CHECK(std::fabs(toneGain(2500.0, -6.0, {{B(4, kThr), -60.0}})) < 0.05);
    // a boost band that the dynamics pull down: +6 static, -6 range, loud = about 0
    CHECK(std::fabs(toneGain(2500.0, -12.0, {{B(4, kGain), 6.0}, {B(4, kRange), -6.0}, {B(4, kThr), -30.0}})) < 0.4);
}

TEST(bandmotion_detector_band_vs_full) {
    // a quiet 2.5 kHz probe beside a loud 100 Hz tone: BAND ONLY ignores the 100 Hz, FULL RANGE reacts to it
    const Buf x = add(sine(2500.0, -50.0, 1.0), sine(100.0, -12.0, 1.0));
    const Settings s{{B(4, kRange), -6.0}, {B(4, kThr), -30.0}};
    Settings sf = s;
    sf.push_back({kDetector, kFullRange});
    const double band = toneDb(run(info(), x, s), 2500.0, 24000) + 50.0, full = toneDb(run(info(), x, sf), 2500.0, 24000) + 50.0;
    INFO("quiet 2.5 kHz probe under a loud 100 Hz: BAND ONLY %+.2f dB, FULL RANGE %+.2f dB", band, full);
    CHECK(std::fabs(band) < 0.3);
    CHECK(full < -5.0);
}

TEST(bandmotion_sidechain) {
    const Buf x = sine(70.0, -24.0, 1.0), key = noise(-6.0, 1.0);
    const Settings s{{B(1, kType), kBell}, {B(1, kFreq), 70.0}, {B(1, kRange), -9.0}, {B(1, kThr), -20.0}, {kDetector, kFullRange}};
    auto ei = make(s);
    Settings se = s;
    se.push_back({kScSource, kExternal});
    auto ee = make(se);
    const double in = toneDb(runSide(*ei, x, key), 70.0, 24000) + 24.0, ex = toneDb(runSide(*ee, x, key), 70.0, 24000) + 24.0;
    INFO("70 Hz bass at -24 dBFS, loud noise on the side-chain: INTERNAL %+.2f dB, EXTERNAL %+.2f dB (RANGE -9)", in, ex);
    CHECK(std::fabs(in) < 0.2);
    CHECK(std::fabs(ex + 9.0) < 0.5);
    // SC SOLO: the output is what the detector hears (FULL RANGE = the side-chain itself)
    se.push_back({kScSolo, 1.0});
    auto es = make(se);
    const Buf o = runSide(*es, x, key);
    INFO("SC SOLO: output vs side-chain %.1f dB", diffDb(key, o, 0));
    CHECK(diffDb(key, o, 0) < -100.0);
}

TEST(bandmotion_channel_modes) {
    // mono input: MID band = the whole boost, SIDE band = nothing; a left-only tone gets half (centre) on each mode
    const Settings mid{{B(3, kGain), 6.0}, {B(3, kChan), kMid}}, side{{B(3, kGain), 6.0}, {B(3, kChan), kSide}};
    const double m = toneGain(600.0, -18.0, mid), sd = toneGain(600.0, -18.0, side), st = toneGain(600.0, -18.0, {{B(3, kGain), 6.0}});
    Buf l = sine(600.0, -18.0, 1.0);
    std::fill(l.ch[1].begin(), l.ch[1].end(), 0.0f);
    const Buf ym = run(info(), l, mid);
    const double g = std::pow(10.0, 6.0 / 20.0);
    const double expectL = 20.0 * std::log10((g + 1.0) / 2.0), expectR = 20.0 * std::log10((g - 1.0) / 2.0) - 18.0;
    INFO("mono 600 Hz +6 dB band: STEREO %+.2f, MID %+.2f, SIDE %+.2f dB; left-only tone, MID: L %+.2f (%+.2f), R %.1f (%.1f) dBFS", st, m,
         sd, toneDb(ym, 600.0, 24000, -1, 0) + 18.0, expectL, toneDb(ym, 600.0, 24000, -1, 1), expectR);
    CHECK(std::fabs(st - 6.0) < 0.3);
    CHECK(std::fabs(m - 6.0) < 0.3);
    CHECK(std::fabs(sd) < 0.05);
    CHECK(std::fabs(toneDb(ym, 600.0, 24000, -1, 0) + 18.0 - expectL) < 0.3);
    CHECK(std::fabs(toneDb(ym, 600.0, 24000, -1, 1) - expectR) < 0.5);
}

TEST(bandmotion_hp_lp_and_solo) {
    const double hp24 = toneGain(50.0, -12.0, {{kHpOn, 1.0}, {kHpFreq, 200.0}, {kHpSlope, 3}});
    const double hp6 = toneGain(50.0, -12.0, {{kHpOn, 1.0}, {kHpFreq, 200.0}, {kHpSlope, 0}});
    const double pass = toneGain(2000.0, -12.0, {{kHpOn, 1.0}, {kHpFreq, 200.0}, {kHpSlope, 3}});
    const double lp = toneGain(8000.0, -12.0, {{kLpOn, 1.0}, {kLpFreq, 2000.0}, {kLpSlope, 1}});
    const double soloLow = toneGain(50.0, -12.0, {{kHpOn, 1.0}, {kHpFreq, 200.0}, {kHpSlope, 3}, {kHpSolo, 1.0}});
    const double soloHigh = toneGain(2000.0, -12.0, {{kHpOn, 1.0}, {kHpFreq, 200.0}, {kHpSlope, 3}, {kHpSolo, 1.0}});
    const double sideHp = toneGain(50.0, -12.0, {{kHpOn, 1.0}, {kHpFreq, 200.0}, {kHpSlope, 3}, {kHpChan, kSide}});
    INFO("HP 200 Hz: 50 Hz 24 dB/oct %+.1f, 6 dB/oct %+.1f, 2 kHz %+.2f; LP 2 kHz 12 dB/oct at 8 kHz %+.1f; HP SOLO 50 Hz %+.2f, "
         "2 kHz %+.1f; HP on SIDE only, mono 50 Hz %+.2f dB",
         hp24, hp6, pass, lp, soloLow, soloHigh, sideHp);
    CHECK(hp24 < -45.0);
    CHECK(hp6 < -10.0 && hp6 > -14.0);
    CHECK(std::fabs(pass) < 0.2);
    CHECK(lp < -22.0 && lp > -27.0);
    CHECK(std::fabs(soloLow) < 0.3);
    CHECK(soloHigh < -40.0);
    CHECK(std::fabs(sideHp) < 0.05); // "Mono Lows": a mono bass is left alone
}

TEST(bandmotion_attack_release_auto) {
    // a loud burst then a quiet tail on the band: how much of the cut is left 150 ms into the tail
    Buf x = sine(2500.0, -12.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 24000; i < 48000; ++i) x.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] *= 0.01f; // -52 dBFS
    const auto leftAfter = [&](const Settings& s) {
        Settings a = s;
        a.push_back({B(4, kRange), -12.0});
        a.push_back({B(4, kThr), -30.0});
        const Buf y = run(info(), x, a);
        return toneDb(y, 2500.0, 24000 + 7200 - 1200, 24000 + 7200 + 1200) - toneDb(x, 2500.0, 24000 + 7200 - 1200, 24000 + 7200 + 1200);
    };
    const double fast = leftAfter({{B(4, kRelease), 20.0}}), slow = leftAfter({{B(4, kRelease), 1000.0}});
    // attack: 5 ms into a burst after silence
    Buf y0 = silence(0.5);
    const Buf burst = sine(2500.0, -12.0, 0.5);
    for (int c = 0; c < 2; ++c) y0.ch[static_cast<std::size_t>(c)].insert(y0.ch[static_cast<std::size_t>(c)].end(), burst.ch[0].begin(), burst.ch[0].end());
    const auto cutAt = [&](double atk, int at) {
        const Buf y = run(info(), y0, {{B(4, kRange), -12.0}, {B(4, kThr), -30.0}, {B(4, kAttack), atk}});
        return toneDb(y, 2500.0, 24000 + at - 480, 24000 + at + 480) - toneDb(y0, 2500.0, 24000 + at - 480, 24000 + at + 480);
    };
    const double aFast = cutAt(0.5, 1200), aSlow = cutAt(200.0, 1200);
    // AUTO after a short peak (60 ms) lets go faster than MANUAL at the same RELEASE
    Buf sp = sine(2500.0, -52.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 12000; i < 12000 + 2880; ++i) sp.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] *= 100.0f;
    const auto tail = [&](int mode) {
        const Buf y = run(info(), sp, {{B(4, kRange), -12.0}, {B(4, kThr), -30.0}, {B(4, kRelease), 300.0}, {kRelMode, mode}});
        const int at = 12000 + 2880 + 9600;
        return toneDb(y, 2500.0, at - 1200, at + 1200) - toneDb(sp, 2500.0, at - 1200, at + 1200);
    };
    const double man = tail(kRelManual), aut = tail(kRelAuto);
    INFO("150 ms after the burst: RELEASE 20 ms %+.2f, 1000 ms %+.2f dB; 25 ms into a burst: ATTACK 0.5 ms %+.2f, 200 ms %+.2f dB; "
         "200 ms after a short peak (RELEASE 300): MANUAL %+.2f, AUTO %+.2f dB",
         fast, slow, aFast, aSlow, man, aut);
    CHECK(fast > -0.5);
    CHECK(slow < -6.0);
    CHECK(aFast < -11.0);
    CHECK(aSlow > -3.0);
    CHECK(aut > man + 2.0);
}

TEST(bandmotion_link_all) {
    std::vector<double> v(kNumParams);
    const auto ps = params();
    for (int i = 0; i < kNumParams; ++i) v[static_cast<std::size_t>(i)] = ps[static_cast<std::size_t>(i)].def;
    v[static_cast<std::size_t>(B(2, kThr))] = -20.0; // band 2 threshold moved 0 -> -20
    CHECK(linkedMoves(v, B(2, kThr), 0.0).empty()); // LINK off
    v[kLinkAll] = 1.0;
    v[static_cast<std::size_t>(B(5, kThr))] = -50.0;
    const auto m = linkedMoves(v, B(2, kThr), 0.0);
    double b1 = 0, b5 = 0;
    for (const auto& [i, x] : m) {
        if (i == B(1, kThr)) b1 = x;
        if (i == B(5, kThr)) b5 = x;
    }
    v[static_cast<std::size_t>(B(3, kAttack))] = 20.0; // 10 -> 20 ms: every attack doubles
    const auto ma = linkedMoves(v, B(3, kAttack), 10.0);
    double a1 = 0;
    for (const auto& [i, x] : ma)
        if (i == B(1, kAttack)) a1 = x;
    INFO("LINK ALL: band 2 THRESHOLD -20 -> band 1 %.1f, band 5 (was -50) %.1f (clamped -60); %zu moves; band 3 ATTACK x2 -> band 1 %.1f ms",
         b1, b5, m.size(), a1);
    CHECK(m.size() == 5);
    CHECK(std::fabs(b1 + 20.0) < 1e-9);
    CHECK(std::fabs(b5 + 60.0) < 1e-9);
    CHECK(std::fabs(a1 - 20.0) < 1e-9);
    CHECK(linkedMoves(v, B(3, kFreq), 600.0).empty()); // frequencies never link
}

TEST(bandmotion_analyzer_and_presets) {
    const Buf s = song();
    auto e = make({{kAnSrc, kPost}, {kAnAvg, kMaxHold}});
    run(info(), s, {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    double mx = -200.0;
    bool finite = true;
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) {
        mx = std::max(mx, static_cast<double>(t.get(kTSpec + i)));
        finite = finite && std::isfinite(t.get(kTSpec + i));
    }
    INFO("analyzer on the song: loudest point %.1f dB", mx);
    CHECK(finite && mx > -60.0);
    auto off = make({{kAnSrc, kAnOff}});
    run(info(), s, {}, 256, off.get());
    rack::Telemetry t2;
    off->publish(t2);
    CHECK(t2.get(kTSpec + 40) < -100.0f);
    const auto ps = presets();
    for (std::size_t k = 0; k < ps.size(); ++k) {
        const Buf y = run(info(), s, ps[k].values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", ps[k].name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < peakDb(s) + 3.0);
    }
}
