// HEM ChoirForge - parameter table, presets, the GENERATE NOTES and SNAPSHOT helpers.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChoirForgeParams.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace hem::choirforge {
using namespace hem::rack;

namespace {
std::vector<std::string> noteNames() {
    static const char* n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    std::vector<std::string> v{"OFF"};
    for (int m = 24; m <= 96; ++m) v.push_back(std::string(n[m % 12]) + std::to_string(m / 12 - 1));
    return v;
}
std::vector<std::string> targetNames() {
    std::vector<std::string> v{"OFF", "ALL PITCH", "ALL FORMANT", "ALL PAN", "ALL LEVEL", "ALL DELAY", "ALL FILTER"};
    for (const char* k : {"PITCH", "PAN", "LEVEL"})
        for (int i = 1; i <= kVoices; ++i) v.push_back("VOICE " + std::to_string(i) + " " + k);
    return v;
}
} // namespace

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every voice PITCH / FINE / FORMANT / DELAY / FEEDBACK / PAN 0, LEVEL 0 dB, FILTER open, FIXED NOTE OFF;
    // the HARMONY mix faders sit at the bottom (-INF): out of the box only the lead is heard, unchanged.
    // Working numbers: TIME TOLERANCE 25 ms, CENTS TOLERANCE 15 cents, LFO rates, envelope times, SOURCE / OUTPUT 0 dB.
    for (int v = 0; v < kVoices; ++v) {
        const std::string n = "Voice " + std::to_string(v + 1) + " ";
        p[static_cast<std::size_t>(vp(v, kOn))] = toggle(n + "On", true);
        p[static_cast<std::size_t>(vp(v, kSolo))] = toggle(n + "Solo", false);
        p[static_cast<std::size_t>(vp(v, kPitch))] = lin(n + "Pitch", "st", -24.0, 24.0, 0.0, 0);
        p[static_cast<std::size_t>(vp(v, kFine))] = lin(n + "Fine", "cents", -100.0, 100.0, 0.0, 0);
        p[static_cast<std::size_t>(vp(v, kFormant))] = lin(n + "Formant", "st", -12.0, 12.0, 0.0, 1);
        p[static_cast<std::size_t>(vp(v, kDelay))] = lin(n + "Delay", "ms", 0.0, 500.0, 0.0, 0);
        p[static_cast<std::size_t>(vp(v, kDelaySync))] = toggle(n + "Delay Sync", false);
        p[static_cast<std::size_t>(vp(v, kFeedback))] = lin(n + "Feedback", "%", 0.0, 90.0, 0.0, 0);
        p[static_cast<std::size_t>(vp(v, kFilter))] = logp(n + "Filter", "Hz", 20.0, 20000.0, 20000.0, 0);
        p[static_cast<std::size_t>(vp(v, kFilterType))] = list(n + "Filter Type", {"LP", "HP", "BP"}, kLp);
        p[static_cast<std::size_t>(vp(v, kPan))] = lin(n + "Pan", "", -100.0, 100.0, 0.0, 0);
        p[static_cast<std::size_t>(vp(v, kLevel))] = lin(n + "Level", "dB", -24.0, 6.0, 0.0, 1);
        p[static_cast<std::size_t>(vp(v, kFixed))] = list(n + "Fixed Note", noteNames(), 0);
        p[static_cast<std::size_t>(vp(v, kHarmony))] = lin(n + "Harmony Fader", "dB", -60.0, 6.0, -60.0, 1);
        p[static_cast<std::size_t>(vp(v, kHarmony))].offText = "-INF";
    }
    p[kKey] = list("Key", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0);
    p[kScale] = list("Scale", {"MAJOR", "MINOR", "HARM MINOR", "DORIAN", "MIXOLYDIAN", "PENT MAJOR", "PENT MINOR", "BLUES", "CHROMATIC", "CUSTOM"},
                     kMajor);
    p[kChord] = list("Chord", {"AUTO", "MAJOR", "MINOR", "SUS4", "7TH", "MAJ7", "MIN7", "POWER"}, kAuto);
    p[kChord].display = true; // only used by GENERATE NOTES
    p[kLock] = toggle("Scale Lock", false);
    p[kTimeTol] = lin("Time Tolerance", "ms", 0.0, 200.0, 25.0, 0);
    p[kCentsTol] = lin("Cents Tolerance", "cents", 0.0, 50.0, 15.0, 0);
    p[kGlide] = lin("Glide", "ms", 0.0, 500.0, 0.0, 0);
    p[kGlideSync] = toggle("Glide Sync", false);
    p[kFormantComp] = lin("Formant Comp", "%", 0.0, 100.0, 0.0, 0);
    p[kGlobalPitch] = lin("Global Pitch", "st", -12.0, 12.0, 0.0, 0);
    p[kGlobalFormant] = lin("Global Formant", "st", -12.0, 12.0, 0.0, 1);
    p[kSpread] = lin("Spread", "%", 0.0, 100.0, 0.0, 0);
    p[kMapMode] = list("Mapping Mode", {"SEMITONES", "SCALE STEPS", "MIDI NOTES"}, kSemitones);
    static const char* pc[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    constexpr bool major[12] = {true, false, true, false, true, true, false, true, false, true, false, true};
    for (int k = 0; k < 12; ++k) p[static_cast<std::size_t>(kScaleNote0 + k)] = toggle(std::string("Custom Scale ") + pc[k], major[k]);
    p[kSourceIn] = lin("Source Input", "dB", -60.0, 12.0, 0.0, 1);
    p[kSourceIn].offText = "-INF";
    p[kCorrection] = list("Correction", {"OFF", "SOFT", "STRONG", "TO NOTES"}, kCorrOff);
    p[kOutput] = lin("Output", "dB", -60.0, 12.0, 0.0, 1);
    p[kOutput].offText = "-INF";
    p[kSnapshot] = list("Snapshot", {"01", "02", "03", "04", "05", "06", "07", "08"}, 0);
    static const char* src[kModSources] = {"LFO1", "LFO2", "LFO3", "LFO4", "ENV1", "ENV2", "LOUD", "TRACK", "SPREAD"};
    for (int s = 0; s < kModSources; ++s) {
        p[static_cast<std::size_t>(kModDepth0 + s)] = lin(std::string(src[s]) + " Depth", "%", -100.0, 100.0, 0.0, 0);
        p[static_cast<std::size_t>(kModTarget0 + s)] = list(std::string(src[s]) + " Assign To", targetNames(), kTOff);
    }
    constexpr double rates[4] = {1.0, 0.5, 2.0, 4.0};
    for (int l = 0; l < 4; ++l) {
        p[static_cast<std::size_t>(kLfoRate0 + l)] = logp("LFO" + std::to_string(l + 1) + " Rate", "Hz", 0.05, 10.0, rates[l], 2);
        p[static_cast<std::size_t>(kLfoShape0 + l)] = list("LFO" + std::to_string(l + 1) + " Shape", {"SINE", "TRIANGLE", "SQUARE", "S&H"}, kSine);
    }
    for (int e = 0; e < 2; ++e) {
        p[static_cast<std::size_t>(kEnvAttack0 + e)] = logp("ENV" + std::to_string(e + 1) + " Attack", "ms", 1.0, 1000.0, 10.0, 0);
        p[static_cast<std::size_t>(kEnvRelease0 + e)] = logp("ENV" + std::to_string(e + 1) + " Release", "ms", 10.0, 3000.0, 200.0, 0);
    }
    p[kBypass] = toggle("Master Bypass", false);
    p[kVoiceSel] = list("Selected Voice", {"1", "2", "3", "4", "5", "6", "7", "8"}, 0);
    p[kTab] = list("Page", {"GLOBAL", "MAPPING", "MODULATION", "MIXER"}, kTabGlobal);
    p[kModSel] = list("Selected Source", {"LFO1", "LFO2", "LFO3", "LFO4", "ENV1", "ENV2", "LOUD", "TRACK", "SPREAD"}, 0);
    for (int i : {kVoiceSel, kTab, kModSel}) p[static_cast<std::size_t>(i)].display = true;
    for (int s = 0; s < kSnaps; ++s) {
        for (int v = 0; v < kVoices; ++v) {
            const std::string n = "Snap " + std::to_string(s + 1) + " V" + std::to_string(v + 1);
            p[static_cast<std::size_t>(snapIdx(s, v, 0))] = lin(n + " Pitch", "st", -24.0, 24.0, 0.0, 0);
            p[static_cast<std::size_t>(snapIdx(s, v, 1))] = lin(n + " Fixed", "", 0.0, 73.0, 0.0, 0);
            p[static_cast<std::size_t>(snapIdx(s, v, 0))].hidden = true;
            p[static_cast<std::size_t>(snapIdx(s, v, 1))].hidden = true;
        }
        p[static_cast<std::size_t>(kSnapUsed + s)] = toggle("Snap " + std::to_string(s + 1) + " Used", false);
        p[static_cast<std::size_t>(kSnapUsed + s)].hidden = true;
    }
    return p;
}

unsigned scaleMask(int scale, const double* t) {
    switch (scale) {
    case kMinor: return 0b010110101101;      // 0 2 3 5 7 8 10
    case kHarmMinor: return 0b100110101101;  // 0 2 3 5 7 8 11
    case kDorian: return 0b011010101101;     // 0 2 3 5 7 9 10
    case kMixolydian: return 0b011010110101; // 0 2 4 5 7 9 10
    case kPentMajor: return 0b001010010101;  // 0 2 4 7 9
    case kPentMinor: return 0b010010101001;  // 0 3 5 7 10
    case kBlues: return 0b010011101001;      // 0 3 5 6 7 10
    case kChromatic: return 0xFFF;
    case kCustom: {
        unsigned m = 0;
        for (int k = 0; k < 12; ++k)
            if (t && t[k] > 0.5) m |= 1u << k;
        return m ? m : 0xFFF;
    }
    default: return 0b101010110101; // major 0 2 4 5 7 9 11
    }
}

unsigned scaleMask(const std::vector<double>& v) {
    // custom toggles are absolute pitch classes (C..B): rotate them so bit 0 = the key's root
    const int key = static_cast<int>(std::lround(v[kKey]));
    double rel[12];
    for (int k = 0; k < 12; ++k) rel[k] = v[static_cast<std::size_t>(kScaleNote0 + (k + key) % 12)];
    return scaleMask(static_cast<int>(std::lround(v[kScale])), rel);
}

std::vector<std::pair<int, double>> generateNotes(const std::vector<double>& v, unsigned variant) {
    const int mode = static_cast<int>(std::lround(v[kMapMode]));
    const int chord = static_cast<int>(std::lround(v[kChord]));
    std::array<int, 4> tones{};
    int n = 3;
    if (mode == kScaleSteps || chord == kAuto) {
        // diatonic: stacked thirds in the key (scale steps 0, 2, 4, 6)
        tones = {0, 2, 4, 6};
        n = 3;
        if (mode != kScaleSteps) {
            // AUTO in SEMITONES: the root chord of the scale in semitones
            const unsigned m = scaleMask(v);
            std::array<int, 12> deg{};
            int c = 0;
            for (int k = 0; k < 12; ++k)
                if (m & (1u << k)) deg[static_cast<std::size_t>(c++)] = k;
            const auto step = [&](int s) { return deg[static_cast<std::size_t>(s % std::max(1, c))] + 12 * (s / std::max(1, c)); };
            tones = {0, step(2), step(4), step(6)};
        }
    } else {
        switch (chord) {
        case kMinTriad: tones = {0, 3, 7, 12}; break;
        case kSus4: tones = {0, 5, 7, 12}; break;
        case kDom7: tones = {0, 4, 7, 10}; n = 4; break;
        case kMaj7: tones = {0, 4, 7, 11}; n = 4; break;
        case kMin7: tones = {0, 3, 7, 10}; n = 4; break;
        case kPower: tones = {0, 7, 12, 19}; n = 2; break;
        default: tones = {0, 4, 7, 12};
        }
    }
    const int oct = mode == kScaleSteps ? 7 : 12;
    // voicing list: chord tones above, then below, then octaves; `variant` rotates the inversion and the order
    std::vector<int> pool;
    for (int o : {0, -1, 1, -2})
        for (int k = 0; k < n; ++k) {
            const int t = tones[static_cast<std::size_t>(k)] + o * oct;
            if (t != 0 && std::abs(t) <= 24) pool.push_back(t);
        }
    const unsigned rot = variant % static_cast<unsigned>(std::max<std::size_t>(1, n));
    std::vector<std::pair<int, double>> out;
    for (int vo = 0; vo < kVoices; ++vo) {
        const std::size_t i = (static_cast<std::size_t>(vo) + rot) % pool.size();
        int t = pool[i];
        if ((variant / 3) % 2 == 1 && vo % 2 == 1) t = std::clamp(t + (t > 0 ? -oct : oct), -24, 24);
        out.emplace_back(vp(vo, kPitch), static_cast<double>(t));
    }
    return out;
}

std::vector<std::pair<int, double>> snapshotAdd(const std::vector<double>& v) {
    std::vector<std::pair<int, double>> out;
    int slot = -1;
    for (int s = 0; s < kSnaps; ++s)
        if (v[static_cast<std::size_t>(kSnapUsed + s)] < 0.5) { slot = s; break; }
    if (slot < 0) slot = static_cast<int>(std::lround(v[kSnapshot])); // all full: overwrite the current one
    for (int vo = 0; vo < kVoices; ++vo) {
        out.emplace_back(snapIdx(slot, vo, 0), v[static_cast<std::size_t>(vp(vo, kPitch))]);
        out.emplace_back(snapIdx(slot, vo, 1), v[static_cast<std::size_t>(vp(vo, kFixed))]);
    }
    out.emplace_back(kSnapUsed + slot, 1.0);
    out.emplace_back(kSnapshot, static_cast<double>(slot));
    return out;
}

std::vector<std::pair<int, double>> snapshotDelete(const std::vector<double>& v) {
    const int slot = static_cast<int>(std::lround(v[kSnapshot]));
    std::vector<std::pair<int, double>> out;
    for (int vo = 0; vo < kVoices; ++vo) {
        out.emplace_back(snapIdx(slot, vo, 0), 0.0);
        out.emplace_back(snapIdx(slot, vo, 1), 0.0);
    }
    out.emplace_back(kSnapUsed + slot, 0.0);
    return out;
}

std::vector<Preset> presets() {
    const auto V = [](int voice, int k) { return vp(voice - 1, k); };
    auto harm = [&](std::initializer_list<std::pair<int, double>> pitches, double fader) {
        std::vector<std::pair<int, double>> s;
        int i = 1;
        for (const auto& [voice, pitch] : pitches) {
            (void)i;
            s.push_back({V(voice, kPitch), pitch});
            s.push_back({V(voice, kHarmony), fader});
        }
        return s;
    };
    auto add = [](std::vector<std::pair<int, double>> a, std::initializer_list<std::pair<int, double>> b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    return {
        {"Init", {}},
        {"Epic Choir", add(harm({{1, 7}, {2, 4}, {3, 12}, {4, -5}, {5, -12}, {6, 16}, {7, 19}, {8, -8}}, -10.0),
                           {{kMapMode, kSemitones}, {kLock, 1.0}, {kSpread, 70.0}, {kFormantComp, 60.0}, {kGlide, 40.0}, {kSourceIn, -2.0},
                            {kOutput, -4.0}})},
        {"Third Above (in key)", add(harm({{1, 2}}, -4.0), {{kMapMode, kScaleSteps}, {V(1, kPan), -30.0}})},
        {"Thirds & Fifths (in key)", add(harm({{1, 2}, {2, 4}}, -6.0), {{kMapMode, kScaleSteps}, {V(1, kPan), -40.0}, {V(2, kPan), 40.0}})},
        {"Octave Stack", add(harm({{1, 12}, {2, -12}}, -8.0), {{kFormantComp, 100.0}, {V(1, kPan), -25.0}, {V(2, kPan), 25.0}})},
        {"Country Harmony", add(harm({{1, 2}, {2, -3}}, -6.0),
                                {{kMapMode, kScaleSteps}, {V(1, kPan), -35.0}, {V(2, kPan), 35.0}, {V(1, kDelay), 18.0}, {V(2, kDelay), 26.0}})},
        {"Wide Doubles", add(harm({{1, 0}, {2, 0}, {3, 0}, {4, 0}}, -10.0),
                             {{V(1, kFine), -12.0}, {V(2, kFine), 12.0}, {V(3, kFine), -7.0}, {V(4, kFine), 7.0}, {V(1, kDelay), 15.0},
                              {V(2, kDelay), 23.0}, {V(3, kDelay), 31.0}, {V(4, kDelay), 9.0}, {kSpread, 100.0}})},
        {"Low Monk Drone", add(harm({{1, -12}, {2, -24}}, -11.0), {{V(1, kFormant), -3.0}, {V(2, kFormant), -5.0}, {kFormantComp, 80.0}})},
        {"Robot Chord (Fixed)", add(harm({{1, 0}, {2, 0}, {3, 0}}, -12.0),
                                    {{V(1, kFixed), 60 - kFixedOff}, {V(2, kFixed), 64 - kFixedOff}, {V(3, kFixed), 67 - kFixedOff}})},
        {"Keyboard Choir (MIDI)", add(harm({{1, 0}, {2, 0}, {3, 0}, {4, 0}}, -8.0), {{kMapMode, kMidiNotes}, {kSpread, 60.0}})},
        {"Shimmer Swirl", add(harm({{1, 12}, {2, 19}}, -12.0),
                              {{kModTarget0 + static_cast<int>(kLfo1), kTAllPan}, {kModDepth0 + static_cast<int>(kLfo1), 60.0}, {V(1, kFeedback), 40.0}, {V(1, kDelay), 250.0},
                               {V(2, kFilter), 6000.0}})},
        {"Custom", {}},
    };
}

} // namespace hem::choirforge
