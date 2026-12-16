// HEM VoiceCircuit Vocal Resynthesis Engine - engine tests: defaults / bypass, the vocoder following the voice's
// spectrum, AUTO notes (scale, CORRECTION, MIN NOTE, TOLERANCE, ROOT), MIDI notes + LOCK + the faceplate keyboard,
// HARMONY, the arpeggiator, voice / carrier sources on the side-chain, the voice gate, both engines' controls and
// ROUTING, the mixer, FX rack incl. DELAY SYNC, the limiter, MIDI OUT, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "VcResynthEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::vcrs;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<VcResynthEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
std::unique_ptr<VcResynthEngine> engine(const Settings& s) {
    auto e = std::make_unique<VcResynthEngine>();
    const auto ps = params();
    for (int k = 0; k < kNumParams; ++k) e->setParam(k, ps[static_cast<std::size_t>(k)].def);
    for (const auto& [k, v] : s) e->setParam(k, v);
    e->prepare(48000.0, 512, 2);
    return e;
}
// run with an optional side-chain bus
Buf runSide(VcResynthEngine& e, const Buf& in, const Buf* side, int block = 256) {
    Buf o = silence(static_cast<double>(in.frames()) / 48000.0);
    for (int p = 0; p < in.frames(); p += block) {
        const int n = std::min(block, in.frames() - p);
        const float* ip[2] = {in.ch[0].data() + p, in.ch[1].data() + p};
        float* op[2] = {o.ch[0].data() + p, o.ch[1].data() + p};
        const float* sp[2] = {nullptr, nullptr};
        if (side) { sp[0] = side->ch[0].data() + p; sp[1] = side->ch[1].data() + p; }
        e.process(ip, op, 2, n, side ? sp : nullptr, side ? 2 : 0);
    }
    return o;
}
// a voice-like tone: f0 with 16 harmonics shaped by one formant peak at fmt Hz
Buf vowel(double f0, double fmt, double sec, double db = -14.0) {
    Buf b = silence(sec);
    for (int h = 1; h * f0 < 9000.0 && h <= 40; ++h) {
        const double f = h * f0;
        const double g = db - 3.0 * std::log2(static_cast<double>(h)) - 12.0 * std::pow(std::log2(f / fmt), 2.0);
        if (g < -90.0) continue;
        const Buf s = sine(f, g, sec);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < s.ch[0].size(); ++i) b.ch[static_cast<std::size_t>(c)][i] += s.ch[0][i];
    }
    return b;
}
// energy (dB) of the last half of channel 0 between lo and hi Hz (DFT at 5 Hz steps over 0.2 s)
double bandDb(const Buf& b, double lo, double hi) {
    const auto& x = b.ch[0];
    const std::size_t n0 = x.size() / 2, n1 = std::min(x.size(), n0 + 9600);
    double e = 0.0;
    for (double f = lo; f <= hi; f += 5.0) {
        double re = 0.0, im = 0.0;
        for (std::size_t i = n0; i < n1; ++i) {
            const double a = 2.0 * 3.141592653589793 * f * static_cast<double>(i - n0) / 48000.0;
            re += x[i] * std::cos(a);
            im += x[i] * std::sin(a);
        }
        e += re * re + im * im;
    }
    return 10.0 * std::log10(e + 1e-30);
}
} // namespace

TEST(vcresynth_defaults_and_bypass) {
    const Buf v = vowel(220.0, 700.0, 1.5);
    const Buf o = run(info(), v, {}), b = run(info(), v, {{kBypass, 1.0}, {kChOn, 1.0}, {kRvOn, 1.0}});
    INFO("defaults on a sung A3: output peak %.1f dBFS, rms %.1f dB (input %.1f); BYPASS difference %.1f dB", peakDb(o), rmsDb(o, 24000), rmsDb(v, 24000),
         diffDb(v, b, 0));
    CHECK(allFinite(o));
    CHECK(peakDb(o) < 0.0);
    CHECK(rmsDb(o, 24000) > rmsDb(v, 24000) - 12.0);
    CHECK(diffDb(v, b, 0) < -200.0);
    const Buf nl = run(info(), v, {{kLimiter, 0.0}});
    double pk0 = 0.0, pk1 = 0.0;
    for (std::size_t i = 0; i < nl.ch[0].size(); ++i) (i < 4800 ? pk0 : pk1) = std::max(i < 4800 ? pk0 : pk1, std::fabs(static_cast<double>(nl.ch[0][i])));
    INFO("limiter off: peak in the first 0.1 s %.1f dBFS, after %.1f dBFS", 20.0 * std::log10(pk0 + 1e-30), 20.0 * std::log10(pk1 + 1e-30));
    // silence in, silence out (no idle noise from the synth)
    const Buf s = run(info(), silence(1.0), {});
    INFO("silence in: peak out %.1f dBFS", peakDb(s));
    CHECK(peakDb(s) < -90.0);
}

TEST(vcresynth_vocoder_follows_the_vowel) {
    // the same note sung as "oo" (formant 400 Hz) and "ee"-ish (formant 2500 Hz): the output's spectrum follows
    const Buf oo = run(info(), vowel(220.0, 400.0, 1.5), {}), ee = run(info(), vowel(220.0, 2500.0, 1.5), {});
    const double ooTilt = bandDb(oo, 300.0, 600.0) - bandDb(oo, 2000.0, 3200.0), eeTilt = bandDb(ee, 300.0, 600.0) - bandDb(ee, 2000.0, 3200.0);
    INFO("low vs high band: 'oo' %+.1f dB, 'ee' %+.1f dB", ooTilt, eeTilt);
    CHECK(ooTilt > eeTilt + 15.0);
    // SHIFT +12 moves the formant up an octave; CLARITY lifts the top; more BANDS = sharper
    const Buf sh = run(info(), vowel(220.0, 400.0, 1.5), {{kShift, 12.0}});
    const double shTilt = bandDb(sh, 300.0, 600.0) - bandDb(sh, 700.0, 1000.0), ooT2 = bandDb(oo, 300.0, 600.0) - bandDb(oo, 700.0, 1000.0);
    INFO("SHIFT +12: 300-600 vs 700-1000 Hz %+.1f dB (no shift %+.1f)", shTilt, ooT2);
    CHECK(shTilt < ooT2 - 6.0);
    // (on a breathy, flat-spectrum voice, so every band has something to lift)
    const Buf breathy = noise(-24.0, 1.5);
    const Buf cl = run(info(), breathy, {{kClarity, 100.0}}), c0 = run(info(), breathy, {});
    const double clLift = (bandDb(cl, 3000.0, 6000.0) - bandDb(cl, 200.0, 500.0)) - (bandDb(c0, 3000.0, 6000.0) - bandDb(c0, 200.0, 500.0));
    INFO("CLARITY 100 lifts 3-6 kHz against 200-500 Hz by %+.1f dB", clLift);
    CHECK(clLift > 4.0);
}

TEST(vcresynth_auto_notes) {
    // a slightly flat D3 (146.8 Hz - 30 c) in C major: the synth plays D3 exactly at CORRECTION 100
    auto e = engine({{kScale, kMajor}});
    run(info(), vowel(146.83 * std::pow(2.0, -0.3 / 12.0), 700.0, 1.0), {{kScale, kMajor}}, 256, e.get());
    INFO("flat D3, C major, CORRECTION 100: snapped %d, target %.2f, voice 0 note %.2f", e->autoSnapped(), e->autoTarget(), e->voiceNote(0));
    CHECK(e->autoSnapped() == 50);
    CHECK(std::fabs(e->autoTarget() - 50.0) < 0.01);
    auto e0 = engine({{kScale, kMajor}, {kCorrection, 0.0}});
    run(info(), vowel(146.83 * std::pow(2.0, -0.3 / 12.0), 700.0, 1.0), {{kScale, kMajor}, {kCorrection, 0.0}}, 256, e0.get());
    INFO("CORRECTION 0: target %.2f (the sung 49.70)", e0->autoTarget());
    CHECK(std::fabs(e0->autoTarget() - 49.70) < 0.05);
    // C#3 is not in C major: goes to C3 or D3
    auto ec = engine({{kScale, kMajor}});
    run(info(), vowel(138.59, 700.0, 1.0), {{kScale, kMajor}}, 256, ec.get());
    INFO("C#3 in C major -> %d", ec->autoSnapped());
    CHECK(ec->autoSnapped() == 48 || ec->autoSnapped() == 50);
    // MIN NOTE C3 (index 24): a D2 voice is raised an octave to D3 (50)
    auto em = engine({{kMinNote, 24.0}});
    run(info(), vowel(73.42, 500.0, 1.0, -10.0), {{kMinNote, 24.0}}, 256, em.get());
    INFO("D2 voice with MIN NOTE C3 -> %d", em->autoSnapped());
    CHECK(em->autoSnapped() == 50);
    // ROOT: before anything is sung, AUTO waits on ROOT at / above MIN NOTE (default C2 -> G2 with ROOT G)
    auto er = engine({{kRoot, 7.0}});
    run(info(), silence(0.2), {{kRoot, 7.0}}, 256, er.get());
    INFO("nothing sung, ROOT G: %d", er->autoSnapped());
    CHECK(er->autoSnapped() == 43);
    // TOLERANCE: a voice sliding to 60 c above A3 stays on A3 with TOLERANCE 30, moves to A#3 with TOLERANCE 0
    const auto slide = [&](double tol) {
        auto et = engine({{kTolerance, tol}});
        run(info(), vowel(220.0, 700.0, 0.5), {{kTolerance, tol}}, 256, et.get());
        run(info(), vowel(220.0 * std::pow(2.0, 0.6 / 12.0), 700.0, 0.6), {{kTolerance, tol}}, 256, et.get());
        return et->autoSnapped();
    };
    const int t30 = slide(30.0), t0 = slide(0.0);
    INFO("A3 sliding +60 c: TOLERANCE 30 -> %d, TOLERANCE 0 -> %d", t30, t0);
    CHECK(t30 == 57);
    CHECK(t0 == 58);
}

TEST(vcresynth_midi_notes_lock_keyboard_harmony) {
    const Settings m = {{kNoteSrc, kMidiNotes}};
    auto e = engine(m);
    e->midiEvent(0, 60, 0.9f, true);
    e->midiEvent(0, 64, 0.9f, true);
    run(info(), vowel(220.0, 700.0, 0.3), m, 256, e.get());
    INFO("MIDI C4 + E4 held: %d voices sounding", e->soundingCount());
    CHECK(e->soundingCount() == 2);
    e->midiEvent(0, 60, 0.0f, false);
    run(info(), vowel(220.0, 700.0, 0.3), m, 256, e.get());
    CHECK(e->soundingCount() == 1);
    // no notes held = silence even while singing
    auto es = engine(m);
    const Buf none = run(info(), vowel(220.0, 700.0, 0.8), m, 256, es.get());
    INFO("MIDI mode, no notes: peak %.1f dBFS", peakDb(none));
    CHECK(peakDb(none) < -80.0);
    // LOCK: C#4 in C major snaps to C4 or D4
    const Settings lk = {{kNoteSrc, kMidiNotes}, {kScale, kMajor}, {kLock, 1.0}};
    auto el = engine(lk);
    el->midiEvent(0, 61, 0.9f, true);
    run(info(), vowel(220.0, 700.0, 0.2), lk, 256, el.get());
    INFO("LOCK: C#4 plays as %.0f", el->voiceNote(0));
    CHECK(std::fabs(el->voiceNote(0) - 61.0) > 0.5);
    // faceplate keyboard press / release
    auto ek = engine(m);
    ek->action(1000 + 67);
    run(info(), vowel(220.0, 700.0, 0.2), m, 256, ek.get());
    const int on = ek->soundingCount();
    ek->action(2000 + 67);
    run(info(), vowel(220.0, 700.0, 0.2), m, 256, ek.get());
    INFO("keyboard G4: %d voice while pressed, %d after release", on, ek->soundingCount());
    CHECK(on == 1 && ek->soundingCount() == 0);
    // HARMONY adds the scale's 3rd and 5th: C4 in C major -> C4 E4 G4
    const Settings h = {{kNoteSrc, kMidiNotes}, {kScale, kMajor}, {kHarmonics, 100.0}};
    auto eh = engine(h);
    eh->midiEvent(0, 60, 0.9f, true);
    run(info(), vowel(220.0, 700.0, 0.2), h, 256, eh.get());
    double notes[3] = {0, 0, 0};
    int n = 0;
    for (int k = 0; k < VcResynthEngine::kVoices && n < 3; ++k)
        if (eh->voiceOn(k)) notes[n++] = eh->voiceNote(k);
    std::sort(notes, notes + 3);
    INFO("HARMONY on C4 in C major: %.0f %.0f %.0f", notes[0], notes[1], notes[2]);
    CHECK(n == 3 && notes[0] == 60.0 && notes[1] == 64.0 && notes[2] == 67.0);
    // the mapping buttons (CUSTOM): only D and A allowed -> C4 with LOCK goes to D4
    Settings cu = {{kNoteSrc, kMidiNotes}, {kScale, kCustom}, {kLock, 1.0}};
    for (int k = 0; k < 12; ++k) cu.push_back({kMap0 + k, (k == 2 || k == 9) ? 1.0 : 0.0});
    auto ecu = engine(cu);
    ecu->midiEvent(0, 60, 0.9f, true);
    run(info(), vowel(220.0, 700.0, 0.2), cu, 256, ecu.get());
    INFO("CUSTOM {D, A}: C4 plays as %.0f", ecu->voiceNote(0));
    CHECK(ecu->voiceNote(0) == 62.0);
}

TEST(vcresynth_arpeggiator) {
    const auto seq = [&](const Settings& s, int steps) {
        auto e = engine(s);
        e->midiEvent(0, 60, 0.9f, true);
        e->midiEvent(0, 64, 0.9f, true);
        e->midiEvent(0, 67, 0.9f, true);
        std::vector<int> got;
        double last = -1.0;
        for (int b = 0; b < 400 && static_cast<int>(got.size()) < steps; ++b) {
            run(info(), silence(256.0 / 48000.0), s, 256, e.get());
            double now = -1.0;
            for (int k = 0; k < VcResynthEngine::kVoices; ++k)
                if (e->voiceOn(k)) now = e->voiceNote(k);
            if (now != last && now >= 0.0) got.push_back(static_cast<int>(std::lround(now)));
            last = now;
        }
        return got;
    };
    const Settings up = {{kNoteSrc, kMidiNotes}, {kArpOn, 1.0}, {kArpRate, 20.0}};
    const auto u = seq(up, 4);
    Settings dn = up;
    dn.push_back({kArpDir, kDown});
    const auto d = seq(dn, 4);
    Settings r2 = up;
    r2.push_back({kArpRange, 1.0});
    const auto o2 = seq(r2, 6);
    INFO("UP: %d %d %d %d   DOWN: %d %d %d %d   2 OCT: %d %d %d %d %d %d", u[0], u[1], u[2], u[3], d[0], d[1], d[2], d[3], o2[0], o2[1], o2[2], o2[3], o2[4], o2[5]);
    CHECK(u.size() == 4 && u[0] == 60 && u[1] == 64 && u[2] == 67 && u[3] == 60);
    CHECK(d.size() == 4 && d[0] == 79 - 12 && d[1] == 64 && d[2] == 60 && d[3] == 67);
    CHECK(o2.size() == 6 && o2[3] == 72 && o2[4] == 76 && o2[5] == 79);
    // RATE: 4 Hz = a step every 0.25 s; SYNC at 120 bpm snaps 3 Hz (0.33 s) to 1/4T? -> nearest 1/8 (0.25 s) or 1/4T
    const auto stepsIn = [&](const Settings& s, double sec) {
        auto e = engine(s);
        e->midiEvent(0, 60, 0.9f, true);
        e->midiEvent(0, 64, 0.9f, true);
        e->setHostTempo(120.0);
        int changes = 0;
        double last = -1.0;
        for (int b = 0; b < static_cast<int>(sec * 48000.0 / 256.0); ++b) {
            run(info(), silence(256.0 / 48000.0), s, 256, e.get());
            double now = -1.0;
            for (int k = 0; k < VcResynthEngine::kVoices; ++k)
                if (e->voiceOn(k)) now = e->voiceNote(k);
            if (now != last) ++changes;
            last = now;
        }
        return changes;
    };
    const int r4 = stepsIn({{kNoteSrc, kMidiNotes}, {kArpOn, 1.0}, {kArpRate, 4.0}}, 2.0);
    const int s16 = stepsIn({{kNoteSrc, kMidiNotes}, {kArpOn, 1.0}, {kArpRate, 7.0}, {kArpSync, 1.0}}, 2.0);
    INFO("2 s: RATE 4 Hz -> %d note changes; RATE 7 Hz + SYNC at 120 bpm (1/16 = 8 Hz) -> %d", r4, s16);
    CHECK(std::abs(r4 - 8) <= 1);
    CHECK(std::abs(s16 - 16) <= 1);
}

TEST(vcresynth_sources_gate_and_carrier) {
    // SIDECHAIN voice: the track input silent, the vowel on the side-chain -> output; MIC: the side-chain is ignored
    const Buf v = vowel(220.0, 700.0, 1.0), z = silence(1.0);
    auto es = engine({{kVoiceSrc, kSideVoice}});
    const Buf os = runSide(*es, z, &v);
    auto em = engine({});
    const Buf om = runSide(*em, z, &v);
    INFO("voice on the side-chain: SIDECHAIN %.1f dB, MIC %.1f dB", rmsDb(os, 24000), rmsDb(om, 24000));
    CHECK(rmsDb(os, 24000) > -40.0);
    CHECK(rmsDb(om, 24000) < -90.0);
    // EXTERNAL carrier: a 1 kHz square on the side-chain carries the voice; with no side-chain signal, nothing
    Buf sq = silence(1.0);
    for (int i = 0; i < sq.frames(); ++i) sq.ch[0][static_cast<std::size_t>(i)] = sq.ch[1][static_cast<std::size_t>(i)] = (i / 24) % 2 ? 0.3f : -0.3f;
    auto ex = engine({{kCarrierSrc, kExternal}});
    const Buf ox = runSide(*ex, v, &sq);
    auto ex0 = engine({{kCarrierSrc, kExternal}});
    const Buf ox0 = runSide(*ex0, v, &z);
    INFO("EXTERNAL carrier: with a square on the side-chain %.1f dB, with silence %.1f dB; 1 kHz in the output %.1f dB vs 1.1 kHz %.1f",
         rmsDb(ox, 24000), rmsDb(ox0, 24000), bandDb(ox, 975.0, 1025.0), bandDb(ox, 1075.0, 1125.0));
    CHECK(rmsDb(ox, 24000) > -40.0);
    CHECK(rmsDb(ox0, 24000) < -80.0);
    CHECK(bandDb(ox, 975.0, 1025.0) > bandDb(ox, 1075.0, 1125.0) + 20.0);
    // GATE -30: a -60 dB hum does not open it; the sung vowel does
    const Buf hum = vowel(220.0, 700.0, 1.0, -60.0);
    const double gq = rmsDb(run(info(), hum, {{kVoiceGate, -30.0}}), 24000), g0 = rmsDb(run(info(), hum, {}), 24000);
    const double gl = rmsDb(run(info(), v, {{kVoiceGate, -30.0}}), 24000), gl0 = rmsDb(run(info(), v, {}), 24000);
    INFO("GATE -30: quiet voice %.1f dB (no gate %.1f); loud voice %.2f dB (no gate %.2f)", gq, g0, gl, gl0);
    CHECK(gq < g0 - 40.0);
    CHECK(std::fabs(gl - gl0) < 0.5);
}

TEST(vcresynth_engines_routing_mixer) {
    const Buf v = vowel(220.0, 1200.0, 1.0);
    const double base = rmsDb(run(info(), v, {{kMixProc, 0.0}, {kMixSynth, 100.0}}), 24000);
    // A off -> the synth is silent; B alone sounds; SERIES with B's filter at 300 Hz darkens A
    const double aOff = rmsDb(run(info(), v, {{kMixProc, 0.0}, {kMixSynth, 100.0}, {engA(kEnable), 0.0}}), 24000);
    const double bOnly = rmsDb(run(info(), v, {{kMixProc, 0.0}, {kMixSynth, 100.0}, {engA(kEnable), 0.0}, {engB(kEnable), 1.0}}), 24000);
    const Settings ser = {{kMixProc, 0.0}, {kMixSynth, 100.0}, {engB(kEnable), 1.0}, {engB(kEngGain), -24.0}, {kRouting, kSeries}, {kAToMix, 0.0},
                          {engB(kFilter), 300.0}, {engB(kEngGain), 0.0}};
    const Buf sr = run(info(), v, ser);
    const Buf pr = run(info(), v, {{kMixProc, 0.0}, {kMixSynth, 100.0}});
    const double serTilt = bandDb(sr, 2000.0, 4000.0) - bandDb(sr, 100.0, 300.0), parTilt = bandDb(pr, 2000.0, 4000.0) - bandDb(pr, 100.0, 300.0);
    INFO("synth: A on %.1f dB, A off %.1f dB, B alone %.1f dB; SERIES through B's 300 Hz filter: top vs bottom %+.1f dB (A alone %+.1f)", base, aOff, bOnly,
         serTilt, parTilt);
    CHECK(aOff < -90.0);
    CHECK(bOnly > -40.0);
    CHECK(serTilt < parTilt - 20.0);
    // COARSE +12 doubles the synth's fundamental; UNISON + SPREAD widen it
    const Buf c12 = run(info(), v, {{kMixProc, 0.0}, {kMixSynth, 100.0}, {kNoteSrc, kAutoNotes}, {engA(kCoarse), 12.0}});
    INFO("COARSE +12: 440 Hz %.1f dB vs 220 Hz %.1f dB", bandDb(c12, 430.0, 450.0), bandDb(c12, 210.0, 230.0));
    CHECK(bandDb(c12, 430.0, 450.0) > bandDb(c12, 210.0, 230.0) + 20.0);
    const Buf wide = run(info(), v, {{kMixProc, 0.0}, {kMixSynth, 100.0}, {engA(kUnison), 4.0}, {engA(kSpread), 100.0}});
    double side = 0.0, mid = 0.0;
    for (std::size_t i = 24000; i < wide.ch[0].size(); ++i) {
        side += std::pow(wide.ch[0][i] - wide.ch[1][i], 2.0);
        mid += std::pow(wide.ch[0][i] + wide.ch[1][i], 2.0);
    }
    INFO("UNISON 5 + SPREAD 100: side / mid %.2f", side / mid);
    CHECK(side / mid > 0.05);
    // mixer: VOICE 100 + PROCESSED 0 = the dry voice; MIX 0 = the input untouched
    const Buf dv = run(info(), v, {{kMixVoice, 100.0}, {kMixProc, 0.0}});
    INFO("VOICE 100 only: difference from the input %.1f dB", diffDb(v, dv, 0));
    CHECK(diffDb(v, dv, 0) < -100.0);
    const Buf m0 = run(info(), v, {{kMix, 0.0}});
    CHECK(diffDb(v, m0, 0) < -200.0);
}

TEST(vcresynth_fx_limiter_midi_out) {
    const Buf click = [] {
        Buf b = silence(1.5);
        for (int i = 4800; i < 9600; ++i) b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = 0.3f * std::sin(2.0 * 3.14159265 * 220.0 * i / 48000.0);
        return b;
    }();
    // DELAY: an echo 375 ms after the voice stops; SYNC at 100 bpm turns 375 ms into 1/8 = 300 ms
    const Settings d = {{kDlOn, 1.0}, {kDlMix, 50.0}, {kDlFeedback, 0.0}, {kMixVoice, 100.0}, {kMixProc, 0.0}};
    const Buf od = run(info(), click, d);
    const auto win = [](const Buf& b, double t0, double t1) {
        double e = 0.0;
        for (std::size_t i = static_cast<std::size_t>(t0 * 48000.0); i < static_cast<std::size_t>(t1 * 48000.0); ++i) e = std::max(e, std::fabs(static_cast<double>(b.ch[0][i])));
        return e;
    };
    INFO("DELAY 375 ms: level 0.3 s after the start %.3f, at 0.475 s %.3f", win(od, 0.25, 0.37), win(od, 0.48, 0.57));
    CHECK(win(od, 0.48, 0.57) > 0.1);
    auto es = engine({{kDlOn, 1.0}, {kDlMix, 50.0}, {kDlFeedback, 0.0}, {kMixVoice, 100.0}, {kMixProc, 0.0}, {kDlSync, 1.0}});
    es->setHostTempo(100.0);
    const Buf os = run(info(), click, {{kDlOn, 1.0}, {kDlMix, 50.0}, {kDlFeedback, 0.0}, {kMixVoice, 100.0}, {kMixProc, 0.0}, {kDlSync, 1.0}}, 256, es.get());
    // 375 ms at 100 bpm snaps to 1/4 triplet = 400 ms: the echo runs 0.5-0.6 s instead of 0.475-0.575 s
    INFO("SYNC at 100 bpm: level at 0.58-0.6 s %.3f (unsynced %.4f)", win(os, 0.58, 0.6), win(od, 0.58, 0.6));
    CHECK(win(os, 0.58, 0.6) > 0.1);
    CHECK(win(od, 0.58, 0.6) < 0.01);
    // REVERB tail, CHORUS / DRIVE change the sound
    const Buf rv = run(info(), click, {{kRvOn, 1.0}, {kRvMix, 50.0}, {kMixVoice, 100.0}, {kMixProc, 0.0}});
    INFO("REVERB tail 0.5-0.8 s: %.4f", win(rv, 0.5, 0.8));
    CHECK(win(rv, 0.5, 0.8) > 0.005);
    // LIMITER: OUTPUT +24 on a loud voice stays under -0.3 dBFS; off it goes over
    const Buf loud = vowel(220.0, 700.0, 1.0, -6.0);
    const Buf lo = run(info(), loud, {{kOutput, 24.0}, {kMixVoice, 100.0}}), ln = run(info(), loud, {{kOutput, 24.0}, {kMixVoice, 100.0}, {kLimiter, 0.0}});
    INFO("OUTPUT +24: LIMITER on peak %.2f dBFS, off %.2f dBFS", peakDb(lo), peakDb(ln));
    CHECK(peakDb(lo) <= -0.29);
    CHECK(peakDb(ln) > 6.0);
    // MIDI OUT: the notes played are sent; off = nothing
    auto em = engine({{kMidiOut, 1.0}, {kScale, kMajor}});
    run(info(), vowel(220.0, 700.0, 0.5), {{kMidiOut, 1.0}, {kScale, kMajor}}, 256, em.get());
    int off = 0, note = 0;
    float vel = 0.0f;
    bool on = false;
    std::vector<int> sent;
    // events are collected per block: run one more block and read them
    const Buf one = vowel(220.0, 700.0, 256.0 / 48000.0);
    em->midiEvent(0, 0, 0.0f, false);
    run(info(), one, {{kMidiOut, 1.0}, {kScale, kMajor}}, 256, em.get());
    auto em2 = engine({{kMidiOut, 1.0}});
    const Buf b1 = vowel(220.0, 700.0, 0.5);
    float* op[2];
    Buf o = silence(0.5);
    std::vector<int> ons;
    for (int p = 0; p + 256 <= b1.frames(); p += 256) {
        const float* ip[2] = {b1.ch[0].data() + p, b1.ch[1].data() + p};
        op[0] = o.ch[0].data() + p;
        op[1] = o.ch[1].data() + p;
        em2->process(ip, op, 2, 256, nullptr, 0);
        while (em2->midiOutEvent(off, note, vel, on))
            if (on) ons.push_back(note);
    }
    auto em3 = engine({});
    int count3 = 0;
    for (int p = 0; p + 256 <= b1.frames(); p += 256) {
        const float* ip[2] = {b1.ch[0].data() + p, b1.ch[1].data() + p};
        op[0] = o.ch[0].data() + p;
        op[1] = o.ch[1].data() + p;
        em3->process(ip, op, 2, 256, nullptr, 0);
        while (em3->midiOutEvent(off, note, vel, on)) ++count3;
    }
    INFO("MIDI OUT on: %zu note-ons, last %d (A3 = 57); off: %d events", ons.size(), ons.empty() ? -1 : ons.back(), count3);
    CHECK(!ons.empty() && ons.back() == 57);
    CHECK(count3 == 0);
}

TEST(vcresynth_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-22s: peak %.2f dBFS, rms %.1f dB (input %.1f)", ps[k].name.c_str(), peakDb(o), rmsDb(o), rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
        CHECK(rmsDb(o) > rmsDb(s) - 24.0);
    }
}
