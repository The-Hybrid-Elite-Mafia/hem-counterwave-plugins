// HEM Transient Shaper - engine tests: drum-style hits, plucks, a real drum clip and a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "TransientEngine.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::trans;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<TransientEngine>(); };
        return p;
    }();
    return i;
}
// a pluck / drum hit every `period` s: f Hz tone, 0.5 ms attack, decay time constant tau
Buf hits(double f, double dbfs, double seconds, double period = 0.5, double tau = 0.15) {
    Buf b = silence(seconds);
    const double a = std::pow(10.0, dbfs / 20.0);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = std::fmod(i / 48000.0, period);
        const float v = static_cast<float>(a * std::min(1.0, t / 0.0005) * std::exp(-t / tau) * std::sin(2 * kPi * f * t));
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = v;
    }
    return b;
}
double pk(const Buf& b, double t0, double t1) { return peakDb(b, static_cast<int>(t0 * 48000), static_cast<int>(t1 * 48000)); }
Buf drums() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(trans_defaults_are_bit_transparent) {
    const Buf s = drums();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: max difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -200.0);
}

TEST(trans_attack_lifts_and_cuts_the_front) {
    const Buf in = hits(220.0, -12.0, 2.0);
    const Buf base = run(info(), in, {});
    for (double a : {12.0, -12.0}) {
        const Buf o = run(info(), in, {{kAttack, a}});
        const double front = pk(o, 1.5, 1.51) - pk(base, 1.5, 1.51), tail = pk(o, 1.8, 1.9) - pk(base, 1.8, 1.9);
        INFO("ATTACK %+.0f dB: front of the hit %+.1f dB, tail %+.1f dB", a, front, tail);
        CHECK(front * a > 0.0);
        CHECK(std::fabs(front) > 6.0);
        CHECK(std::fabs(tail) < 1.5);
    }
}

TEST(trans_sustain_lifts_and_cuts_the_tail) {
    const Buf in = hits(220.0, -12.0, 2.0);
    const Buf base = run(info(), in, {});
    for (double s : {12.0, -12.0}) {
        const Buf o = run(info(), in, {{kSustain, s}});
        const double front = pk(o, 1.5, 1.505) - pk(base, 1.5, 1.505), tail = pk(o, 1.8, 1.9) - pk(base, 1.8, 1.9);
        INFO("SUSTAIN %+.0f dB: front %+.1f dB, tail %+.1f dB", s, front, tail);
        CHECK(tail * s > 0.0);
        CHECK(std::fabs(tail) > 6.0);
        CHECK(std::fabs(front) < 1.5);
    }
    // a steady tone is neither transient nor decaying: untouched
    const Buf tone = sine(440.0, -12.0, 1.0);
    const Buf o = run(info(), tone, {{kAttack, 20.0}, {kSustain, 20.0}});
    INFO("steady 440 Hz with ATTACK and SUSTAIN +20: %.2f dB (in -12)", toneDb(o, 440.0, 24000));
    CHECK(std::fabs(toneDb(o, 440.0, 24000) + 12.0) < 0.3);
}

TEST(trans_level_independent) {
    // the same hit 24 dB quieter gets the same shaping
    std::vector<double> d;
    for (double lvl : {-6.0, -30.0}) {
        const Buf in = hits(220.0, lvl, 2.0);
        d.push_back(pk(run(info(), in, {{kAttack, 12.0}}), 1.5, 1.51) - pk(in, 1.5, 1.51));
    }
    INFO("ATTACK +12 on a -6 dBFS hit %+.2f dB, on a -30 dBFS hit %+.2f dB", d[0], d[1]);
    CHECK(std::fabs(d[0] - d[1]) < 0.5);
}

TEST(trans_mode_sensitivity_mix_width) {
    const Buf in = hits(220.0, -12.0, 2.0);
    const Buf base = run(info(), in, {});
    auto front = [&](const Buf& o) { return pk(o, 1.5, 1.51) - pk(base, 1.5, 1.51); };
    auto tail = [&](const Buf& o) { return pk(o, 1.8, 1.9) - pk(base, 1.8, 1.9); };
    const Buf tOnly = run(info(), in, {{kAttack, 12.0}, {kSustain, 12.0}, {kMode, kTransient}});
    const Buf sOnly = run(info(), in, {{kAttack, 12.0}, {kSustain, 12.0}, {kMode, kSustainOnly}});
    INFO("MODE TRANSIENT: front %+.1f tail %+.1f | MODE SUSTAIN: front %+.1f tail %+.1f", front(tOnly), tail(tOnly), front(sOnly), tail(sOnly));
    CHECK(front(tOnly) > 6.0);
    CHECK(std::fabs(tail(tOnly)) < 1.5);
    CHECK(tail(sOnly) > 6.0);
    CHECK(std::fabs(front(sOnly)) < 1.5);
    // SENSITIVITY: a soft-edged pluck (20 ms attack) reads as a transient only at high sensitivity
    Buf soft = silence(2.0);
    for (int i = 0; i < soft.frames(); ++i) {
        const double t = std::fmod(i / 48000.0, 0.5);
        soft.ch[0][static_cast<std::size_t>(i)] = soft.ch[1][static_cast<std::size_t>(i)] =
            static_cast<float>(0.25 * std::min(1.0, t / 0.02) * std::exp(-t / 0.2) * std::sin(2 * kPi * 330 * t));
    }
    const double lo = pk(run(info(), soft, {{kAttack, 12.0}, {kSensitivity, 0.0}}), 1.5, 1.53) - pk(soft, 1.5, 1.53);
    const double hi = pk(run(info(), soft, {{kAttack, 12.0}, {kSensitivity, 100.0}}), 1.5, 1.53) - pk(soft, 1.5, 1.53);
    INFO("soft pluck, ATTACK +12: sensitivity 0 %+.1f dB, sensitivity 100 %+.1f dB", lo, hi);
    CHECK(hi - lo > 4.0);
    // MIX 50 %: half way (in amplitude) between dry and shaped
    const Buf full = run(info(), in, {{kAttack, 12.0}}), half = run(info(), in, {{kAttack, 12.0}, {kMix, 50.0}});
    const double gFull = std::pow(10.0, front(full) / 20.0), gHalf = std::pow(10.0, front(half) / 20.0);
    INFO("MIX: 100 %% front x%.2f, 50 %% front x%.2f", gFull, gHalf);
    CHECK(std::fabs(gHalf - 0.5 * (1.0 + gFull)) < 0.15);
    CHECK(diffDb(in, run(info(), in, {{kAttack, 12.0}, {kMix, 0.0}})) < -200.0);
    // WIDTH: 0 % = mono, 200 % = side doubled
    Buf st = sine(500.0, -12.0, 1.0);
    for (int i = 0; i < st.frames(); ++i) st.ch[1][static_cast<std::size_t>(i)] *= 0.5f;
    auto side = [](const Buf& b) {
        Buf s = b;
        for (int i = 0; i < b.frames(); ++i) s.ch[0][static_cast<std::size_t>(i)] = 0.5f * (b.ch[0][static_cast<std::size_t>(i)] - b.ch[1][static_cast<std::size_t>(i)]);
        return toneDb(s, 500.0, 12000);
    };
    const double s100 = side(run(info(), st, {})), s0 = side(run(info(), st, {{kWidth, 0.0}})), s200 = side(run(info(), st, {{kWidth, 200.0}}));
    INFO("side level: WIDTH 100 %% %.1f dB, 0 %% %.1f dB, 200 %% %.1f dB", s100, s0, s200);
    CHECK(s0 < -100.0);
    CHECK(std::fabs(s200 - s100 - 6.02) < 0.1);
}

TEST(trans_external_detection_and_hpf) {
    // a steady pad; drum hits only on the side-chain: EXT makes the pad pump with the drums
    const Buf pad = sine(300.0, -12.0, 2.0);
    const Buf key = hits(150.0, -6.0, 2.0);
    auto runSide = [&](const std::vector<std::pair<int, double>>& s) {
        TransientEngine e;
        rack::applyDefaults(info(), e);
        for (const auto& [i, v] : s) e.setParam(i, v);
        e.prepare(48000, 256, 2);
        Buf out = pad;
        for (int s0 = 0; s0 < pad.frames(); s0 += 256) {
            const int m = std::min(256, pad.frames() - s0);
            const float* ip[2] = {pad.ch[0].data() + s0, pad.ch[1].data() + s0};
            const float* sp[2] = {key.ch[0].data() + s0, key.ch[1].data() + s0};
            float* op[2] = {out.ch[0].data() + s0, out.ch[1].data() + s0};
            e.process(ip, op, 2, m, sp, 2);
        }
        return out;
    };
    const Buf intl = runSide({{kAttack, 12.0}}), ext = runSide({{kAttack, 12.0}, {kDetection, kExt}});
    INFO("pad, ATTACK +12: INT front %.1f dB, EXT (drums on the side-chain) front %.1f dB (pad alone %.1f)", pk(intl, 1.5, 1.51), pk(ext, 1.5, 1.51),
         pk(pad, 1.5, 1.51));
    CHECK(std::fabs(pk(intl, 1.5, 1.51) - pk(pad, 1.5, 1.51)) < 0.5);
    CHECK(pk(ext, 1.5, 1.51) - pk(pad, 1.5, 1.51) > 6.0);
    // HPF: a kick (50 Hz hit) under a steady hi-hat bed: with the detector high-passed at 400 Hz the kick no longer
    // triggers, so the boost on the kick's front falls away
    Buf mix = hits(50.0, -6.0, 2.0, 0.5, 0.1);
    const Buf hat = sine(6000.0, -24.0, 2.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < mix.frames(); ++i) mix.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] += hat.ch[0][static_cast<std::size_t>(i)];
    const double noHp = pk(run(info(), mix, {{kAttack, 12.0}}), 1.5, 1.52) - pk(mix, 1.5, 1.52);
    const double hp = pk(run(info(), mix, {{kAttack, 12.0}, {kHpf, 1.0}, {kHpfFreq, 400.0}}), 1.5, 1.52) - pk(mix, 1.5, 1.52);
    INFO("kick front with ATTACK +12: detector full-range %+.1f dB, detector HPF 400 Hz %+.1f dB", noHp, hp);
    CHECK(noHp - hp > 4.0);
}

TEST(trans_meters) {
    TransientEngine e;
    rack::applyDefaults(info(), e);
    e.setParam(kAttack, 12.0);
    e.prepare(48000, 256, 2);
    const Buf tone = sine(1000.0, -18.0, 1.0);
    run(info(), tone, {}, 256, &e);
    rack::Telemetry t;
    e.publish(t);
    INFO("-18 dBFS sine: VU in %.2f, out %.2f (0 VU = -18 dBFS peak)", t.get(kTInVu), t.get(kTOutVu));
    CHECK(std::fabs(t.get(kTInVu)) < 0.2f);
    const Buf h = hits(220.0, -12.0, 1.0);
    TransientEngine e2;
    rack::applyDefaults(info(), e2);
    e2.setParam(kAttack, 12.0);
    e2.prepare(48000, 256, 2);
    float maxG = -99;
    for (int s0 = 0; s0 < h.frames(); s0 += 64) {
        const float* ip[2] = {h.ch[0].data() + s0, h.ch[1].data() + s0};
        std::vector<float> l(64), r(64);
        float* op[2] = {l.data(), r.data()};
        e2.process(ip, op, 2, 64, nullptr, 0);
        e2.publish(t);
        maxG = std::max(maxG, t.get(kTGain));
    }
    INFO("TRANSIENT RESPONSE meter peak on hits with ATTACK +12: %+.1f dB (hold %+.1f)", maxG, t.get(kTGainHold));
    CHECK(maxG > 8.0);
    CHECK(maxG <= 12.01f);
}

TEST(trans_presets_on_real_audio) {
    const Buf d = drums();
    const Buf s = loop(readWav(dataPath("real_suno/fyi_roll_clean_7.0-9.0s.wav")), 3.0);
    for (const auto& p : presets()) {
        const Buf od = run(info(), d, p.values), os = run(info(), s, p.values);
        INFO("%-24s drums: peak %+.1f -> %+.1f dB | song level %.1f -> %.1f dB", p.name.c_str(), peakDb(d), peakDb(od), rmsDb(s), rmsDb(os));
        CHECK(allFinite(od));
        CHECK(allFinite(os));
    }
}
