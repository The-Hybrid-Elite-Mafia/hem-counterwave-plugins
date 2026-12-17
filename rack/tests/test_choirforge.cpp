// HEM ChoirForge - engine tests: neutral defaults (the lead alone, delayed by the reported latency) / bypass, a voice
// lands on its interval, SCALE STEPS / LOCK / CUSTOM scale, FIXED NOTE, MIDI NOTES from the keyboard, the held note's
// TIME / CENTS TOLERANCE, CORRECTION, DELAY + SYNC, PAN / SOLO / ON, SNAPSHOT recall, GENERATE NOTES, presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChoirForgeEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <cmath>

using namespace hem;
using namespace hem::choirforge;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ChoirForgeEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double hzOf(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }
// a sung-like tone: fundamental + a few harmonics, so the formant / pitch tools have something real
Buf sung(double midi, double seconds, double db = -12.0) {
    const double f = hzOf(midi);
    Buf b = sine(f, db, seconds);
    for (int h = 2; h <= 4; ++h) {
        const Buf x = sine(f * h, db - 6.0 * h, seconds);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < b.ch[0].size(); ++i) b.ch[static_cast<std::size_t>(c)][i] += x.ch[static_cast<std::size_t>(c)][i];
    }
    return b;
}
Settings with(Settings s, const Settings& more) {
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
// voice 1 alone (lead off), harmony fader 0 dB
Settings solo1(const Settings& more = {}) { return with({{kSourceIn, -60.0}, {vp(0, kHarmony), 0.0}}, more); }
std::unique_ptr<ChoirForgeEngine> make(const Settings& s) {
    auto e = std::make_unique<ChoirForgeEngine>();
    rack::applyDefaults(info(), *e);
    for (const auto& [i, v] : s) e->setParam(i, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
// the strongest of a list of candidate notes in the output's steady part
double level(const Buf& y, double midi, int ch = 0) { return toneDb(y, hzOf(midi), 48000, 96000, ch); }
} // namespace

TEST(choirforge_defaults_and_bypass) {
    const Buf s = song();
    auto e = make({});
    const int L = e->latencySamples();
    const Buf o = run(info(), s, {}, 256, e.get());
    const Buf y = run(info(), s, with(solo1({{vp(0, kPitch), 7.0}, {kCorrection, kStrong}}), {{kBypass, 1.0}}));
    INFO("latency %d samples; defaults vs the input %d samples later: %.1f dB; MASTER BYPASS with voices up %.1f dB", L, L, diffDb(s, o, L),
         diffDb(s, y, L));
    CHECK(L == 1536);
    CHECK(diffDb(s, o, L) < -200.0);
    CHECK(diffDb(s, y, L) < -200.0);
}

TEST(choirforge_interval) {
    // A3 sung, voice 1 +7 semitones -> E4; -12 -> A2
    const Buf x = sung(57, 2.5);
    const Buf y = run(info(), x, solo1({{vp(0, kPitch), 7.0}}));
    const Buf y2 = run(info(), x, solo1({{vp(0, kPitch), -12.0}}));
    INFO("A3 in, PITCH +7: E4 %.1f dB, A3 %.1f dB; PITCH -12: A2 %.1f dB, A3 %.1f dB", level(y, 64), level(y, 57), level(y2, 45), level(y2, 57));
    CHECK(level(y, 64) > -20.0);
    CHECK(level(y, 64) > level(y, 57) + 15.0);
    CHECK(level(y2, 45) > -20.0);
}

TEST(choirforge_scale_lock_and_steps) {
    auto e = make({});
    const unsigned major = scaleMask(kMajor, nullptr);
    CHECK(ChoirForgeEngine::snapToScale(61, 0, major) == 62);         // C#4 -> D4 in C major (ties go up)
    CHECK(ChoirForgeEngine::scaleStep(60, 2, 0, major) == 64);        // C + 2 steps = E (a third)
    CHECK(ChoirForgeEngine::scaleStep(62, 2, 0, major) == 65);        // D + 2 steps = F (a minor third: in key)
    CHECK(ChoirForgeEngine::scaleStep(60, -2, 0, major) == 57);       // C - 2 steps = A
    CHECK(ChoirForgeEngine::scaleStep(57, 4, 9, scaleMask(kMinor, nullptr)) == 64); // A minor: A + 4 steps = E
    // the engine: D4 sung in C major, SCALE STEPS +2 = F4 (not F#4)
    const Buf x = sung(62, 2.5);
    const Buf y = run(info(), x, solo1({{vp(0, kPitch), 2.0}, {kMapMode, kScaleSteps}}));
    INFO("D4 sung, SCALE STEPS +2 in C major: F4 %.1f dB, F#4 %.1f dB", level(y, 65), level(y, 66));
    CHECK(level(y, 65) > level(y, 66) + 12.0);
    // LOCK: +4 semitones from D = F# -> not in C major -> snapped (up) to G
    const Buf yl = run(info(), x, solo1({{vp(0, kPitch), 4.0}, {kLock, 1.0}}));
    INFO("D4 + 4 st with LOCK: G4 %.1f dB, F#4 %.1f dB", level(yl, 67), level(yl, 66));
    CHECK(level(yl, 67) > level(yl, 66) + 12.0);
    // CUSTOM scale with F# in it: the F# stays
    Settings cs = solo1({{vp(0, kPitch), 4.0}, {kLock, 1.0}, {kScale, kCustom}, {kScaleNote0 + 6, 1.0}});
    const Buf yc = run(info(), x, cs);
    INFO("CUSTOM scale with F#: F#4 %.1f dB, G4 %.1f dB", level(yc, 66), level(yc, 67));
    CHECK(level(yc, 66) > level(yc, 67) + 12.0);
}

TEST(choirforge_fixed_and_midi_notes) {
    const Buf x = sung(57, 2.5);
    const Buf yf = run(info(), x, solo1({{vp(0, kFixed), 60.0 - kFixedOff}}));
    INFO("FIXED NOTE C4 under an A3 lead: C4 %.1f dB, A3 %.1f dB", level(yf, 60), level(yf, 57));
    CHECK(level(yf, 60) > level(yf, 57) + 15.0);
    // MIDI NOTES: hold E4 and G4 on the keyboard; voice 1 sings E4, voice 2 G4; voice 3 has no key = silent
    auto e = make(with(solo1({{kMapMode, kMidiNotes}, {vp(1, kHarmony), 0.0}, {vp(2, kHarmony), 0.0}, {vp(1, kPan), 100.0}}), {{vp(0, kPan), -100.0}}));
    e->action(1000 + 64);
    e->midiEvent(0, 67, 0.9f, true);
    const Buf y = run(info(), x, {}, 256, e.get());
    INFO("MIDI NOTES, keys E4 + G4: left (voice 1) E4 %.1f / G4 %.1f dB, right (voice 2) G4 %.1f / E4 %.1f dB", level(y, 64, 0), level(y, 67, 0),
         level(y, 67, 1), level(y, 64, 1));
    CHECK(level(y, 64, 0) > level(y, 67, 0) + 15.0);
    CHECK(level(y, 67, 1) > level(y, 64, 1) + 15.0);
    e->action(2000 + 64);
    e->midiEvent(0, 67, 0.0f, false);
    const Buf z = run(info(), x, {}, 256, e.get());
    INFO("keys released: output %.1f dB RMS", rmsDb(z, 24000));
    CHECK(rmsDb(z, 24000) < -100.0);
}

TEST(choirforge_held_note) {
    // A3 then a slide to A#3 for 60 ms and back: TIME TOLERANCE 100 ms ignores it, 20 ms follows it
    auto run2 = [&](double tolMs) {
        auto e = make(solo1({{kTimeTol, tolMs}}));
        run(info(), sung(57, 1.0), {}, 256, e.get());
        const int before = e->heldNote();
        run(info(), sung(58, 0.06), {}, 256, e.get());
        return std::make_pair(before, e->heldNote());
    };
    const auto slow = run2(100.0), fast = run2(20.0);
    INFO("held note after a 60 ms A#: TIME TOL 100 ms %d -> %d, 20 ms %d -> %d", slow.first, slow.second, fast.first, fast.second);
    CHECK(slow.first == 57 && slow.second == 57);
    CHECK(fast.second == 58);
    // CENTS TOLERANCE: 40 cents sharp stays on A3 with tolerance 15 (needs > 65 cents), 
    auto e = make(solo1({{kCentsTol, 15.0}, {kTimeTol, 0.0}}));
    run(info(), sung(57, 0.5), {}, 256, e.get());
    run(info(), sung(57.4, 0.5), {}, 256, e.get());
    const int h1 = e->heldNote();
    auto e2 = make(solo1({{kCentsTol, 0.0}, {kTimeTol, 0.0}}));
    run(info(), sung(57, 0.5), {}, 256, e2.get());
    run(info(), sung(57.6, 0.5), {}, 256, e2.get());
    INFO("40 cents sharp, CENTS TOL 15: held %d (57); 60 cents sharp, TOL 0: held %d (58)", h1, e2->heldNote());
    CHECK(h1 == 57);
    CHECK(e2->heldNote() == 58);
}

TEST(choirforge_correction) {
    // the lead 40 cents flat of A3: STRONG pulls it onto A3, OFF leaves it
    const Buf x = sung(56.6, 2.5);
    const auto centsOff = [&](int mode) {
        const Buf y = run(info(), x, {{kCorrection, mode}});
        // find the strongest frequency near A3 by scanning +-60 cents
        double best = -999.0, at = 0.0;
        for (int c = -70; c <= 70; c += 2) {
            const double d = toneDb(y, hzOf(57 + c / 100.0), 48000, 96000);
            if (d > best) { best = d; at = c; }
        }
        return at;
    };
    const double off = centsOff(kCorrOff), strong = centsOff(kStrong), soft = centsOff(kSoft);
    INFO("lead 40 cents flat: OFF %+.0f cents, SOFT %+.0f, STRONG %+.0f from A3", off, soft, strong);
    CHECK(std::fabs(off + 40.0) <= 6.0);
    CHECK(std::fabs(strong) <= 6.0);
    CHECK(soft > off + 10.0 && soft < strong - 4.0);
}

TEST(choirforge_delay_pan_solo_on) {
    const Buf x = sung(57, 2.0);
    Buf click = silence(1.0);
    for (int i = 4800; i < 4800 + 2400; ++i) click.ch[0][static_cast<std::size_t>(i)] = click.ch[1][static_cast<std::size_t>(i)] =
        static_cast<float>(0.3 * std::sin(2.0 * 3.14159265358979 * hzOf(57) * i / 48000.0));
    const auto onset = [&](const Buf& y) {
        for (int i = 0; i < y.frames(); ++i)
            if (std::fabs(y.ch[0][static_cast<std::size_t>(i)]) > 0.02) return i;
        return -1;
    };
    const int d0 = onset(run(info(), click, solo1())), d1 = onset(run(info(), click, solo1({{vp(0, kDelay), 100.0}})));
    INFO("voice onset: DELAY 0 at %d, DELAY 100 ms at %d (+%d, expect 4800)", d0, d1, d1 - d0);
    CHECK(std::abs((d1 - d0) - 4800) < 60);
    // SYNC at 120 BPM: 100 ms -> nearest note value 93.75 ms (dotted 1/32), 120 ms -> 125 ms (1/16)
    CHECK(std::fabs(ChoirForgeEngine::noteMs(100.0, 120.0) - 93.75) < 1e-9);
    CHECK(std::fabs(ChoirForgeEngine::noteMs(120.0, 120.0) - 125.0) < 1e-9);
    // PAN hard right: nothing left
    const Buf yp = run(info(), x, solo1({{vp(0, kPan), 100.0}, {vp(0, kPitch), 7.0}}));
    INFO("PAN +100: left %.1f dB, right %.1f dB", level(yp, 64, 0), level(yp, 64, 1));
    CHECK(level(yp, 64, 0) < -100.0 && level(yp, 64, 1) > -20.0);
    // SOLO voice 2 silences voice 1; ON off silences it
    const Settings two = solo1({{vp(0, kPitch), 7.0}, {vp(1, kHarmony), 0.0}, {vp(1, kPitch), 12.0}});
    const Buf ys = run(info(), x, with(two, {{vp(1, kSolo), 1.0}})), yo = run(info(), x, with(two, {{vp(0, kOn), 0.0}}));
    INFO("SOLO voice 2: voice 1 (E4) %.1f dB, voice 2 (A4) %.1f dB; voice 1 OFF: E4 %.1f dB", level(ys, 64), level(ys, 69), level(yo, 64));
    CHECK(level(ys, 64) < -60.0 && level(ys, 69) > -20.0);
    CHECK(level(yo, 64) < -60.0);
}

TEST(choirforge_snapshots_and_generate) {
    std::vector<double> v(kNumParams);
    const auto ps = params();
    for (int i = 0; i < kNumParams; ++i) v[static_cast<std::size_t>(i)] = ps[static_cast<std::size_t>(i)].def;
    // GENERATE NOTES, MAJOR chord in semitones: voices get chord tones (4, 7, 12, ...), none at 0
    v[kChord] = kMajTriad;
    auto g = generateNotes(v, 0);
    CHECK(g.size() == kVoices);
    bool ok = true;
    for (const auto& [i, x] : g) {
        const int pc = ((static_cast<int>(x) % 12) + 12) % 12;
        ok = ok && x != 0.0 && (pc == 0 || pc == 4 || pc == 7);
    }
    CHECK(ok);
    CHECK(generateNotes(v, 1)[0].second != g[0].second); // another press = another voicing
    // ADD stores the voicing in slot 1 and selects it
    for (const auto& [i, x] : g) v[static_cast<std::size_t>(i)] = x;
    auto a = snapshotAdd(v);
    for (const auto& [i, x] : a) v[static_cast<std::size_t>(i)] = x;
    CHECK(v[kSnapUsed + 0] > 0.5 && std::lround(v[kSnapshot]) == 0);
    CHECK(v[static_cast<std::size_t>(snapIdx(0, 0, 0))] == g[0].second);
    // the engine recalls slot 1 when SNAPSHOT moves to it, and tells the host
    auto e = make({});
    for (int i = kSnapData; i < kNumParams; ++i) e->setParam(i, v[static_cast<std::size_t>(i)]);
    e->setParam(kSnapshot, 1.0);
    run(info(), silence(0.05), {}, 256, e.get());
    e->setParam(kSnapshot, 0.0);
    run(info(), silence(0.05), {}, 256, e.get());
    int n = 0, idx = 0;
    double val = 0.0, firstPitch = 999.0;
    while (e->outputParam(idx, val)) {
        if (idx == vp(0, kPitch)) firstPitch = val;
        ++n;
    }
    INFO("SNAPSHOT 01 recalled: %d parameter changes sent, voice 1 pitch %.0f (stored %.0f)", n, firstPitch, g[0].second);
    CHECK(n == 2 * kVoices);
    CHECK(firstPitch == g[0].second);
    // DELETE clears it
    for (const auto& [i, x] : snapshotDelete(v)) v[static_cast<std::size_t>(i)] = x;
    CHECK(v[kSnapUsed + 0] < 0.5);
}

TEST(choirforge_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
