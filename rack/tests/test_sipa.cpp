// HEM S.I.P.A - engine tests: defaults / BYPASS = the input, PHASE ROTATE (correlation = cos of the angle, level
// kept), PHASE CONTROL, WIDTH + PAN LAW, MONO BASS, CENTER FOCUS, DEPTH echo, HARMONIC WIDTH (mono-safe), AIR, side
// filters, DYNAMIC WIDTH, STEREO MODES + MID/SIDE BALANCE, MONO CHECK, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "SipaEngine.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::sipa;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<SipaEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// mid tone a and side tone b mixed (L = m + s, R = m - s)
Buf ms(double fm, double dbm, double fs_, double dbs) {
    Buf m = sine(fm, dbm, 1.0), s = sine(fs_, dbs, 1.0);
    Buf o = m;
    for (int i = 0; i < o.frames(); ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        o.ch[0][k] = m.ch[0][k] + s.ch[0][k];
        o.ch[1][k] = m.ch[0][k] - s.ch[0][k];
    }
    return o;
}
double sideDb(const Buf& o, double f, int from = 24000) {
    Buf s = o;
    for (int i = 0; i < o.frames(); ++i) s.ch[0][static_cast<std::size_t>(i)] = 0.5f * (o.ch[0][static_cast<std::size_t>(i)] - o.ch[1][static_cast<std::size_t>(i)]);
    return toneDb(s, f, from);
}
double midDb(const Buf& o, double f, int from = 24000) {
    Buf s = o;
    for (int i = 0; i < o.frames(); ++i) s.ch[0][static_cast<std::size_t>(i)] = 0.5f * (o.ch[0][static_cast<std::size_t>(i)] + o.ch[1][static_cast<std::size_t>(i)]);
    return toneDb(s, f, from);
}
double corrOf(const Buf& o, int from = 24000) {
    double lr = 0, ll = 0, rr = 0;
    for (int i = from; i < o.frames(); ++i) {
        const double l = o.ch[0][static_cast<std::size_t>(i)], r = o.ch[1][static_cast<std::size_t>(i)];
        lr += l * r; ll += l * l; rr += r * r;
    }
    return lr / std::sqrt(ll * rr + 1e-30);
}
} // namespace

TEST(sipa_defaults_and_bypass_are_the_input) {
    const Buf s = song();
    const Buf o = run(info(), s, {}), b = run(info(), s, {{kWidth, 180.0}, {kDepth, 60.0}, {kPhaseRotate, 45.0}, {kBypass, 1.0}});
    INFO("defaults: largest difference %.1f dB; BYPASS with everything on: %.1f dB", diffDb(s, o), diffDb(s, b));
    CHECK(diffDb(s, o) < -120.0);
    CHECK(diffDb(s, b) < -200.0);
}

TEST(sipa_phase_rotate_and_phase_control) {
    const double fr[3] = {100.0, 1000.0, 8000.0};
    for (double f : fr) {
        const Buf in = sine(f, -12.0, 1.0);
        const Buf r90 = run(info(), in, {{kPhaseRotate, 90.0}}), r180 = run(info(), in, {{kPhaseRotate, 180.0}}), r60 = run(info(), in, {{kPhaseRotate, 60.0}});
        INFO("%.0f Hz, L = R: ROTATE 60 corr %+.3f (0.5), 90 %+.3f (0), 180 %+.3f (-1); levels L %.2f R %.2f dB", f, corrOf(r60), corrOf(r90), corrOf(r180),
             toneDb(r90, f, 24000, -1, 0), toneDb(r90, f, 24000, -1, 1));
        CHECK(std::fabs(corrOf(r60) - 0.5) < 0.03);
        CHECK(std::fabs(corrOf(r90)) < 0.03);
        CHECK(corrOf(r180) < -0.995);
        CHECK(std::fabs(toneDb(r90, f, 24000, -1, 1) + 12.0) < 0.1 && std::fabs(toneDb(r90, f, 24000, -1, 0) + 12.0) < 0.1);
    }
    Buf in = sine(500.0, -20.0, 1.0);
    for (auto& x : in.ch[1]) x *= 0.5f;
    const Buf sw = run(info(), in, {{kPhaseMode, kSwap}}), il = run(info(), in, {{kPhaseMode, kInvertL}});
    INFO("SWAP: L %.2f R %.2f; INVERT L correlation %+.2f", toneDb(sw, 500.0, 24000, -1, 0), toneDb(sw, 500.0, 24000, -1, 1), corrOf(il));
    CHECK(std::fabs(toneDb(sw, 500.0, 24000, -1, 0) + 26.02) < 0.05);
    CHECK(corrOf(il) < -0.99);
}

TEST(sipa_width_pan_law_mono_bass_focus) {
    const Buf in = ms(500.0, -20.0, 1000.0, -20.0);
    const Buf w = run(info(), in, {{kWidth, 200.0}}), wl = run(info(), in, {{kWidth, 200.0}, {kPanLaw, -3.0}});
    INFO("WIDTH 200: side %.2f (-13.98), mid %.2f; + PAN LAW -3: mid %.2f (-23)", sideDb(w, 1000.0), midDb(w, 500.0), midDb(wl, 500.0));
    CHECK(std::fabs(sideDb(w, 1000.0) + 13.98) < 0.05);
    CHECK(std::fabs(midDb(w, 500.0) + 20.0) < 0.05);
    CHECK(std::fabs(midDb(wl, 500.0) + 23.0) < 0.05);
    const Buf lo = ms(500.0, -20.0, 40.0, -20.0);
    const Buf mb = run(info(), lo, {{kMonoBass, 150.0}});
    const Buf fo = run(info(), in, {{kCenterFocus, 100.0}});
    INFO("MONO BASS 150: 40 Hz side %.1f dB; CENTER FOCUS 100: 1 kHz side %.1f dB, mid %.2f", sideDb(mb, 40.0), sideDb(fo, 1000.0), midDb(fo, 500.0));
    CHECK(sideDb(mb, 40.0) < -60.0);
    CHECK(sideDb(fo, 1000.0) < -50.0);
    CHECK(std::fabs(midDb(fo, 500.0) + 20.0) < 0.05);
}

TEST(sipa_depth_harmonics_air_filters) {
    // DEPTH: a side click comes back 12 ms later in the side only
    Buf click = silence(0.5);
    click.ch[0][4800] = 0.5f;
    click.ch[1][4800] = -0.5f;
    const Buf d = run(info(), click, {{kDepth, 100.0}});
    INFO("DEPTH 100: echo at +12 ms L %.3f R %.3f (0.35 / -0.35)", d.ch[0][4800 + 576], d.ch[1][4800 + 576]);
    CHECK(std::fabs(d.ch[0][4800 + 576] - 0.35f) < 0.01 && std::fabs(d.ch[1][4800 + 576] + 0.35f) < 0.01);
    // HARMONIC WIDTH: a mid-only 3 kHz tone gains 9 kHz in the side, nothing in the mid
    const Buf mid = sine(3000.0, -10.0, 1.0);
    const Buf h = run(info(), mid, {{kHarmonicWidth, 100.0}});
    INFO("HARMONIC WIDTH 100 on a mono 3 kHz tone: side 9 kHz %.1f dB, mono sum 9 kHz %.1f dB", sideDb(h, 9000.0), midDb(h, 9000.0));
    CHECK(sideDb(h, 9000.0) > -50.0);
    CHECK(midDb(h, 9000.0) < -120.0);
    // AIR: side 16 kHz up about 6 dB, mid about 3 dB
    const Buf in = ms(16000.0, -20.0, 15000.0, -20.0);
    const Buf a = run(info(), in, {{kAir, 100.0}});
    INFO("AIR 100: side 15 kHz %+.2f dB, mid 16 kHz %+.2f dB", sideDb(a, 15000.0) + 20.0, midDb(a, 16000.0) + 20.0);
    CHECK(sideDb(a, 15000.0) + 20.0 > 5.0);
    CHECK(std::fabs(midDb(a, 16000.0) + 20.0 - 2.7) < 0.5);
    // side filters
    const Buf lo = ms(500.0, -20.0, 50.0, -20.0), hi = ms(500.0, -20.0, 15000.0, -20.0);
    const Buf hp = run(info(), lo, {{kHpfSide, 400.0}}), lp = run(info(), hi, {{kLpfSide, 2000.0}});
    INFO("HPF SIDE 400: 50 Hz side %.1f dB; LPF SIDE 2k: 15 kHz side %.1f dB; mid untouched %.2f", sideDb(hp, 50.0), sideDb(lp, 15000.0), midDb(hp, 500.0));
    CHECK(sideDb(hp, 50.0) < -55.0);
    CHECK(sideDb(lp, 15000.0) < -50.0);
    CHECK(std::fabs(midDb(hp, 500.0) + 20.0) < 0.05);
}

TEST(sipa_dynamic_width_modes_and_mono_check) {
    const Buf narrow = ms(500.0, -10.0, 1000.0, -40.0); // side 30 dB under the mid
    const Buf dw = run(info(), narrow, {{kDynWidth, 100.0}});
    INFO("DYNAMIC WIDTH 100 on a narrow mix: side %+.2f dB (max +6)", sideDb(dw, 1000.0) + 40.0);
    CHECK(std::fabs(sideDb(dw, 1000.0) + 40.0 - 6.0) < 0.3);
    const Buf in = ms(500.0, -20.0, 1000.0, -20.0);
    const Buf msm = run(info(), in, {{kStereoMode, kMidSide}}), so = run(info(), in, {{kStereoMode, kSideOnly}}), mo = run(info(), in, {{kStereoMode, kMonoMode}});
    const Buf mc = run(info(), in, {{kMonoCheck, 1.0}}), bal = run(info(), in, {{kMsBalance, -100.0}});
    INFO("MID/SIDE: L has mid %.2f / side %.1f, R side %.2f; SIDE ONLY mid %.1f; MONO side %.1f; MONO CHECK side %.1f; BALANCE -100 side %.1f",
         toneDb(msm, 500.0, 24000, -1, 0), toneDb(msm, 1000.0, 24000, -1, 0), toneDb(msm, 1000.0, 24000, -1, 1), midDb(so, 500.0), sideDb(mo, 1000.0),
         sideDb(mc, 1000.0), sideDb(bal, 1000.0));
    CHECK(std::fabs(toneDb(msm, 500.0, 24000, -1, 0) + 20.0) < 0.05 && toneDb(msm, 1000.0, 24000, -1, 0) < -100.0);
    CHECK(std::fabs(toneDb(msm, 1000.0, 24000, -1, 1) + 20.0) < 0.05);
    CHECK(midDb(so, 500.0) < -100.0);
    CHECK(sideDb(mo, 1000.0) < -100.0);
    CHECK(sideDb(mc, 1000.0) < -100.0);
    CHECK(sideDb(bal, 1000.0) < -100.0);
}

TEST(sipa_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-20s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
