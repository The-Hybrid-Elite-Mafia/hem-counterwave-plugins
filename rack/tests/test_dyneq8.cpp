// HEM Dynamic EQ 8 - engine tests: defaults transparent, each band its own THRESH / RATIO, KNEE, UPWARD, PEAK vs RMS,
// EXT KEY ducks from the side-chain, ACTIVE off = static EQ, faders, BYPASS exact, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq8Engine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::dyneq8;
using namespace hem::rtest;

namespace {
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<DynEq8Engine>(); };
        return p;
    }();
    return i;
}
std::vector<std::pair<int, double>> only(int band, std::vector<std::pair<int, double>> more) {
    std::vector<std::pair<int, double>> s;
    for (int b = 0; b < 8; ++b)
        if (b != band) s.push_back({bandOn(b), 0.0});
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
double gainAt(double f, double level, const std::vector<std::pair<int, double>>& s) {
    const Buf in = sine(f, level, 1.0);
    const Buf o = run(info(), in, s);
    return toneDb(o, f, 24000) - toneDb(in, f, 24000);
}
// run with a side-chain key (block-wise, as the processor does)
Buf runKey(const Buf& in, const Buf& key, const std::vector<std::pair<int, double>>& s) {
    DynEq8Engine e;
    e.prepare(48000.0, 256, 2);
    rack::applyDefaults(info(), e);
    for (auto [k, v] : s) e.setParam(k, v);
    Buf o = in;
    for (int i = 0; i < in.frames(); i += 256) {
        const int n = std::min(256, in.frames() - i);
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(i)], &in.ch[1][static_cast<std::size_t>(i)]};
        const float* kp[2] = {&key.ch[0][static_cast<std::size_t>(i)], &key.ch[1][static_cast<std::size_t>(i)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(i)], &o.ch[1][static_cast<std::size_t>(i)]};
        e.process(ip, op, 2, n, kp, 2);
    }
    return o;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(dyneq8_defaults_are_transparent) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB", diffDb(s, o));
    CHECK(diffDb(s, o) < -120.0);
}

TEST(dyneq8_each_band_has_its_own_threshold_and_ratio) {
    // two bands on two tones; only the band whose THRESH is under its tone acts
    Buf in = sine(200.0, -12.0, 1.0);
    const Buf hi = sine(4000.0, -12.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < in.ch[0].size(); ++i) in.ch[static_cast<std::size_t>(c)][i] += hi.ch[static_cast<std::size_t>(c)][i];
    std::vector<std::pair<int, double>> s;
    for (int b = 0; b < 8; ++b)
        if (b != 2 && b != 5) s.push_back({bandOn(b), 0.0});
    s.insert(s.end(), {{bandFreq(2), 200.0}, {bandThr(2), -32.0}, {bandRatio(2), 5.0}, {bandFreq(5), 4000.0}, {bandThr(5), -6.0}, {bandRatio(5), 5.0}});
    const Buf o = run(info(), in, s);
    const double g2 = toneDb(o, 200.0, 24000) - toneDb(in, 200.0, 24000), g5 = toneDb(o, 4000.0, 24000) - toneDb(in, 4000.0, 24000);
    INFO("200 Hz (band 3, THRESH -32, 5:1): %+.2f dB (curve -16);  4 kHz (band 6, THRESH -6): %+.2f dB", g2, g5);
    CHECK(std::fabs(g2 + 16.0) < 1.2);
    CHECK(std::fabs(g5) < 0.3);
}

TEST(dyneq8_knee_softens_the_start) {
    const auto s = [](double knee) { return only(4, {{bandFreq(4), 1000.0}, {bandThr(4), -20.0}, {bandRatio(4), 4.0}, {kKnee, knee}}); };
    // a soft knee starts before the threshold: a tone 2 dB under it is left alone by a hard knee, gently cut by a
    // 12 dB knee (0.75 x 4^2 / 24 = 0.5 dB); 2 dB over: hard 1.5 dB, soft 0.75 x 8^2 / 24 = 2.0 dB
    const double hardU = gainAt(1000.0, -22.0, s(0.0)), softU = gainAt(1000.0, -22.0, s(12.0));
    const double hardO = gainAt(1000.0, -18.0, s(0.0)), softO = gainAt(1000.0, -18.0, s(12.0));
    INFO("4:1, 2 dB under THRESH: KNEE 0 %+.2f dB, KNEE 12 %+.2f dB;  2 dB over: KNEE 0 %+.2f, KNEE 12 %+.2f", hardU, softU, hardO, softO);
    CHECK(std::fabs(hardU) < 0.1);
    CHECK(std::fabs(softU + 0.5) < 0.25);
    CHECK(std::fabs(hardO + 1.5) < 0.4);
    CHECK(std::fabs(softO + 2.0) < 0.4);
}

TEST(dyneq8_upward_mode_lifts) {
    const double m = gainAt(1000.0, -20.0, only(4, {{bandFreq(4), 1000.0}, {bandThr(4), -28.0}, {bandRatio(4), 2.0}, {kMode, kUpward}}));
    INFO("UPWARD, 8 dB over at 2:1: %+.2f dB (want +4)", m);
    CHECK(std::fabs(m - 4.0) < 0.8);
}

TEST(dyneq8_peak_reacts_more_than_rms_on_hits) {
    // short 4 kHz bursts: the peak detector sees their full height, RMS a fraction
    Buf in = silence(1.5);
    for (int i = 0; i < in.frames(); ++i) {
        const double t = i / 48000.0;
        const double x = std::fmod(t, 0.25) < 0.004 ? 0.5 * std::sin(2 * 3.14159265358979 * 4000 * t) : 0.0;
        in.ch[0][static_cast<std::size_t>(i)] = in.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(x);
    }
    const auto s = [](int det) { return only(5, {{bandFreq(5), 4000.0}, {bandThr(5), -14.0}, {bandRatio(5), 8.0}, {kAttack, 0.1}, {kDetect, det}}); };
    const Buf p = run(info(), in, s(0)), r = run(info(), in, s(1));
    INFO("4 ms bursts 8 dB over THRESH: level out PEAK %.2f dB, RMS %.2f dB (in %.2f)", rmsDb(p, 24000), rmsDb(r, 24000), rmsDb(in, 24000));
    CHECK(rmsDb(p, 24000) < rmsDb(r, 24000) - 1.5);
}

TEST(dyneq8_ext_key_ducks_from_the_side_chain) {
    const Buf main = sine(1500.0, -12.0, 2.0);
    Buf key = silence(2.0);
    const Buf voice = sine(1500.0, -10.0, 2.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 48000; i < 96000; ++i) key.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = voice.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
    const auto s = only(4, {{bandFreq(4), 1500.0}, {bandThr(4), -30.0}, {bandRatio(4), 4.0}, {kDetect, 2}});
    const Buf o = runKey(main, key, s);
    const double quiet = toneDb(o, 1500.0, 24000, 46000) - toneDb(main, 1500.0, 24000, 46000);
    const double ducked = toneDb(o, 1500.0, 72000, 94000) - toneDb(main, 1500.0, 72000, 94000);
    const Buf noKey = run(info(), main, s);
    INFO("EXT KEY: main 1.5 kHz while the key is silent %+.2f dB, while the key plays %+.2f dB (curve -15), no key at all %+.2f dB", quiet, ducked,
         toneDb(noKey, 1500.0, 24000) - toneDb(main, 1500.0, 24000));
    CHECK(std::fabs(quiet) < 0.2);
    CHECK(std::fabs(ducked + 15.0) < 1.5);
    CHECK(std::fabs(toneDb(noKey, 1500.0, 24000) - toneDb(main, 1500.0, 24000)) < 0.2);
}

TEST(dyneq8_active_off_keeps_the_static_eq) {
    const auto s = only(4, {{bandFreq(4), 1000.0}, {bandGain(4), 5.0}, {bandThr(4), -40.0}, {bandRatio(4), 4.0}});
    auto off = s;
    off.push_back({kActive, 0});
    const double on = gainAt(1000.0, -12.0, s), st = gainAt(1000.0, -12.0, off);
    INFO("GAIN +5 with dynamics (28 dB over at 4:1): ACTIVE %+.2f dB, ACTIVE off %+.2f dB", on, st);
    CHECK(std::fabs(st - 5.0) < 0.2);
    CHECK(on < -10.0);
}

TEST(dyneq8_faders_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {{kInput, -6.0}});
    const Buf by = run(info(), s, {{kInput, 9.0}, {bandGain(3), 9.0}, {bandThr(3), -40.0}, {kBypass, 1.0}});
    INFO("INPUT -6: level change %+.2f dB; BYPASS with everything set: largest difference %.1f dB", rmsDb(o) - rmsDb(s), diffDb(s, by));
    CHECK(std::fabs(rmsDb(o) - rmsDb(s) + 6.0) < 0.05);
    CHECK(diffDb(s, by) < -200.0);
}

TEST(dyneq8_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-24s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
