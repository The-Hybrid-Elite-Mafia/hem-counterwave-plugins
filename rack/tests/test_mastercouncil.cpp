// HEM MasterCouncil - engine tests: neutral defaults / bypass, module POWER / ENABLE standby, STEREO / DUAL / M/S +
// LINK, INPUT (gain, tape EQ, polarity, swap, balance, 90-degree phase), TONE bands + solo, DYNAMICS characters,
// release, makeup / mix, sidechain filter + listen, FILTER HP / presence / LP, OUTPUT width / monitor / faders + link,
// meter bridge (tap, correlation, peaks), presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterCouncilEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::mastercouncil;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<MasterCouncilEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, double db, const Settings& s, int ch = 0) {
    const Buf x = sine(f, db, 1.0);
    return toneDb(run(info(), x, s), f, 24000, -1, ch) - toneDb(x, f, 24000, -1, ch);
}
// a stereo test: L tone at fl, R tone at fr
Buf twoTones(double fl, double fr, double db) {
    Buf b = sine(fl, db, 1.0);
    const Buf r = sine(fr, db, 1.0);
    b.ch[1] = r.ch[1];
    return b;
}
} // namespace

TEST(mastercouncil_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kInGain, 6.0}, {bandParam(0, kBGain), 6.0}, {kDynAmount, 60.0}, {kHighPass, 100.0}, {kWidth, 150.0}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(mastercouncil_power_enable) {
    const double on = gainAt(1000.0, -20.0, {{kInGain, 6.0}});
    const double off = gainAt(1000.0, -20.0, {{kInGain, 6.0}, {hdr(kModIn, kPower), 0.0}});
    const double standby = gainAt(1000.0, -20.0, {{kInGain, 6.0}, {hdr(kModIn, kEnable), 0.0}});
    INFO("INPUT GAIN +6: module on %+.2f, POWER off %+.3f, ENABLE off (standby) %+.3f dB", on, off, standby);
    CHECK(std::fabs(on - 6.0) < 0.01);
    CHECK(std::fabs(off) < 0.001 && std::fabs(standby) < 0.001);
    // standby keeps the dynamics running: the GR meter still moves
    auto e = std::make_unique<MasterCouncilEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kDynAmount, 60.0);
    e->setParam(hdr(kModDyn, kEnable), 0.0);
    e->prepare(48000.0, 256, 2);
    const Buf x = sine(1000.0, -6.0, 1.0);
    const Buf y = run(info(), x, {}, 256, e.get());
    INFO("DYNAMICS in standby: GR %.1f dB, output change %.1f dB", e->gr(), diffDb(x, y, 0));
    CHECK(e->gr() > 3.0);
    CHECK(diffDb(x, y, 0) < -100.0);
}

TEST(mastercouncil_modes) {
    // TONE LOW-MID +6 at 1 kHz on L=1k / R=1k tones in each mode
    const Settings eq{{bandParam(1, kBGain), 6.0}, {bandParam(1, kBFreq), 1000.0}, {bandParam(1, kBShape), kShMedium}};
    const Buf x = twoTones(1000.0, 1000.0, -20.0);
    const auto lr = [&](Settings s) {
        for (auto v : eq) s.push_back(v);
        const Buf y = run(info(), x, s);
        return std::make_pair(toneDb(y, 1000.0, 24000, -1, 0) + 20.0, toneDb(y, 1000.0, 24000, -1, 1) + 20.0);
    };
    const auto st = lr({}), dualU = lr({{hdr(kModTone, kProcMode), kDual}, {hdr(kModTone, kLink), 0.0}});
    INFO("TONE +6: STEREO L %+.2f R %+.2f; DUAL unlinked L %+.2f R %+.2f", st.first, st.second, dualU.first, dualU.second);
    CHECK(std::fabs(st.first - 6.0) < 0.05 && std::fabs(st.second - 6.0) < 0.05);
    CHECK(std::fabs(dualU.first - 6.0) < 0.05 && std::fabs(dualU.second) < 0.01);
    // M/S unlinked: only the mid. A tone only in L (= M 0.5 + S 0.5): mid +6 dB -> L = 0.5*2 + 0.5 = 1.5, R = 1 - 0.5 = 0.5
    Buf l = sine(1000.0, -20.0, 1.0);
    for (auto& v : l.ch[1]) v = 0.0f;
    Settings ms = eq;
    ms.push_back({hdr(kModTone, kProcMode), kMidSide});
    ms.push_back({hdr(kModTone, kLink), 0.0});
    const Buf ym = run(info(), l, ms);
    const double gl = toneDb(ym, 1000.0, 24000, -1, 0) + 20.0, gr = toneDb(ym, 1000.0, 24000, -1, 1) + 20.0;
    const double a = std::pow(10.0, 6.0 / 20.0);
    INFO("M/S unlinked, tone only in L: L %+.2f dB (expected %+.2f), R %+.2f dB (expected %+.2f)", gl, 20 * std::log10(0.5 * a + 0.5), gr,
         20 * std::log10(0.5 * a - 0.5));
    CHECK(std::fabs(gl - 20 * std::log10(0.5 * a + 0.5)) < 0.1);
    CHECK(std::fabs(gr - 20 * std::log10(0.5 * a - 0.5)) < 0.3);
}

TEST(mastercouncil_link) {
    // DYNAMICS STEREO + LINK: one detector: a loud L pulls the quiet R down too; unlinked R stays
    Buf x = sine(1000.0, -6.0, 1.0);
    for (auto& v : x.ch[1]) v *= 0.05f; // R at -32 dBFS
    const auto rGain = [&](double link) {
        const Buf y = run(info(), x, {{kDynAmount, 60.0}, {hdr(kModDyn, kLink), link}});
        return toneDb(y, 1000.0, 24000, -1, 1) - toneDb(x, 1000.0, 24000, -1, 1);
    };
    const double linked = rGain(1.0), free = rGain(0.0);
    INFO("quiet R next to a loud L: linked %+.2f dB, unlinked %+.2f dB", linked, free);
    CHECK(linked < -6.0);
    CHECK(std::fabs(free) < 0.05);
    // OUTPUT fader link moves the other fader by the same amount
    std::vector<double> v(kNumParams, 0.0);
    v[static_cast<std::size_t>(hdr(kModOut, kLink))] = 1.0;
    v[kOutL] = -3.0;
    v[kOutR] = 1.0;
    const auto mv = linkedMoves(v, kOutL, 0.0);
    CHECK(mv.size() == 1 && mv[0].first == kOutR && std::fabs(mv[0].second + 2.0) < 1e-9);
    v[static_cast<std::size_t>(hdr(kModOut, kLink))] = 0.0;
    CHECK(linkedMoves(v, kOutL, 0.0).empty());
}

TEST(mastercouncil_input) {
    // TAPE EQ at 15 IPS: NAB > IEC brightens the top (+~3 dB at 16 kHz) and loses bass; IEC > NAB the opposite
    const double hiA = gainAt(16000.0, -20.0, {{kTapeEq, kNabToIec}}), loA = gainAt(30.0, -20.0, {{kTapeEq, kNabToIec}});
    const double hiB = gainAt(16000.0, -20.0, {{kTapeEq, kIecToNab}}), loB = gainAt(30.0, -20.0, {{kTapeEq, kIecToNab}});
    const double hi75 = gainAt(16000.0, -20.0, {{kTapeEq, kNabToIec}}, 0) - gainAt(16000.0, -20.0, {{kTapeEq, kNabToIec}, {kTapeSpeed, 0.0}});
    const double mid = gainAt(1000.0, -20.0, {{kTapeEq, kNabToIec}});
    INFO("NAB>IEC 15 IPS: 16 kHz %+.2f, 30 Hz %+.2f, 1 kHz %+.2f; IEC>NAB: 16 kHz %+.2f, 30 Hz %+.2f; 15 vs 7.5 IPS at 16 kHz %+.2f dB", hiA, loA,
         mid, hiB, loB, hi75);
    CHECK(hiA > 1.5 && hiA < 3.5 && hiB < -1.5);
    CHECK(loA < -4.0 && loB > 4.0);
    CHECK(std::fabs(mid) < 0.6);
    CHECK(hi75 > 3.0);
    // polarity, swap, balance
    const Buf x = twoTones(1000.0, 3000.0, -20.0);
    const Buf p = run(info(), x, {{kPolarity, kPolL}});
    double s = 0.0;
    for (int i = 0; i < 48000; ++i) s = std::max(s, static_cast<double>(std::fabs(p.ch[0][static_cast<std::size_t>(i)] + x.ch[0][static_cast<std::size_t>(i)])));
    const Buf sw = run(info(), x, {{kSwap, 1.0}});
    const double swL = toneDb(sw, 3000.0, 24000, -1, 0);
    const Buf bal = run(info(), x, {{kBalance, 50.0}});
    const double bl = toneDb(bal, 1000.0, 24000, -1, 0) + 20.0, br = toneDb(bal, 3000.0, 24000, -1, 1) + 20.0;
    INFO("POLARITY L: L + input %.1e; SWAP: L now holds the 3 kHz at %.1f dBFS; BALANCE +50: L %+.2f, R %+.2f dB", s, swL, bl, br);
    CHECK(s < 1e-7);
    CHECK(std::fabs(swL + 20.0) < 0.05);
    CHECK(std::fabs(bl + 6.02) < 0.05 && std::fabs(br) < 0.01);
}

TEST(mastercouncil_phase90) {
    // PHASE L +90: the two sides differ by 90 degrees across the band (a mono tone in, check the L-R angle)
    for (double f : {200.0, 1000.0, 5000.0}) {
        const Buf x = sine(f, -12.0, 1.0);
        const Buf y = run(info(), x, {{kPhase, kPhL90}});
        double sl = 0, cl = 0, sr = 0, cr = 0;
        for (int i = 24000; i < 48000; ++i) {
            const double w = 2.0 * std::numbers::pi * f * i / 48000.0;
            sl += y.ch[0][static_cast<std::size_t>(i)] * std::sin(w);
            cl += y.ch[0][static_cast<std::size_t>(i)] * std::cos(w);
            sr += y.ch[1][static_cast<std::size_t>(i)] * std::sin(w);
            cr += y.ch[1][static_cast<std::size_t>(i)] * std::cos(w);
        }
        double d = (std::atan2(cl, sl) - std::atan2(cr, sr)) * 180.0 / std::numbers::pi;
        while (d > 180.0) d -= 360.0;
        while (d < -180.0) d += 360.0;
        const double lv = toneDb(y, f, 24000, -1, 0), rv = toneDb(y, f, 24000, -1, 1);
        INFO("PHASE L +90 at %.0f Hz: L - R phase %.1f degrees, levels L %.2f R %.2f dBFS", f, d, lv, rv);
        CHECK(std::fabs(std::fabs(d) - 90.0) < 2.0);
        CHECK(std::fabs(lv + 12.0) < 0.05 && std::fabs(rv + 12.0) < 0.05);
    }
}

TEST(mastercouncil_tone) {
    const double lo = gainAt(25.0, -20.0, {{bandParam(0, kBGain), 6.0}}), hm = gainAt(2000.0, -20.0, {{bandParam(2, kBGain), -6.0}});
    const double hi = gainAt(18000.0, -20.0, {{bandParam(3, kBGain), 6.0}}), off = gainAt(40.0, -20.0, {{bandParam(0, kBGain), 6.0}, {bandParam(0, kBOn), 0.0}});
    const double narrow = gainAt(2400.0, -20.0, {{bandParam(2, kBGain), -6.0}, {bandParam(2, kBShape), kShNarrow}});
    const double wide = gainAt(2400.0, -20.0, {{bandParam(2, kBGain), -6.0}, {bandParam(2, kBShape), kShWide}});
    INFO("LOW shelf +6 at 25 Hz %+.2f (off %+.3f); HIGH-MID -6 at 2 kHz %+.2f; at 2.4 kHz NARROW %+.2f WIDE %+.2f; HIGH +6 at 18 kHz %+.2f", lo, off,
         hm, narrow, wide, hi);
    CHECK(std::fabs(lo - 6.0) < 0.5 && std::fabs(off) < 0.001);
    CHECK(std::fabs(hm + 6.0) < 0.05);
    CHECK(wide < narrow - 0.5);
    CHECK(std::fabs(hi - 6.0) < 0.6);
    // SOLO: only the band's region is heard
    const double in = gainAt(2000.0, -20.0, {{bandParam(2, kBSolo), 1.0}}), outBand = gainAt(100.0, -20.0, {{bandParam(2, kBSolo), 1.0}});
    INFO("HIGH-MID SOLO: 2 kHz %+.2f dB, 100 Hz %+.1f dB", in, outBand);
    CHECK(std::fabs(in) < 0.2 && outBand < -20.0);
}

TEST(mastercouncil_dynamics) {
    // AMOUNT 60 = threshold -18 dBFS; a -6 dBFS tone is 12 dB over: 4:1 takes ~9 dB, LIMIT ~12 dB
    const double a = gainAt(1000.0, -6.0, {{kDynAmount, 60.0}});
    const double lim = gainAt(1000.0, -6.0, {{kDynAmount, 60.0}, {kDynCharacter, kCharLimit}});
    const double bb = gainAt(1000.0, -6.0, {{kDynAmount, 60.0}, {kDynCharacter, kCharB}});
    const double mk = gainAt(1000.0, -30.0, {{kDynAmount, 60.0}, {kDynMakeup, 4.0}});
    const double mix = gainAt(1000.0, -6.0, {{kDynAmount, 60.0}, {kDynMix, 50.0}});
    INFO("-6 dBFS tone, AMOUNT 60: A %+.2f, LIMIT %+.2f, B %+.2f dB; MAKEUP +4 below thr %+.2f; MIX 50 %+.2f", a, lim, bb, mk, mix);
    CHECK(std::fabs(a + 9.0) < 0.7);
    CHECK(lim < -11.0);
    CHECK(bb < -5.0);
    CHECK(std::fabs(mk - 4.0) < 0.02);
    CHECK(mix > a + 3.0 && mix < -2.0);
    // RELEASE 1 recovers faster than 6
    Buf x = sine(1000.0, -6.0, 2.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 48000; i < 96000; ++i) x.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] *= 0.1f;
    const auto rec = [&](double rel) {
        const Buf y = run(info(), x, {{kDynAmount, 60.0}, {kDynRelease, rel}});
        return toneDb(y, 1000.0, 48000 + 2400, 48000 + 7200) - toneDb(x, 1000.0, 48000 + 2400, 48000 + 7200);
    };
    const double r1 = rec(0.0), r6 = rec(5.0);
    INFO("50-150 ms after the loud part: RELEASE 1 %+.2f dB, RELEASE 6 %+.2f dB", r1, r6);
    CHECK(r1 > r6 + 3.0);
}

TEST(mastercouncil_sidechain) {
    // a 60 Hz tone at -6 dBFS: sidechain HP at 200 Hz ignores it (no reduction); LP / BELL listen
    const double plain = gainAt(60.0, -6.0, {{kDynAmount, 60.0}});
    const double hp = gainAt(60.0, -6.0, {{kDynAmount, 60.0}, {kScFreq, 200.0}});
    const double bell = gainAt(60.0, -12.0, {{kDynAmount, 60.0}, {kScType, kScBell}, {kScFreq, 60.0}, {kScGain, 12.0}});
    const double bell0 = gainAt(60.0, -12.0, {{kDynAmount, 60.0}, {kScType, kScBell}, {kScFreq, 60.0}});
    const double lis = gainAt(60.0, -6.0, {{kScListen, 1.0}, {kScFreq, 200.0}});
    INFO("60 Hz tone: plain %+.2f, SC HP 200 %+.2f; BELL +12 %+.2f vs 0 %+.2f; LISTEN through HP 200 %+.1f dB", plain, hp, bell, bell0, lis);
    CHECK(plain < -6.0);
    CHECK(hp > plain + 5.0);
    CHECK(bell < bell0 - 5.0);
    CHECK(lis < -20.0);
}

TEST(mastercouncil_filter) {
    const double hp = gainAt(40.0, -20.0, {{kHighPass, 80.0}}), hpPass = gainAt(1000.0, -20.0, {{kHighPass, 80.0}});
    const double lp = gainAt(16000.0, -20.0, {{kLowPass, 8000.0}}), pres = gainAt(3000.0, -20.0, {{kPresGain, 6.0}});
    INFO("HP 80: 40 Hz %+.1f, 1 kHz %+.3f; LP 8 kHz at 16 kHz %+.1f; PRESENCE +6 at 3 kHz %+.2f", hp, hpPass, lp, pres);
    CHECK(hp < -20.0 && std::fabs(hpPass) < 0.05);
    CHECK(lp < -20.0);
    CHECK(std::fabs(pres - 6.0) < 0.05);
    // mono-bass: FILTER in M/S, unlinked: HP only on the mid... linked: both. Side-only content at 40 Hz with M/S linked HP
    Buf s = sine(40.0, -20.0, 1.0);
    for (auto& v : s.ch[1]) v = -v; // pure side
    const Buf y = run(info(), s, {{kHighPass, 120.0}, {hdr(kModFilter, kProcMode), kMidSide}, {hdr(kModFilter, kLink), 0.0}});
    const double sideKept = toneDb(y, 40.0, 24000) + 20.0;
    INFO("pure side 40 Hz, HP 120 on the mid only: %+.3f dB", sideKept);
    CHECK(std::fabs(sideKept) < 0.01);
}

TEST(mastercouncil_output) {
    Buf x = twoTones(1000.0, 1000.0, -20.0);
    for (auto& v : x.ch[1]) v *= 0.5f; // M 0.75, S 0.25
    const Buf y = run(info(), x, {{kWidth, 0.0}});
    const double l = toneDb(y, 1000.0, 24000, -1, 0), r = toneDb(y, 1000.0, 24000, -1, 1);
    INFO("WIDTH 0: L %.2f, R %.2f dBFS (both = mid %.2f)", l, r, -20.0 + 20 * std::log10(0.75));
    CHECK(std::fabs(l - r) < 0.01 && std::fabs(l + 20.0 - 20 * std::log10(0.75)) < 0.02);
    const Buf ml = run(info(), x, {{kMonitor, kMonR}}), mono = run(info(), x, {{kMonitor, kMonMono}}), ms = run(info(), x, {{kMonitor, kMonS}});
    CHECK(std::fabs(toneDb(ml, 1000.0, 24000, -1, 0) - toneDb(x, 1000.0, 24000, -1, 1)) < 0.01);
    CHECK(std::fabs(toneDb(mono, 1000.0, 24000, -1, 0) - (-20.0 + 20 * std::log10(0.7071 * 1.5))) < 0.02);
    CHECK(std::fabs(toneDb(ms, 1000.0, 24000, -1, 0) - (-20.0 + 20 * std::log10(0.25))) < 0.02);
    const double fl = gainAt(1000.0, -20.0, {{kOutL, -6.0}}, 0), fr = gainAt(1000.0, -20.0, {{kOutL, -6.0}}, 1);
    INFO("OUTPUT L -6: L %+.2f, R %+.3f dB", fl, fr);
    CHECK(std::fabs(fl + 6.0) < 0.01 && std::fabs(fr) < 0.001);
    // M/S mode: the left fader is the mid fader: a pure side signal ignores it
    Buf s = sine(1000.0, -20.0, 1.0);
    for (auto& v : s.ch[1]) v = -v;
    const Buf yms = run(info(), s, {{kOutL, -12.0}, {hdr(kModOut, kProcMode), kMidSide}});
    CHECK(std::fabs(toneDb(yms, 1000.0, 24000) + 20.0) < 0.01);
}

TEST(mastercouncil_meters) {
    auto e = std::make_unique<MasterCouncilEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kInGain, 6.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -20.0, 1.0), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    INFO("plugin meters: in %.2f, out %.2f dBFS, correlation %.2f", t.get(kTInA), t.get(kTOutA), t.get(kTCorr));
    CHECK(std::fabs(t.get(kTInA) + 20.0f) < 0.3f && std::fabs(t.get(kTOutA) + 14.0f) < 0.3f);
    CHECK(t.get(kTCorr) > 0.99f);
    // tap the TONE module (after INPUT): its input already has the +6
    e->setParam(kTap, 2.0);
    e->setParam(kMeterType, kVu);
    run(info(), sine(1000.0, -20.0, 1.0), {}, 256, e.get());
    e->publish(t);
    INFO("TONE tap, VU: in %.2f, out %.2f", t.get(kTInA), t.get(kTOutA));
    CHECK(std::fabs(t.get(kTInA) + 14.0f) < 0.3f);
    // out of phase -> correlation -1
    Buf s = sine(1000.0, -20.0, 3.0);
    for (auto& v : s.ch[1]) v = -v;
    run(info(), s, {}, 256, e.get());
    e->publish(t);
    INFO("out of phase: correlation %.3f", t.get(kTCorr));
    CHECK(t.get(kTCorr) < -0.99f);
    CHECK(t.get(kTOutPk) > -15.0f);
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTOutPk) < -200.0f);
}

TEST(mastercouncil_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
