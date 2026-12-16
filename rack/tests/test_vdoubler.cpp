// HEM Vocal Doubler - engine tests: the voice tools (pitch shifter ratio and latency, formant shifter exact at 0 and
// moving the envelope but not the pitch), defaults = the dry lead, MIX / VOICE / SOLO / MUTE, OFFSET timing, DETUNE
// pitch, MODE semitones, PAN / WIDTH / PHASE, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "FormantShifter.h"
#include "GrainShifter.h"
#include "RackTestUtil.h"
#include "VocalDoublerEngine.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>

using namespace hem;
using namespace hem::vdoubler;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<VocalDoublerEngine>(); };
        return p;
    }();
    return i;
}
constexpr int kLat = VocalDoublerEngine::kLatency;
// strongest frequency between lo and hi (Goertzel scan, 1 Hz steps near the top)
double peakHz(const Buf& b, double lo, double hi, int from) {
    double best = lo, bv = -1e9;
    for (double f = lo; f <= hi; f += 1.0) {
        const double v = toneDb(b, f, from);
        if (v > bv) { bv = v; best = f; }
    }
    return best;
}
// average frequency from upward zero crossings (the pitch you hear, sidebands or not)
double zcHz(const Buf& b, int from) {
    int first = -1, last = -1, n = 0;
    for (int i = from + 1; i < b.frames(); ++i)
        if (b.ch[0][static_cast<std::size_t>(i - 1)] < 0.0f && b.ch[0][static_cast<std::size_t>(i)] >= 0.0f) {
            if (first < 0) first = i;
            else ++n;
            last = i;
        }
    return n > 0 ? 48000.0 * n / (last - first) : 0.0;
}
// a buzzy vowel-like test voice: 150 Hz pulse train through two formant resonances (700 Hz, 1200 Hz)
Buf vowel(double seconds) {
    Buf b = silence(seconds);
    double y1 = 0, y2 = 0, z1 = 0, z2 = 0;
    const auto reson = [](double f, double bw, double& a1, double& a2) {
        const double r = std::exp(-kPi * bw / 48000.0);
        a1 = 2.0 * r * std::cos(2.0 * kPi * f / 48000.0);
        a2 = -r * r;
    };
    double a1, a2, c1, c2;
    reson(700.0, 90.0, a1, a2);
    reson(1200.0, 110.0, c1, c2);
    for (int i = 0; i < b.frames(); ++i) {
        const double pulse = (i % 320) == 0 ? 1.0 : 0.0;
        const double f1 = pulse + a1 * y1 + a2 * y2;
        y2 = y1;
        y1 = f1;
        const double f2 = f1 + c1 * z1 + c2 * z2;
        z2 = z1;
        z1 = f2;
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(f2 * 0.004);
    }
    return b;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(voice_grain_shifter_ratio_and_latency) {
    hem::voice::GrainShifter g;
    g.prepare(1024);
    // ratio 1 = a pure W/2 delay
    double err = 0.0;
    std::vector<double> x(20000);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = std::sin(0.013 * i) + 0.3 * std::sin(0.11 * i);
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double y = g.tick(x[i], 1.0);
        if (i >= 512) err = std::max(err, std::fabs(y - x[i - 512]));
    }
    INFO("ratio 1: output = input delayed by %d samples, largest error %.2e", g.latency(), err);
    CHECK(g.latency() == 512);
    CHECK(err < 1e-6);
    for (double semis : {-12.0, -5.0, 3.0, 7.0}) {
        hem::voice::GrainShifter s;
        s.prepare(1024);
        Buf o = silence(1.0, 48000.0, 1);
        const double r = std::pow(2.0, semis / 12.0);
        for (int i = 0; i < o.frames(); ++i) o.ch[0][static_cast<std::size_t>(i)] = static_cast<float>(s.tick(0.5 * std::sin(2 * kPi * 440.0 * i / 48000.0), r));
        const double f = zcHz(o, 8000);
        INFO("shift %+.0f st: 440 Hz -> %.0f Hz (want %.0f)", semis, f, 440.0 * r);
        CHECK(std::fabs(f - 440.0 * r) < 3.0);
    }
}

TEST(voice_formant_shifter_exact_at_zero_and_moves_the_envelope) {
    hem::voice::FormantShifter fs;
    fs.prepare();
    const Buf v = vowel(1.0);
    double err = 0.0;
    for (int i = 0; i < v.frames(); ++i) {
        const double y = fs.tick(v.ch[0][static_cast<std::size_t>(i)]);
        if (i >= 4096) err = std::max(err, std::fabs(y - v.ch[0][static_cast<std::size_t>(i - 1024)]));
    }
    INFO("formant 0: output = input delayed by %d samples, largest error %.2e", hem::voice::FormantShifter::latency(), err);
    CHECK(err < 1e-6);
    // +4 semitones: the 750 Hz harmonic (near F1 = 700) loses ground to the 900 Hz one (F1 now ~880), pitch stays 150
    hem::voice::FormantShifter up;
    up.prepare();
    up.setShift(4.0);
    Buf o = v;
    for (int i = 0; i < v.frames(); ++i) o.ch[0][static_cast<std::size_t>(i)] = static_cast<float>(up.tick(v.ch[0][static_cast<std::size_t>(i)]));
    const double before = toneDb(v, 900.0, 8000) - toneDb(v, 600.0, 8000), after = toneDb(o, 900.0, 8000) - toneDb(o, 600.0, 8000);
    const double pitchBefore = toneDb(v, 150.0, 8000), pitchAfter = toneDb(o, 150.0, 8000), between = toneDb(o, 225.0, 8000);
    INFO("+4 st: 900 Hz vs 600 Hz harmonic %+.1f dB -> %+.1f dB; 150 Hz fundamental %.1f -> %.1f dB, 225 Hz (no harmonic) %.1f dB",
         before, after, pitchBefore, pitchAfter, between);
    CHECK(after > before + 4.0);
    CHECK(between < pitchAfter - 20.0);
}

TEST(vdoubler_defaults_are_the_dry_lead) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults (MIX 0) on a real drum clip: largest difference %.1f dB after %d samples of latency", diffDb(s, o, kLat), kLat);
    CHECK(diffDb(s, o, kLat) < -200.0);
}

TEST(vdoubler_offset_places_the_voices) {
    // a click: the lead at the latency, voice 1 OFFSET later, voice 2 at 1.5 x OFFSET + 4 ms
    Buf in = silence(0.5);
    in.ch[0][4800] = in.ch[1][4800] = 0.8f;
    const Buf o = run(info(), in, {{kMix, 100.0}, {kOffset, 20.0}, {kPan1, 0.0}, {kPan2, 0.0}});
    const auto bigAt = [&](int at) { double m = 0; for (int k = -3; k <= 3; ++k) m = std::max(m, static_cast<double>(std::fabs(o.ch[0][static_cast<std::size_t>(at + k)]))); return m; };
    const int lead = 4800 + kLat, v1 = lead + 960, v2 = lead + 1440 + 192;
    INFO("click: lead %.2f at +%d, voice 1 %.2f at +20 ms, voice 2 %.2f at +34 ms, between %.3f", bigAt(lead), kLat, bigAt(v1), bigAt(v2), bigAt(lead + 600));
    CHECK(bigAt(lead) > 0.7);
    CHECK(bigAt(v1) > 0.2 && bigAt(v2) > 0.2);
    CHECK(bigAt(lead + 600) < 0.02);
}

TEST(vdoubler_mix_voice_solo_mute) {
    const Buf in = sine(300.0, -20.0, 1.0);
    const auto wet = [&](std::vector<std::pair<int, double>> s) {
        s.push_back({kMode, kOctave}); // voices at 150 Hz and 600 Hz: each one measurable on its own
        s.push_back({kMix, 100.0});
        const Buf o = run(info(), in, s);
        return std::make_pair(toneDb(o, 150.0, 24000), toneDb(o, 600.0, 24000));
    };
    const auto both = wet({}), m1 = wet({{kMute1, 1.0}}), s2 = wet({{kSolo2, 1.0}}), loud1 = wet({{kVoice1, 6.0}});
    INFO("OCTAVE voices: both %.1f / %.1f dB; MUTE 1 %.1f / %.1f; SOLO 2 %.1f / %.1f; VOICE 1 +6 %.1f", both.first, both.second, m1.first, m1.second, s2.first, s2.second, loud1.first);
    CHECK(m1.first < both.first - 30.0 && std::fabs(m1.second - both.second) < 0.5);
    CHECK(s2.first < both.first - 30.0);
    CHECK(std::fabs(loud1.first - both.first - 6.0) < 0.5);
}

TEST(vdoubler_detune_and_modes_set_the_pitch) {
    const Buf in = sine(440.0, -20.0, 1.0);
    const Buf o = run(info(), in, {{kMix, 100.0}, {kMode, kHarmony}, {kMute2, 1.0}});
    const double third = peakHz(o, 520.0, 590.0, 24000);
    const Buf d = run(info(), in, {{kMix, 100.0}, {kDetune, 50.0}, {kMute2, 1.0}});
    const double up50 = peakHz(d, 446.0, 470.0, 24000);
    INFO("HARMONY voice 1: %.0f Hz (major third above 440 = 554); DETUNE 50 ct voice 1: %.0f Hz (453)", third, up50);
    CHECK(std::fabs(third - 554.4) < 3.0);
    CHECK(std::fabs(up50 - 452.9) < 3.0);
}

TEST(vdoubler_pan_width_and_phase) {
    const Buf in = sine(300.0, -20.0, 1.0);
    const Buf hard = run(info(), in, {{kMix, 100.0}, {kPan1, -100.0}, {kPan2, -100.0}});
    const double l = toneDb(hard, 300.0, 24000, -1, 0), r = toneDb(hard, 300.0, 24000, -1, 1);
    const Buf mono = run(info(), in, {{kMix, 100.0}, {kWidth, 0.0}, {kPan1, -100.0}, {kPan2, -100.0}});
    const double ml = toneDb(mono, 300.0, 24000, -1, 0), mr = toneDb(mono, 300.0, 24000, -1, 1);
    // PHASE: with OFFSET 0 and no wobble the doubles land almost on the lead: in phase they add, flipped they cancel
    const Buf ph = run(info(), in, {{kMix, 100.0}, {kOffset, 0.0}, {kPan1, 0.0}, {kPan2, 0.0}, {kMute2, 1.0}});
    const Buf pf = run(info(), in, {{kMix, 100.0}, {kOffset, 0.0}, {kPan1, 0.0}, {kPan2, 0.0}, {kMute2, 1.0}, {kPhase, 1.0}});
    INFO("both voices panned left: L %.1f R %.1f dB; WIDTH 0: L %.1f R %.1f; PHASE off %.1f dB, on %.1f dB",
         l, r, ml, mr, toneDb(ph, 300.0, 24000), toneDb(pf, 300.0, 24000));
    CHECK(l > r + 3.0);
    CHECK(std::fabs(ml - mr) < 0.2);
    CHECK(toneDb(ph, 300.0, 24000) > toneDb(pf, 300.0, 24000) + 6.0);
}

TEST(vdoubler_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-20s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
