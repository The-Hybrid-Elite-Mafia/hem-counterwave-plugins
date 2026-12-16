// HEM MixBond - engine tests: static curve, ballistics, AUTO release, side-chain HP / key, mix, fade, bypass, analog.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MixBondEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <functional>
#include <numbers>

using namespace hem;
using namespace hem::mixbond;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<MixBondEngine>(); };
        return p;
    }();
    return i;
}
using Settings = std::vector<std::pair<int, double>>;
// run with an optional side-chain and a hook called before each 256-sample block (time in seconds)
Buf runHook(const Buf& in, const Settings& s, const Buf* key, const std::function<void(MixBondEngine&, double)>& hook) {
    MixBondEngine e;
    rack::applyDefaults(info(), e);
    for (const auto& [i, v] : s) e.setParam(i, v);
    e.prepare(48000, 256, 2);
    Buf out = in;
    for (int s0 = 0; s0 < in.frames(); s0 += 256) {
        if (hook) hook(e, s0 / 48000.0);
        const int m = std::min(256, in.frames() - s0);
        const float* ip[2] = {in.ch[0].data() + s0, in.ch[1].data() + s0};
        float* op[2] = {out.ch[0].data() + s0, out.ch[1].data() + s0};
        if (key) {
            const float* sp[2] = {key->ch[0].data() + s0, key->ch[1].data() + s0};
            e.process(ip, op, 2, m, sp, 2);
        } else {
            e.process(ip, op, 2, m, nullptr, 0);
        }
    }
    return out;
}
double pk(const Buf& b, double t0, double t1) { return peakDb(b, static_cast<int>(t0 * 48000), static_cast<int>(t1 * 48000)); }
Buf burst(double f, double loudDb, double quietDb, double seconds, double on0, double on1) {
    Buf b = silence(seconds);
    const double a = std::pow(10.0, loudDb / 20.0), q = std::pow(10.0, quietDb / 20.0);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = i / 48000.0;
        const float v = static_cast<float>((t >= on0 && t < on1 ? a : q) * std::sin(2 * kPi * f * t));
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = v;
    }
    return b;
}
// time after `from` until the gain reduction falls below `below` dB
double recovery(const Buf& out, const Buf& in, double from, double below) {
    for (double t = from; t < 4.0; t += 0.005)
        if (pk(in, t, t + 0.005) - pk(out, t, t + 0.005) < below) return t - from;
    return 99.0;
}
} // namespace

TEST(mixbond_static_curve) {
    // 1 kHz at -3 dBFS, threshold -15 dBFS: 12 dB over -> 2:1 gives -9, 4:1 -12, 10:1 -13.8 dBFS
    const Buf in = sine(1000.0, -3.0, 1.5);
    const double want[3] = {-9.0, -12.0, -13.8};
    for (int r = 0; r < 3; ++r) {
        const Buf o = run(info(), in, {{kRatio, r}, {kRelease, kRel12}});
        INFO("ratio %s: steady output %.2f dBFS (want %.1f)", r == 0 ? "2:1" : r == 1 ? "4:1" : "10:1", pk(o, 1.0, 1.5), want[r]);
        CHECK(std::fabs(pk(o, 1.0, 1.5) - want[r]) < 0.4);
    }
    // well below the threshold nothing happens; THRESHOLD +15 = 0 dBFS
    const Buf q = sine(1000.0, -24.0, 1.0);
    CHECK(diffDb(q, run(info(), q, {})) < -90.0);
    const Buf o = run(info(), in, {{kThreshold, 15.0}});
    INFO("threshold knob +15 (0 dBFS): -3 dBFS sine comes out %.2f dBFS", pk(o, 0.5, 1.0));
    CHECK(std::fabs(pk(o, 0.5, 1.0) + 3.0) < 0.1);
}

TEST(mixbond_makeup_trim_comp_out) {
    const Buf q = sine(1000.0, -24.0, 1.0);
    const double mk = pk(run(info(), q, {{kMakeup, 4.0}}), 0.5, 1.0) - pk(q, 0.5, 1.0);
    const double tr = pk(run(info(), q, {{kTrim, -6.0}}), 0.5, 1.0) - pk(q, 0.5, 1.0);
    INFO("MAKEUP +4: %+.2f dB, OUTPUT TRIM -6: %+.2f dB", mk, tr);
    CHECK(std::fabs(mk - 4.0) < 0.02);
    CHECK(std::fabs(tr + 6.0) < 0.02);
    // COMP OUT: a loud signal passes untouched (makeup still applies)
    const Buf in = sine(1000.0, -3.0, 1.0);
    CHECK(diffDb(in, run(info(), in, {{kCompIn, 0.0}})) < -90.0);
}

TEST(mixbond_attack_times) {
    // a loud burst after quiet: the first 2 ms come through louder with 30 ms attack than with 0.1 ms
    const Buf in = burst(1000.0, -3.0, -40.0, 1.0, 0.5, 0.9);
    const double fast = pk(run(info(), in, {{kAttack, 0}}), 0.5, 0.502), slow = pk(run(info(), in, {{kAttack, 5}}), 0.5, 0.502);
    const double sF = pk(run(info(), in, {{kAttack, 0}}), 0.8, 0.9), sS = pk(run(info(), in, {{kAttack, 5}}), 0.8, 0.9);
    INFO("burst front: attack 0.1 ms %.1f dBFS, 30 ms %.1f dBFS; settled %.2f / %.2f", fast, slow, sF, sS);
    CHECK(slow - fast > 5.0); // the very first quarter-cycle gets through even at 0.1 ms, so ~6 dB is the physical gap
    CHECK(std::fabs(sF - sS) < 0.3);
}

TEST(mixbond_release_times_and_auto) {
    // recovery = time until the reduction is back under 3 dB (quiet part at -30 dBFS, well under the threshold)
    const Buf in = burst(1000.0, -3.0, -30.0, 4.0, 0.5, 1.5);
    double prev = 0.0;
    for (int r = kRel01; r <= kRel12; ++r) {
        const Buf o = run(info(), in, {{kRelease, r}, {kThreshold, -3.0}});
        const double t = recovery(o, in, 1.5, 3.0);
        INFO("release %.1f s: gain back within 3 dB after %.3f s", kReleaseS[r], t);
        CHECK(t > prev);
        prev = t;
    }
    // AUTO: a short hit lets go fast, a long loud passage is held longer (program dependent)
    const Buf shortHit = burst(1000.0, -3.0, -30.0, 4.0, 0.5, 0.52), longHit = burst(1000.0, -3.0, -30.0, 4.0, 0.5, 2.0);
    const double ts = recovery(run(info(), shortHit, {{kThreshold, -3.0}}), shortHit, 0.52, 3.0);
    const double tl = recovery(run(info(), longHit, {{kThreshold, -3.0}}), longHit, 2.0, 3.0);
    INFO("AUTO release: after a 20 ms hit %.3f s, after a 1.5 s loud passage %.3f s", ts, tl);
    CHECK(tl > 2.5 * ts);
    CHECK(ts < 0.5);
}

TEST(mixbond_sidechain_hp_and_external_key) {
    // a loud 40 Hz 808 under a quiet 1 kHz part: with SIDECHAIN HP at 300 Hz the 808 stops pumping the part
    Buf mix = sine(40.0, -4.0, 1.5);
    const Buf part = sine(1000.0, -24.0, 1.5);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < mix.frames(); ++i) mix.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] += part.ch[0][static_cast<std::size_t>(i)];
    const double off = toneDb(run(info(), mix, {}), 1000.0, 48000, 72000) - toneDb(mix, 1000.0, 48000, 72000);
    const double on = toneDb(run(info(), mix, {{kScHpf, 1.0}, {kScHpfFreq, 300.0}}), 1000.0, 48000, 72000) - toneDb(mix, 1000.0, 48000, 72000);
    INFO("1 kHz part under a loud 808: SC HP off %+.1f dB, SC HP 300 Hz %+.1f dB", off, on);
    CHECK(off < -6.0);
    CHECK(on > -1.0);
    // EXTERNAL SC: a quiet pad, the kick on the side-chain pushes it down; OFF ignores the key
    const Buf pad = sine(300.0, -20.0, 1.5);
    const Buf kick = burst(60.0, -2.0, -90.0, 1.5, 0.8, 1.1);
    const double ext = pk(runHook(pad, {{kExtSc, 1.0}}, &kick, {}), 1.0, 1.1) - pk(pad, 1.0, 1.1);
    const double intl = pk(runHook(pad, {}, &kick, {}), 1.0, 1.1) - pk(pad, 1.0, 1.1);
    INFO("pad while the side-chain kick plays: EXTERNAL SC ON %+.1f dB, OFF %+.1f dB", ext, intl);
    CHECK(ext < -6.0);
    CHECK(std::fabs(intl) < 0.05);
}

TEST(mixbond_mix_is_parallel) {
    const Buf in = sine(1000.0, -3.0, 1.0);
    CHECK(diffDb(in, run(info(), in, {{kMix, 0.0}})) < -200.0);
    const double wet = pk(run(info(), in, {}), 0.6, 1.0), half = pk(run(info(), in, {{kMix, 50.0}}), 0.6, 1.0);
    const double expect = 20.0 * std::log10(0.5 * (std::pow(10.0, -3.0 / 20.0) + std::pow(10.0, wet / 20.0)));
    INFO("MIX 50 %%: %.2f dBFS (half way in amplitude = %.2f)", half, expect);
    CHECK(std::fabs(half - expect) < 0.1);
}

TEST(mixbond_auto_fade) {
    const Buf in = sine(500.0, -20.0, 5.0);
    // FADE TIMER 2 s: ON at 1 s -> half way (equal power) at 2 s, silent from 3 s; OFF at 3.5 s fades back in by 5.5 s
    const Buf o = runHook(in, {{kFadeTime, 2.0}}, nullptr, [](MixBondEngine& e, double t) {
        e.setParam(kFade, t >= 1.0 && t < 3.5 ? 1.0 : 0.0);
    });
    const double before = pk(o, 0.5, 0.95) - pk(in, 0.5, 0.95), mid = pk(o, 1.99, 2.01) - pk(in, 1.99, 2.01), gone = pk(o, 3.05, 3.45);
    const double back = pk(o, 4.0, 4.02) - pk(in, 4.0, 4.02);
    INFO("fade: before %+.2f dB, half way %+.2f dB, after the timer %.1f dBFS, 0.5 s into the fade-in %+.2f dB", before, mid, gone, back);
    CHECK(std::fabs(before) < 0.01);
    CHECK(std::fabs(mid + 3.0) < 0.3);
    CHECK(gone < -120.0);
    CHECK(back > -9.0);
    CHECK(back < -6.0);
    CHECK(allFinite(o));
}

TEST(mixbond_master_bypass_exact_and_click_free) {
    const Buf in = sine(1000.0, -3.0, 1.0);
    const Buf o = runHook(in, {{kMakeup, 6.0}, {kAnalog, 1.0}}, nullptr, [](MixBondEngine& e, double t) { e.setParam(kMasterBypass, t >= 0.5 ? 1.0 : 0.0); });
    INFO("after MASTER BYPASS: max difference to the input %.1f dB", diffDb(in, o, 0, static_cast<int>(0.52 * 48000)));
    CHECK(diffDb(in, o, 0, static_cast<int>(0.52 * 48000)) < -200.0);
    // no jump bigger than the sine's own slope during the crossfade
    double maxStep = 0.0;
    for (int i = static_cast<int>(0.49 * 48000); i < static_cast<int>(0.53 * 48000); ++i)
        maxStep = std::max(maxStep, static_cast<double>(std::fabs(o.ch[0][static_cast<std::size_t>(i)] - o.ch[0][static_cast<std::size_t>(i - 1)])));
    const double sineStep = std::pow(10.0, -3.0 / 20.0) * 2.0 * kPi * 1000.0 / 48000.0;
    INFO("largest sample step in the crossfade %.4f (the sine alone %.4f)", maxStep, sineStep);
    CHECK(maxStep < 1.2 * sineStep);
}

TEST(mixbond_analog_colour) {
    const Buf q = sine(1000.0, -30.0, 1.0);
    const double quiet = pk(run(info(), q, {{kAnalog, 1.0}, {kThreshold, 15.0}}), 0.5, 1.0) - pk(q, 0.5, 1.0);
    const Buf in = sine(1000.0, -3.0, 1.0);
    const Buf off = run(info(), in, {{kThreshold, 15.0}}), on = run(info(), in, {{kAnalog, 1.0}, {kThreshold, 15.0}});
    const double h2off = toneDb(off, 2000.0, 24000, 48000), h2on = toneDb(on, 2000.0, 24000, 48000);
    const double h3on = toneDb(on, 3000.0, 24000, 48000);
    INFO("ANALOG: quiet level change %+.3f dB; -3 dBFS sine 2nd harmonic %.1f -> %.1f dBFS, 3rd %.1f dBFS", quiet, h2off, h2on, h3on);
    CHECK(std::fabs(quiet) < 0.05);
    CHECK(h2on > -70.0);
    CHECK(h2on < -30.0);
    CHECK(h2off < -110.0);
}

TEST(mixbond_real_song_no_clip_and_meters) {
    const Buf s = loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0);
    for (const auto& p : info().presets) {
        Settings st;
        for (const auto& [i, v] : p.values) st.emplace_back(i, v);
        const Buf o = run(info(), s, st);
        INFO("preset %s: peak %.1f dBFS (input %.1f)", p.name.c_str(), peakDb(o), peakDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < peakDb(s) + 10.5);
    }
    MixBondEngine e;
    rack::Telemetry t;
    rack::applyDefaults(info(), e);
    e.prepare(48000, 256, 2);
    const Buf o = run(info(), s, {{kThreshold, -10.0}}, 256, &e);
    e.publish(t);
    INFO("meters: GR %.1f dB, max %.1f dB, out L %.1f dBFS", t.get(kTGr), t.get(kTGrMax), t.get(kTOutL));
    CHECK(t.get(kTGrMax) > 1.0);
    CHECK(t.get(kTOutL) < 0.0);
    CHECK(t.get(kTOutL) > -60.0);
}
