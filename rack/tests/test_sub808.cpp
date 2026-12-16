// HEM Sub-Bass & 808 Architect - engine tests: every section measured on test tones, 808-style hits and a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "Sub808Engine.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <complex>
#include <numbers>

using namespace hem;
using namespace hem::sub808;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<Sub808Engine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_roll_clean_7.0-9.0s.wav")), 4.0); }
// an 808 hit every `period` s: sine at f with a 2 ms attack and an exponential decay (time constant tau)
Buf hits808(double f, double dbfs, double seconds, double period = 0.5, double tau = 0.25) {
    Buf b = silence(seconds);
    const double a = std::pow(10.0, dbfs / 20.0);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = std::fmod(i / 48000.0, period);
        const double e = std::min(1.0, t / 0.002) * std::exp(-t / tau);
        const float v = static_cast<float>(a * e * std::sin(2 * kPi * f * t));
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = v;
    }
    return b;
}
// phase (degrees) of the f component of one channel, relative to a sine starting at sample 0
double phaseDeg(const Buf& b, double f, int ch, int from, int to) {
    std::complex<double> acc = 0;
    for (int i = from; i < to; ++i) acc += static_cast<double>(b.ch[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i)]) * std::polar(1.0, -2 * kPi * f * i / 48000.0);
    // a sine is cos shifted by -90 deg
    return std::arg(acc) * 180.0 / kPi + 90.0;
}
double wrap(double d) {
    while (d > 180) d -= 360;
    while (d < -180) d += 360;
    return d;
}
// run with a prepared engine we can ask questions afterwards
struct Runner {
    Sub808Engine e;
    explicit Runner(const std::vector<std::pair<int, double>>& s, int ch = 2) {
        rack::applyDefaults(info(), e);
        for (const auto& [i, v] : s) e.setParam(i, v);
        e.prepare(48000, 256, ch);
    }
    Buf run(const Buf& in) { return rtest::run(info(), in, {}, 256, &e); }
};
// a neutral setting: no low-cut, no clip, drive at its cleanest, flat character (CLEAN 808 lifts the note 1.5 dB)
const std::vector<std::pair<int, double>> kNeutral = {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kDrive, -12.0}, {kCharacter, kCustom}};
} // namespace

TEST(sub808_neutral_settings_keep_every_frequency_level) {
    // sub band + rest are a Linkwitz-Riley pair (flat magnitude): with the drive at its cleanest nothing changes level
    Buf in = sine(35.0, -20.0, 1.5);
    for (double f : {70.0, 120.0, 180.0, 400.0, 2000.0, 9000.0}) {
        const Buf t = sine(f, -20.0, 1.5);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < in.frames(); ++i) in.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] += t.ch[0][static_cast<std::size_t>(i)];
    }
    const Buf out = run(info(), in, kNeutral);
    for (double f : {35.0, 70.0, 120.0, 180.0, 400.0, 2000.0, 9000.0}) {
        const double d = toneDb(out, f, 24000) - toneDb(in, f, 24000);
        INFO("neutral: %6.0f Hz changes by %+.3f dB", f, d);
        CHECK(std::fabs(d) < 0.15);
    }
    const Buf s = gain(song(), -6.0);
    const Buf o2 = run(info(), s, kNeutral);
    INFO("song -6 dB through neutral settings: level in %.2f out %.2f dB", rmsDb(s), rmsDb(o2));
    CHECK(std::fabs(rmsDb(s) - rmsDb(o2)) < 0.1);
}

TEST(sub808_defaults_are_safe_on_a_hot_real_song) {
    const Buf in = gain(song(), 6.0);
    const Buf out = run(info(), in, {});
    INFO("song +6 dB: in peak %.2f dBFS -> out peak %.2f dBFS (soft clip default)", peakDb(in), peakDb(out));
    CHECK(peakDb(out) <= 0.0);
    CHECK(allFinite(out));
    // default load on a normal-level song: nothing is clipped, level stays within 0.5 dB
    const Buf n = gain(song(), -6.0);
    const Buf o2 = run(info(), n, {});
    INFO("song -6 dB defaults: level in %.2f out %.2f", rmsDb(n), rmsDb(o2));
    CHECK(std::fabs(rmsDb(n) - rmsDb(o2)) < 0.5);
}

TEST(sub808_tracking_finds_the_808_note) {
    for (double f : {41.2, 55.0, 73.4, 98.0}) {
        Runner r({});
        r.run(hits808(f, -10.0, 2.0, 1.0, 0.5));
        INFO("808 at %.1f Hz -> tracked %.2f Hz, sub split %.1f Hz", f, r.e.trackedHz(), r.e.splitHz());
        CHECK(std::fabs(r.e.trackedHz() - f) < f * 0.01);
        CHECK(std::fabs(r.e.splitHz() - std::clamp(2.5 * f, 90.0, 250.0)) < 6.0);
    }
    // MANUAL: the plugin locks to the note you set, whatever it hears
    Runner m({{kTrackMode, kManual}, {kManualNote, 65.4}});
    m.run(hits808(41.2, -10.0, 1.0));
    INFO("manual 65.4 Hz while an E1 808 plays: used %.1f Hz", m.e.usedHz());
    CHECK(std::fabs(m.e.usedHz() - 65.4) < 0.1);
    // tracking off: fixed 150 Hz split
    Runner o({{kTrackOn, 0.0}});
    o.run(hits808(41.2, -10.0, 1.0));
    CHECK(std::fabs(o.e.splitHz() - 150.0) < 0.01);
    // SENSITIVITY: a quiet 808 (-52 dBFS) is found at 100 % and ignored at 0 %
    Runner hi({{kSensitivity, 100.0}}), lo({{kSensitivity, 0.0}});
    hi.run(hits808(55.0, -52.0, 2.0, 1.0, 0.8));
    lo.run(hits808(55.0, -52.0, 2.0, 1.0, 0.8));
    INFO("quiet 808: sensitivity 100 -> %.1f Hz, sensitivity 0 -> %.1f Hz", hi.e.trackedHz(), lo.e.trackedHz());
    CHECK(std::fabs(hi.e.trackedHz() - 55.0) < 1.0);
    CHECK(lo.e.trackedHz() == 0.0);
}

TEST(sub808_drive_and_characters) {
    const Buf in = sine(50.0, -6.0, 1.5);
    const int from = 24000;
    auto h = [&](const std::vector<std::pair<int, double>>& s, double f) {
        std::vector<std::pair<int, double>> all = {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kTrackOn, 0.0}};
        all.insert(all.end(), s.begin(), s.end());
        return toneDb(run(info(), in, all), f, from);
    };
    const double h3clean = h({{kDrive, -12.0}}, 150.0), h3hot = h({{kDrive, 24.0}}, 150.0);
    INFO("50 Hz at -6 dBFS: 3rd harmonic drive -12 dB %.1f dB, drive +24 dB %.1f dB", h3clean, h3hot);
    CHECK(h3hot - h3clean > 30.0);
    // the drive is calibrated: a -12 dBFS note keeps its level from -12 to +12 dB of drive (only peaks get denser)
    const Buf q = sine(50.0, -12.0, 1.5);
    for (double d : {-12.0, 0.0, 12.0}) {
        const double lvl = toneDb(run(info(), q, {{kDrive, d}, {kLowCutOn, 0.0}, {kClip, kClipOff}, {kTrackOn, 0.0}, {kCharacter, kCustom}}), 50.0, from);
        INFO("drive %+.0f dB: -12 dBFS note comes out at %.2f dBFS", d, lvl);
        CHECK(std::fabs(lvl + 12.0) < 1.5);
    }
    // ANALOG WEIGHT = asymmetric curve: 2nd harmonic; CLEAN 808 = symmetric: almost none
    const double h2clean = h({{kDrive, 12.0}}, 100.0), h2analog = h({{kDrive, 12.0}, {kCharacter, kAnalogWeight}}, 100.0);
    INFO("2nd harmonic at +12 dB drive: CLEAN 808 %.1f dB, ANALOG WEIGHT %.1f dB", h2clean, h2analog);
    CHECK(h2analog - h2clean > 25.0);
    // SUB BOOM adds the octave below
    const Buf hi = sine(80.0, -6.0, 1.5);
    const auto all = [](int c) { return std::vector<std::pair<int, double>>{{kLowCutOn, 0.0}, {kClip, kClipOff}, {kCharacter, static_cast<double>(c)}}; };
    const double oClean = toneDb(run(info(), hi, all(kClean808)), 40.0, from), oBoom = toneDb(run(info(), hi, all(kSubBoom)), 40.0, from);
    INFO("80 Hz note: 40 Hz octave-down CLEAN %.1f dB, SUB BOOM %.1f dB", oClean, oBoom);
    CHECK(oBoom > -26.0);
    CHECK(oBoom - oClean > 30.0);
    // CHEST PUNCH lifts 110 Hz, CUSTOM leaves the EQ flat
    const Buf t110 = sine(110.0, -30.0, 1.0);
    const double chest = toneDb(run(info(), t110, {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kTrackOn, 0.0}, {kCharacter, kChestPunch}}), 110.0, 24000);
    const double custom = toneDb(run(info(), t110, {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kTrackOn, 0.0}, {kCharacter, kCustom}}), 110.0, 24000);
    INFO("110 Hz at -30 dBFS: CHEST PUNCH %.2f dB, CUSTOM %.2f dB", chest, custom);
    CHECK(chest - custom > 1.5);
    CHECK(std::fabs(custom + 30.0) < 0.3);
    // CLEAN 808 dips the mud 2 dB at 2.2x the note (121 Hz for a 55 Hz 808), the note itself stays
    const Buf mud = sine(121.0, -30.0, 1.0), t55 = sine(55.0, -30.0, 1.0);
    const std::vector<std::pair<int, double>> cs = {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kTrackMode, kManual}, {kManualNote, 55.0}};
    const double cm = toneDb(run(info(), mud, cs), 121.0, 24000), cn = toneDb(run(info(), t55, cs), 55.0, 24000);
    INFO("CLEAN 808 on a 55 Hz 808: 121 Hz mud %.2f dB, the note %.2f dB (both in at -30)", cm, cn);
    CHECK(cm < -30.8); // the dip lives in the sub band: at 121 Hz (near the 137 Hz split) about half of it shows
    CHECK(cm > -32.3);
    CHECK(std::fabs(cn + 30.0) < 0.6);
}

TEST(sub808_punch_and_tightness_shape_the_hit) {
    const Buf in = hits808(50.0, -10.0, 2.0, 0.5, 0.25);
    auto pk = [](const Buf& b, double t0, double t1) { return peakDb(b, static_cast<int>(t0 * 48000), static_cast<int>(t1 * 48000)); };
    const Buf base = run(info(), in, kNeutral);
    std::vector<std::pair<int, double>> p = kNeutral, t = kNeutral;
    p.push_back({kPunch, 100.0});
    t.push_back({kTight, 100.0});
    const Buf punch = run(info(), in, p), tight = run(info(), in, t);
    // 4th hit (1.5 s): the front (first 30 ms) and the tail (300-400 ms)
    const double aB = pk(base, 1.5, 1.53), aP = pk(punch, 1.5, 1.53), aT = pk(tight, 1.5, 1.53);
    const double tB = pk(base, 1.8, 1.9), tP = pk(punch, 1.8, 1.9), tT = pk(tight, 1.8, 1.9);
    INFO("front peak: plain %.1f, PUNCH 100 %% %.1f, TIGHT %.1f dB | tail peak: plain %.1f, PUNCH %.1f, TIGHT 100 %% %.1f dB", aB, aP, aT, tB, tP, tT);
    CHECK(aP - aB > 3.0);
    CHECK(std::fabs(tP - tB) < 1.0);
    CHECK(std::fabs(aT - aB) < 1.0);
    CHECK(tB - tT > 6.0);
    // a steady note is left alone by both
    const Buf steady = sine(50.0, -12.0, 1.5);
    std::vector<std::pair<int, double>> both = kNeutral;
    both.push_back({kPunch, 100.0});
    both.push_back({kTight, 100.0});
    const double lv = toneDb(run(info(), steady, both), 50.0, 48000);
    INFO("steady 50 Hz note with PUNCH and TIGHT at 100 %%: %.2f dBFS (in -12)", lv);
    CHECK(std::fabs(lv + 12.0) < 0.5);
}

TEST(sub808_kick_duck_side_chain_and_self) {
    // 808 sustained at 45 Hz; a kick on the side-chain every 0.5 s (60 Hz, 80 ms)
    Runner r({{kDuckOn, 1.0}, {kDuckAmount, 9.0}, {kDuckAttack, 1.0}, {kDuckRelease, 60.0}, {kDuckFreq, 60.0}, {kLowCutOn, 0.0}, {kClip, kClipOff},
              {kCharacter, kCustom}});
    const Buf bass = sine(45.0, -10.0, 2.0);
    Buf kick = silence(2.0);
    for (int i = 0; i < kick.frames(); ++i) {
        const double t = std::fmod(i / 48000.0, 0.5);
        kick.ch[0][static_cast<std::size_t>(i)] = kick.ch[1][static_cast<std::size_t>(i)] =
            t < 0.08 ? static_cast<float>(0.7 * std::sin(2 * kPi * 60 * t) * std::exp(-t / 0.05)) : 0.0f;
    }
    Buf out = bass;
    for (int s = 0; s < bass.frames(); s += 256) {
        const int m = std::min(256, bass.frames() - s);
        const float* ip[2] = {bass.ch[0].data() + s, bass.ch[1].data() + s};
        const float* sp[2] = {kick.ch[0].data() + s, kick.ch[1].data() + s};
        float* op[2] = {out.ch[0].data() + s, out.ch[1].data() + s};
        r.e.process(ip, op, 2, m, sp, 2);
    }
    const double during = rmsDb(out, static_cast<int>(1.51 * 48000), static_cast<int>(1.54 * 48000));
    const double between = rmsDb(out, static_cast<int>(1.3 * 48000), static_cast<int>(1.45 * 48000));
    INFO("808 under a side-chained kick: %.1f dB during the kick, %.1f dB between kicks (side-chain seen: %d)", during, between, r.e.sideActive() ? 1 : 0);
    CHECK(r.e.sideActive());
    CHECK(between - during > 6.0);
    CHECK(std::fabs(between + 13.01) < 1.0); // -10 dBFS sine = -13 dB RMS: untouched between kicks
    // no side-chain: the 808 keys itself (acts like a compressor on its own hits)
    const Buf hits = hits808(55.0, -6.0, 1.0);
    const Buf selfOff = run(info(), hits, kNeutral);
    std::vector<std::pair<int, double>> s = kNeutral;
    s.push_back({kDuckOn, 1.0});
    s.push_back({kDuckAmount, 12.0});
    const Buf selfOn = run(info(), hits, s);
    INFO("self-keyed duck on 808 hits: level %.1f -> %.1f dB", rmsDb(selfOff), rmsDb(selfOn));
    CHECK(rmsDb(selfOff) - rmsDb(selfOn) > 4.0);
}

TEST(sub808_phase_align_rotates_at_the_note) {
    const Buf in = sine(60.0, -12.0, 1.0);
    const int a = 24000, b = 48000;
    std::vector<std::pair<int, double>> s = {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kDrive, -12.0}, {kCharacter, kCustom}, {kTrackMode, kManual}, {kManualNote, 60.0},
                                             {kPhaseOn, 1.0}, {kOversampling, 0.0}};
    const double p0 = phaseDeg(run(info(), in, s), 60.0, 0, a, b);
    for (double ang : {45.0, 90.0, 150.0}) {
        auto t = s;
        t.push_back({kPhaseAngle, ang});
        const Buf o = run(info(), in, t);
        const double rot = wrap(p0 - phaseDeg(o, 60.0, 0, a, b));
        INFO("PHASE ANGLE %.0f deg -> measured lag at the 60 Hz note %.1f deg, level %.2f dB", ang, rot, toneDb(o, 60.0, a));
        CHECK(std::fabs(rot - ang) < 3.0);
        CHECK(std::fabs(toneDb(o, 60.0, a) + 12.0) < 0.3); // allpass: level unchanged
    }
    // LINK L+R off: only the right side turns (fixes a stereo sub whose sides disagree)
    auto u = s;
    u.push_back({kPhaseAngle, 90.0});
    u.push_back({kLinkLR, 0.0});
    const Buf o = run(info(), in, u);
    const double dl = wrap(p0 - phaseDeg(o, 60.0, 0, a, b)), dr = wrap(p0 - phaseDeg(o, 60.0, 1, a, b));
    INFO("unlinked 90 deg: left %.1f deg, right %.1f deg", dl, dr);
    CHECK(std::fabs(dl) < 3.0);
    CHECK(std::fabs(dr - 90.0) < 3.0);
    // INVERT flips polarity
    auto v = s;
    v.push_back({kInvert, 1.0});
    const double pi = wrap(p0 - phaseDeg(run(info(), in, v), 60.0, 0, a, b));
    INFO("INVERT: %.1f deg", pi);
    CHECK(std::fabs(std::fabs(pi) - 180.0) < 2.0);
    // the section's power switch turns it all off
    auto w = v;
    w.push_back({kPhaseOn, 0.0});
    CHECK(std::fabs(wrap(p0 - phaseDeg(run(info(), in, w), 60.0, 0, a, b))) < 1.0);
}

TEST(sub808_low_cut_and_harmonics) {
    const int from = 24000;
    const Buf rumble = sine(25.0, -12.0, 1.0);
    const double keep = toneDb(run(info(), rumble, {{kClip, kClipOff}, {kLowCutOn, 0.0}}), 25.0, from);
    const double cut = toneDb(run(info(), rumble, {{kClip, kClipOff}, {kLowCut, 50.0}}), 25.0, from);
    INFO("25 Hz rumble: low-cut off %.1f dB, low-cut 50 Hz %.1f dB", keep, cut);
    CHECK(keep - cut > 20.0);
    // 2nd order harmonics: the exciter writes the 808's harmonics above the sub band (heard on phones / laptops)
    const Buf n = sine(50.0, -12.0, 1.0);
    std::vector<std::pair<int, double>> base = {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kDrive, -12.0}, {kTrackMode, kManual}, {kManualNote, 50.0}};
    auto with = [&](double h2, double w) {
        auto s = base;
        s.push_back({kHarm2, h2});
        s.push_back({kHarmWeight, w});
        return run(info(), n, s);
    };
    const Buf off = with(0, 0), h = with(100, 0), hw = with(100, 100);
    INFO("50 Hz: H2 (100 Hz) off %.1f / on %.1f dB; H3 (150 Hz) weight 0 %.1f / weight 100 %.1f dB; H4 (200 Hz) %.1f / %.1f dB",
         toneDb(off, 100, from), toneDb(h, 100, from), toneDb(h, 150, from), toneDb(hw, 150, from), toneDb(h, 200, from), toneDb(hw, 200, from));
    CHECK(toneDb(h, 100, from) > -30.0);
    CHECK(toneDb(h, 100, from) - toneDb(off, 100, from) > 40.0);
    CHECK(toneDb(hw, 150, from) - toneDb(h, 150, from) > 15.0);
    CHECK(toneDb(hw, 200, from) - toneDb(h, 200, from) > 10.0);
}

TEST(sub808_mix_mono_maker_and_mono_lock) {
    // stereo sub: left and right opposite at 60 Hz (pure side) plus a 1 kHz side tone that must stay wide
    Buf in = sine(60.0, -12.0, 1.0);
    const Buf hi = sine(1000.0, -18.0, 1.0);
    for (int i = 0; i < in.frames(); ++i) {
        in.ch[1][static_cast<std::size_t>(i)] = -in.ch[0][static_cast<std::size_t>(i)];
        in.ch[0][static_cast<std::size_t>(i)] += hi.ch[0][static_cast<std::size_t>(i)];
        in.ch[1][static_cast<std::size_t>(i)] -= hi.ch[0][static_cast<std::size_t>(i)];
    }
    const int from = 24000;
    const std::vector<std::pair<int, double>> base = {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kDrive, -12.0}};
    auto with = [&](std::vector<std::pair<int, double>> s) {
        auto all = base;
        all.insert(all.end(), s.begin(), s.end());
        return run(info(), in, all);
    };
    const Buf plain = with({}), lock = with({{kMonoLock, 1.0}}), mm = with({{kMonoMaker, 100.0}, {kMonoCutoff, 120.0}}),
              half = with({{kMonoMaker, 50.0}, {kMonoCutoff, 120.0}});
    INFO("60 Hz side: plain %.1f, MONO-LOCK %.1f, MONO-MAKER 100 %% %.1f, 50 %% %.1f dB | 1 kHz side: plain %.1f, lock %.1f dB",
         toneDb(plain, 60, from), toneDb(lock, 60, from), toneDb(mm, 60, from), toneDb(half, 60, from), toneDb(plain, 1000, from),
         toneDb(lock, 1000, from));
    CHECK(toneDb(plain, 60, from) - toneDb(lock, 60, from) > 20.0);
    CHECK(toneDb(plain, 60, from) - toneDb(mm, 60, from) > 15.0);
    CHECK(std::fabs(toneDb(plain, 60, from) - toneDb(half, 60, from) - 6.0) < 2.5);
    CHECK(std::fabs(toneDb(plain, 1000, from) - toneDb(lock, 1000, from)) < 0.5);
    // the DRY/WET section's power switch turns the mono-maker (and the mix) off
    const Buf mmOff = with({{kMonoMaker, 100.0}, {kMixOn, 0.0}});
    CHECK(std::fabs(toneDb(plain, 60, from) - toneDb(mmOff, 60, from)) < 0.3);
    // DRY/WET: 0 % = the dry note (no drive harmonics), 100 % = all wet, 50 % in between; no comb at the split
    const Buf n = sine(50.0, -6.0, 1.0);
    auto mix = [&](double m) { return run(info(), n, {{kMix, m}, {kDrive, 18.0}, {kClip, kClipOff}, {kLowCutOn, 0.0}, {kTrackOn, 0.0}}); };
    const Buf m0 = mix(0), m50 = mix(50), m100 = mix(100);
    INFO("DRY/WET with +18 dB drive: 3rd harmonic 0 %% %.1f, 50 %% %.1f, 100 %% %.1f dB; note level 0 %% %.2f dB",
         toneDb(m0, 150, from), toneDb(m50, 150, from), toneDb(m100, 150, from), toneDb(m0, 50, from));
    CHECK(toneDb(m0, 150, from) < -90.0);
    CHECK(std::fabs(toneDb(m100, 150, from) - toneDb(m50, 150, from) - 6.02) < 0.5);
    CHECK(std::fabs(toneDb(m0, 50, from) + 6.0) < 0.05);
    const Buf split = sine(150.0, -12.0, 1.0); // right at the crossover
    CHECK(std::fabs(toneDb(run(info(), split, {{kMix, 50.0}, {kDrive, -12.0}, {kClip, kClipOff}, {kLowCutOn, 0.0}, {kTrackOn, 0.0},
                                                                {kCharacter, kCustom}}), 150, from) + 12.0) < 0.2);
}

TEST(sub808_trim_and_clip) {
    const Buf hot = sine(80.0, 0.0, 1.0);
    const std::vector<std::pair<int, double>> b = {{kLowCutOn, 0.0}, {kDrive, -12.0}, {kTrim, 6.0}, {kCharacter, kCustom}};
    auto with = [&](double clip) { auto s = b; s.push_back({kClip, clip}); return run(info(), hot, s); };
    const Buf off = with(kClipOff), soft = with(kClipSoft), hard = with(kClipHard);
    INFO("0 dBFS 80 Hz + 6 dB trim: no clip %.2f, SOFT %.2f, HARD %.2f dBFS peak", peakDb(off), peakDb(soft), peakDb(hard));
    CHECK(peakDb(off) > 5.0);
    CHECK(peakDb(soft) <= 0.0);
    CHECK(peakDb(hard) <= 0.0);
    // soft clip leaves quiet material alone
    const Buf q = sine(80.0, -12.0, 1.0);
    CHECK(diffDb(run(info(), q, {{kLowCutOn, 0.0}, {kDrive, -12.0}, {kOversampling, 0.0}, {kClip, kClipSoft}}),
                 run(info(), q, {{kLowCutOn, 0.0}, {kDrive, -12.0}, {kOversampling, 0.0}, {kClip, kClipOff}})) < -120.0);
    // trim is exact
    const double t = toneDb(run(info(), q, {{kLowCutOn, 0.0}, {kDrive, -12.0}, {kTrim, -6.0}, {kClip, kClipOff}, {kCharacter, kCustom}}), 80.0, 24000);
    INFO("-12 dBFS with -6 dB trim: %.2f dBFS", t);
    CHECK(std::fabs(t + 18.0) < 0.3);
}

TEST(sub808_oversampling_and_quality) {
    // a hot 3.1 kHz tone hard-clipped: the clip's 11th harmonic (34.1 kHz) folds to 13.9 kHz at 1x; oversampled, the
    // down-sampler removes it before it can fold
    const Buf in = sine(3100.0, 0.0, 1.0);
    auto alias = [&](double os) {
        const Buf o = run(info(), in, {{kLowCutOn, 0.0}, {kTrim, 9.0}, {kClip, kClipHard}, {kOversampling, os}});
        return toneDb(o, 13900.0, 24000);
    };
    const double a1 = alias(0), a2 = alias(1), a4 = alias(2), a8 = alias(3);
    INFO("13.9 kHz alias of a clipped 3.1 kHz tone: 1x %.1f, 2x %.1f, 4x %.1f, 8x %.1f dB", a1, a2, a4, a8);
    CHECK(a1 - a2 > 20.0);
    CHECK(a1 - a4 > 20.0);
    CHECK(a1 - a8 > 20.0);
    const Buf hc = run(info(), in, {{kLowCutOn, 0.0}, {kTrim, 9.0}, {kClip, kClipHard}, {kOversampling, 2.0}});
    INFO("hard clip 4x: output peak %.2f dBFS", peakDb(hc));
    CHECK(peakDb(hc) <= 0.0);
    for (int k = 0; k < 4; ++k) {
        Runner r({{kOversampling, static_cast<double>(k)}});
        static constexpr int lat[4] = {0, 32, 48, 56};
        CHECK(r.e.latencySamples() == lat[k]);
    }
    // PROCESS QUALITY: the tracker looks 8x more often at ULTRA than at ECO, so a note change is followed sooner
    Buf glide = hits808(55.0, -10.0, 2.0, 2.0, 2.0);
    const Buf hi = hits808(82.4, -10.0, 1.0, 2.0, 2.0);
    for (int c = 0; c < 2; ++c)
        for (int i = 48000; i < 96000; ++i) glide.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = hi.ch[0][static_cast<std::size_t>(i - 48000)];
    auto follow = [&](double quality) {
        Runner r({{kQuality, quality}});
        for (int s0 = 0; s0 < glide.frames(); s0 += 64) {
            const Buf part = [&] { Buf b = silence(64.0 / 48000.0); for (int c = 0; c < 2; ++c) for (int i = 0; i < 64; ++i) b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = glide.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(s0 + i)]; return b; }();
            r.run(part);
            if (s0 >= 48000 && std::fabs(r.e.trackedHz() - 82.4) < 1.0) return (s0 - 48000) / 48.0;
        }
        return 1000.0;
    };
    const double eco = follow(kEco), ultra = follow(kUltra);
    INFO("note change 55 -> 82.4 Hz followed after: ECO %.1f ms, ULTRA %.1f ms", eco, ultra);
    CHECK(ultra < eco - 15.0);
    CHECK(ultra < 100.0); // the YIN window (45 ms + the longest period) has to fill with the new note first
    // ECO also uses a gentler filter under the harmonic exciter: more of the 2nd harmonic leaks below the split
    const Buf n = sine(50.0, -12.0, 1.0);
    auto h2 = [&](double quality) {
        return toneDb(run(info(), n, {{kLowCutOn, 0.0}, {kClip, kClipOff}, {kDrive, -12.0}, {kHarm2, 100.0}, {kTrackMode, kManual}, {kManualNote, 50.0},
                                     {kQuality, quality}}), 100.0, 24000);
    };
    INFO("exciter 2nd harmonic (100 Hz, under the 125 Hz split): ECO %.1f dB, NORMAL %.1f dB", h2(kEco), h2(kNormal));
    CHECK(h2(kEco) - h2(kNormal) > 1.5);
}

TEST(sub808_meters_and_analyser) {
    Runner r({});
    const Buf in = hits808(55.0, -8.0, 3.0, 1.0, 1.0);
    r.run(in);
    rack::Telemetry t;
    r.e.publish(t);
    int peakPoint = 0;
    for (int p = 1; p < kSpecPoints; ++p)
        if (t.get(kTSpecOut + p) > t.get(kTSpecOut + peakPoint)) peakPoint = p;
    const double fPeak = kSpecLo * std::pow(kSpecHi / kSpecLo, static_cast<double>(peakPoint) / (kSpecPoints - 1));
    INFO("55 Hz 808: analyser peak at %.1f Hz (%.1f dB), H1 bar %.1f dB, note %.1f Hz, sub peak %.1f dB, headroom %.1f dB, corr %.2f",
         fPeak, t.get(kTSpecOut + peakPoint), t.get(kTHarmBars), t.get(kTF0), t.get(kTSubPeak), t.get(kTHeadroom), t.get(kTCorr));
    CHECK(std::fabs(fPeak - 55.0) < 4.0);
    CHECK(t.get(kTHarmBars) > -20.0f);
    CHECK(std::fabs(t.get(kTF0) - 55.0f) < 0.6f);
    CHECK(t.get(kTSubPeak) > -12.0f);
    CHECK(t.get(kTHeadroom) > 5.0f);
    CHECK(t.get(kTLampClean) > 0.5f);
    CHECK(t.get(kTLampPhase) > 0.5f);
    float wmax = 0;
    for (int k = 0; k < kWavePoints; ++k) wmax = std::max(wmax, std::fabs(t.get(kTWave + k)));
    CHECK(wmax > 0.05f);
}

TEST(sub808_presets_on_a_real_song) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf o = run(info(), s, p.values);
        INFO("%-24s level %.2f dB (in %.2f), peak %.2f dBFS", p.name.c_str(), rmsDb(o), rmsDb(s), peakDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) <= 0.0);
    }
}
