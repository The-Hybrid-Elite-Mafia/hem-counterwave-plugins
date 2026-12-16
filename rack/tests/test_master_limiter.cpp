// HEM Master Limiter - engine tests: every control measured on test signals and real song clips.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterLimiterEngine.h"
#include "RackTestUtil.h"
#include "dsp/Oversampler.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::mlim;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<MasterLimiterEngine>(); };
        return p;
    }();
    return i;
}
double truePeakDb(const Buf& b, int from = 0) {
    double m = 0;
    for (const auto& c : b.ch) {
        dsp::TruePeak t;
        for (int i = 0; i < b.frames(); ++i) {
            const double v = t.tick(c[static_cast<std::size_t>(i)]);
            if (i >= from + dsp::TruePeak::kDelay) m = std::max(m, v);
        }
    }
    return 20 * std::log10(m + 1e-30);
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_roll_clean_7.0-9.0s.wav")), 4.0); }
// level (dB) of a quiet 500 Hz tone in a window of the output; a 12 dB louder 1 kHz burst starts at `burst` s
Buf burstSignal(double burstStart, double burstLen) {
    Buf q = sine(500.0, -30.0, 2.0);
    const Buf b = sine(1000.0, 0.0, 2.0);
    for (int c = 0; c < 2; ++c)
        for (int i = static_cast<int>(burstStart * 48000); i < static_cast<int>((burstStart + burstLen) * 48000); ++i)
            q.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] += b.ch[0][static_cast<std::size_t>(i)];
    return q;
}
} // namespace

TEST(mlim_defaults_hold_the_ceiling_on_a_real_song) {
    const Buf in = gain(song(), 6.0); // pushed 6 dB hot so it would clip
    const Buf out = run(info(), in, {});
    const int lat = [] { MasterLimiterEngine e; rack::applyDefaults(info(), e); e.prepare(48000, 256, 2); return e.latencySamples(); }();
    INFO("song +6 dB: input peak %.2f dBFS -> output sample peak %.2f, true peak %.2f dBTP (ceiling -1.0); latency %d", peakDb(in),
         peakDb(out, lat), truePeakDb(out, lat), lat);
    CHECK(peakDb(out, lat) <= -1.0 + 1e-6);
    CHECK(truePeakDb(out, lat) <= -0.85);
    CHECK(allFinite(out));
}

TEST(mlim_threshold_and_ceiling) {
    const Buf in = song();
    for (double th : {0.0, -6.0, -12.0}) {
        for (double ce : {-1.0, -3.0}) {
            const Buf out = run(info(), in, {{kThreshold, th}, {kCeiling, ce}});
            const double loud = rmsDb(out, 4800) - rmsDb(in, 4800);
            INFO("threshold %+.0f, ceiling %.0f: output peak %.2f dBFS, loudness change %+.2f dB", th, ce, peakDb(out, 2000), loud);
            CHECK(peakDb(out, 2000) <= ce + 1e-6);
            if (th <= -6.0) CHECK(peakDb(out, 2000) > ce - 0.3); // driven: peaks sit on the ceiling
        }
    }
    const double l0 = rmsDb(run(info(), in, {{kThreshold, -3.0}})), l1 = rmsDb(run(info(), in, {{kThreshold, -12.0}}));
    INFO("threshold -3 -> -12: %+.2f dB louder", l1 - l0);
    CHECK(l1 - l0 > 2.0);
}

TEST(mlim_true_peak_catches_intersample_overs) {
    // fs/4 sine at 45 degrees: samples read 3 dB under the true peak
    Buf in = silence(1.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < in.frames(); ++i) in.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = static_cast<float>(0.99 * std::sin(1.5707963 * i + 0.7853982));
    const Buf on = run(info(), in, {{kOversampling, 0}, {kTruePeak, 1}, {kMode, kTransparent}});
    const Buf off = run(info(), in, {{kOversampling, 0}, {kTruePeak, 0}, {kMode, kTransparent}});
    INFO("fs/4 test tone, ceiling -1 dBTP, 1x: TRUE PEAK on -> %.2f dBTP, off -> %.2f dBTP", truePeakDb(on, 4800), truePeakDb(off, 4800));
    CHECK(truePeakDb(on, 4800) <= -0.9);
    CHECK(truePeakDb(off, 4800) > -0.5); // inter-sample overs pass when only sample peaks are watched
}

TEST(mlim_lookahead_release_and_release_mode) {
    const Buf in = burstSignal(1.0, 0.3);
    const int at = 48000; // burst start (output is latency-compensated below)
    const auto quietBefore = [&](const Buf& o, int lat, double msBefore) {
        const int s = at + lat - static_cast<int>(msBefore * 48) - 96;
        return toneDb(o, 500.0, s, s + 96);
    };
    for (double la : {1.0, 10.0}) {
        MasterLimiterEngine e;
        rack::applyDefaults(info(), e);
        e.setParam(kLookahead, la);
        e.setParam(kThreshold, -12.0);
        e.prepare(48000, 256, 2);
        const Buf o = run(info(), in, {}, 256, &e);
        const double before = quietBefore(o, e.latencySamples(), 4.0) - (-30.0 + 12.0);
        INFO("lookahead %.0f ms: the quiet tone 4 ms before the burst is moved %+.2f dB", la, before);
        if (la > 5) CHECK(before < -3.0);
        else CHECK(std::fabs(before) < 0.2);
    }
    // release: time for the quiet tone to come back within 1 dB after the burst
    const auto recovery = [&](std::vector<std::pair<int, double>> s) {
        MasterLimiterEngine e;
        rack::applyDefaults(info(), e);
        e.setParam(kThreshold, -12.0);
        for (auto [k, v] : s) e.setParam(k, v);
        e.prepare(48000, 256, 2);
        const Buf o = run(info(), in, {}, 256, &e);
        const double steady = toneDb(o, 500.0, 24000, 43200);
        const int end = static_cast<int>(1.3 * 48000) + e.latencySamples();
        for (int ms = 0; ms < 650; ms += 5) {
            const int s0 = end + ms * 48 + 480;
            if (toneDb(o, 500.0, s0, s0 + 480) > steady - 1.0) return ms;
        }
        return 999;
    };
    const int r50 = recovery({{kRelease, 50.0}, {kReleaseMode, kFast}}), r500 = recovery({{kRelease, 500.0}, {kReleaseMode, kFast}});
    const int fast = recovery({{kRelease, 200.0}, {kReleaseMode, kFast}}), slow = recovery({{kRelease, 200.0}, {kReleaseMode, kSlow}});
    const int autoR = recovery({{kRelease, 200.0}, {kReleaseMode, kAuto}});
    INFO("recovery after a 12 dB burst: release 50 ms %d ms, 500 ms %d ms; at 200 ms: FAST %d, AUTO %d, SLOW %d ms", r50, r500, fast, autoR, slow);
    CHECK(r50 < r500);
    CHECK(fast < autoR && autoR < slow);
}

TEST(mlim_characters_modes_and_link_change_the_sound) {
    const Buf in = song();
    const Buf base = run(info(), in, {{kThreshold, -8.0}});
    for (int ch = 1; ch <= 4; ++ch) {
        const Buf o = run(info(), in, {{kThreshold, -8.0}, {kCharacter, ch}});
        INFO("character %s vs CLEAN: difference %.1f dB, loudness %+.2f dB, peak %.2f", info().params[kCharacter].items[static_cast<std::size_t>(ch)].c_str(),
             diffDb(base, o), rmsDb(o) - rmsDb(base), peakDb(o, 2000));
        CHECK(diffDb(base, o) > -40.0);
        CHECK(peakDb(o, 2000) <= -1.0 + 1e-6);
    }
    const double loud = rmsDb(run(info(), in, {{kThreshold, -8.0}, {kMode, kLoud}})) - rmsDb(base);
    INFO("LOUD vs BRICKWALL: %+.2f dB", loud);
    CHECK(loud > 0.3);
    // analog colour on a clean sine under the ceiling
    const Buf s = sine(200.0, -4.0, 1.0);
    const Buf a = run(info(), s, {{kCharacter, kAnalog}}), c = run(info(), s, {});
    const double ha = toneDb(a, 600.0, 4800) - toneDb(a, 200.0, 4800), hc = toneDb(c, 600.0, 4800) - toneDb(c, 200.0, 4800);
    INFO("200 Hz at -4 dBFS: 3rd harmonic CLEAN %.1f dB, ANALOG %.1f dB", hc, ha);
    CHECK(hc < -90.0);
    CHECK(ha > -50.0);
    // link: loud left, quiet right tone
    Buf st = sine(100.0, 0.0, 1.0);
    const Buf r = sine(3000.0, -20.0, 1.0);
    st.ch[1] = r.ch[0];
    const auto rightTone = [&](int link) { return toneDb(run(info(), st, {{kLink, link}, {kThreshold, -6.0}}), 3000.0, 9600, -1, 1); };
    const double linked = rightTone(kLinked), unlinked = rightTone(kSide), mid = rightTone(kMid);
    INFO("quiet right-channel tone (-20) with a loud left: L/R linked %.2f, SIDE (unlinked) %.2f, MID %.2f dB", linked, unlinked, mid);
    CHECK(linked < -20.5);
    CHECK(unlinked > -14.5); // only the 6 dB drive, no reduction
    CHECK(std::fabs(mid - linked) > 0.5);
}

TEST(mlim_oversampling_cuts_aliasing_and_sets_latency) {
    const Buf in = sine(7000.0, 0.0, 1.0);
    double alias[4];
    for (int k = 0; k < 4; ++k) {
        const Buf o = run(info(), in, {{kThreshold, -12.0}, {kCharacter, kAggressive}, {kOversampling, k}});
        alias[k] = toneDb(o, 13000.0, 9600) - toneDb(o, 7000.0, 9600); // 5th harmonic (35 kHz) folds to 13 kHz
        MasterLimiterEngine e;
        rack::applyDefaults(info(), e);
        e.setParam(kOversampling, k);
        e.prepare(48000, 256, 2);
        Buf imp = silence(0.2);
        imp.ch[0][100] = imp.ch[1][100] = 0.25f;
        const Buf oi = run(info(), imp, {}, 256, &e);
        int pk = 0;
        for (int i = 0; i < oi.frames(); ++i)
            if (std::fabs(oi.ch[0][static_cast<std::size_t>(i)]) > std::fabs(oi.ch[0][static_cast<std::size_t>(pk)])) pk = i;
        INFO("%dx: alias at 13 kHz %.1f dB; reported latency %d, impulse arrives after %d", 1 << k, alias[k], e.latencySamples(), pk - 100);
        CHECK(pk - 100 == e.latencySamples());
    }
    CHECK(alias[3] < alias[0] - 20.0);
}

TEST(mlim_gains_dither_and_meters) {
    const Buf q = sine(1000.0, -30.0, 1.0);
    CHECK_NEAR(toneDb(run(info(), q, {{kInGain, 6.0}}), 1000.0, 9600) - (-30.0), 6.0, 0.05);
    CHECK_NEAR(toneDb(run(info(), q, {{kOutGain, -6.0}}), 1000.0, 9600) - (-30.0), -6.0, 0.05);
    // dither: silence stays digital zero without, gets a TPDF floor with; 16-bit output sits on the 16-bit grid
    const Buf z = silence(0.5);
    const Buf nd = run(info(), z, {});
    const Buf d16 = run(info(), z, {{kDither, 1}, {kBitDepth, 0}});
    const Buf d24 = run(info(), z, {{kDither, 1}, {kBitDepth, 2}});
    INFO("silence: no dither %.1f dBFS RMS, 16-bit dither %.1f, 24-bit dither %.1f", rmsDb(nd), rmsDb(d16), rmsDb(d24));
    CHECK(rmsDb(nd) < -200.0);
    CHECK(rmsDb(d16) > -104.0 && rmsDb(d16) < -94.0);
    CHECK(rmsDb(d24) < rmsDb(d16) - 40.0);
    const Buf s16 = run(info(), q, {{kDither, 1}, {kBitDepth, 0}});
    bool grid = true;
    for (float x : s16.ch[0]) grid = grid && std::fabs(x * 32768.0 - std::round(x * 32768.0)) < 1e-3;
    CHECK(grid);
    // meters: GR reads what the limiter does
    MasterLimiterEngine e;
    rack::applyDefaults(info(), e);
    e.setParam(kThreshold, -10.0);
    e.prepare(48000, 256, 2);
    const Buf s = sine(1000.0, -3.0, 1.5);
    const Buf o = run(info(), s, {}, 256, &e);
    rack::Telemetry t;
    e.publish(t);
    const double gr = -3.0 + 10.0 - toneDb(o, 1000.0, 48000);
    INFO("-3 dBFS sine, threshold -10: measured reduction %.2f dB, GR meter %.2f dB, out meter %.2f dBTP, in VU %.2f", gr, t.get(kTGr), t.get(kTOutL), t.get(kTInVu));
    CHECK_NEAR(t.get(kTGr), gr, 0.3);
    CHECK_NEAR(t.get(kTOutL), -1.0, 0.2);
    CHECK_NEAR(t.get(kTInVu), -3.0, 0.3);
}

TEST(mlim_presets_on_real_song) {
    const Buf in = song();
    for (const auto& p : presets()) {
        const Buf o = run(info(), in, p.values);
        CHECK(allFinite(o));
        double ce = -1.0;
        for (auto [k, v] : p.values)
            if (k == kCeiling) ce = v;
        INFO("preset %-18s loudness %+.2f dB, peak %.2f dBFS (ceiling %.1f)", p.name.c_str(), rmsDb(o) - rmsDb(in), peakDb(o, 4000), ce);
        CHECK(peakDb(o, 4000) <= ce + 0.01);
    }
}
