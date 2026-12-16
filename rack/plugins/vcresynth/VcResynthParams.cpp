// HEM VoiceCircuit Vocal Resynthesis Engine - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VcResynthParams.h"

#include <cmath>

namespace hem::vcrs {
using namespace hem::rack;

unsigned scaleMask(int scale) {
    constexpr unsigned m[10] = {0xFFF, 0xAB5, 0x5AD, 0x6AD, 0x6B5, 0x9AD, 0x295, 0x4A9, 0x4E9, 0x000};
    return m[std::clamp(scale, 0, 9)];
}
double divisionBeats(int index) {
    constexpr double b[kDivisions] = {4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
    return b[std::clamp(index, 0, kDivisions - 1)];
}
const char* divisionName(int index) {
    static const char* n[kDivisions] = {"1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
    return n[std::clamp(index, 0, kDivisions - 1)];
}
int nearestDivision(double seconds, double bpm) {
    int best = 0;
    double bd = 1e9;
    for (int k = 0; k < kDivisions; ++k) {
        const double d = std::fabs(std::log(divisionBeats(k) * 60.0 / bpm / std::max(1e-4, seconds)));
        if (d < bd) { bd = d; best = k; }
    }
    return best;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: gains / drives / amounts / tones 0, GATE off, ARP off, FX slots off, VOICE and SYNTH mixer levels 0,
    // ENGINE B off. Working numbers: PROCESSED level 100 % (the vocoder is the point of the unit), NOTE SOURCE AUTO (it
    // plays with no MIDI), CORRECTION 100 % (AUTO notes land on the scale), filters open, FOCUS 50, SPEED 20 ms, MIX
    // 100 %, LIMITER on, every FX slot's own MIX at a usable level for the moment the slot is switched on.
    p[kVoiceSrc] = list("Voice Source", {"MIC", "SIDECHAIN"}, kMic);
    p[kVoiceGate] = lin("Voice Gate", "dB", kGateOff, 0.0, kGateOff, 1);
    p[kVoiceGain] = lin("Voice Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kCarrierSrc] = list("Carrier Source", {"INTERNAL", "EXTERNAL"}, kInternal);
    p[kCarrierDrive] = lin("Carrier Drive", "%", 0.0, 100.0, 0.0, 0);
    p[kCarrierGain] = lin("Carrier Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kNoteSrc] = list("Note Source", {"MIDI", "AUTO"}, kAutoNotes);
    {
        static const char* nn[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        std::vector<std::string> notes;
        for (int n = kMinNoteLo; n <= 72; ++n) notes.push_back(std::string(nn[n % 12]) + std::to_string(n / 12 - 1));
        p[kMinNote] = list("Min Note", notes, 36 - kMinNoteLo); // C2
    }
    p[kTolerance] = lin("Tolerance", "c", 0.0, 100.0, 30.0, 0);
    p[kArpOn] = toggle("Arp On", false);
    p[kArpRange] = list("Arp Range", {"1 OCT", "2 OCT", "3 OCT", "4 OCT"}, 0);
    p[kArpDir] = list("Arp Direction", {"UP", "DOWN", "UP-DOWN", "RANDOM"}, kUp);
    p[kArpRate] = logp("Arp Rate", "Hz", 0.5, 20.0, 4.0, 2);
    p[kArpSync] = toggle("Arp Sync", false);
    p[kRoot] = list("Root", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0);
    p[kScale] = list("Scale", {"CHROMATIC", "MAJOR", "MINOR", "DORIAN", "MIXOLYDIAN", "HARM MINOR", "MAJ PENT", "MIN PENT", "BLUES", "CUSTOM"}, kChromatic);
    for (int k = 0; k < 12; ++k) p[kMap0 + k] = toggle("Map " + std::to_string(k), true);
    p[kLock] = toggle("Lock", false);
    for (int e = 0; e < 2; ++e) {
        const std::string n = e == 0 ? "A " : "B ";
        p[eng(e, kEnable)] = toggle("Engine " + n + "Enable", e == 0);
        p[eng(e, kOscX)] = lin("Engine " + n + "Osc X", "%", 0.0, 100.0, 0.0, 0);
        p[eng(e, kOscY)] = lin("Engine " + n + "Osc Y", "%", 0.0, 100.0, 0.0, 0);
        p[eng(e, kCharacter)] = lin("Engine " + n + "Character", "%", 0.0, 100.0, 0.0, 0);
        p[eng(e, kHarm)] = lin("Engine " + n + "Harmonics", "%", 0.0, 100.0, 0.0, 0);
        p[eng(e, kCoarse)] = lin("Engine " + n + "Coarse", "st", -24.0, 24.0, 0.0, 0);
        p[eng(e, kFine)] = lin("Engine " + n + "Fine", "c", -100.0, 100.0, 0.0, 0);
        p[eng(e, kUnison)] = list("Engine " + n + "Unison", {"1", "2", "3", "4", "5", "6", "7"}, 0);
        p[eng(e, kSpread)] = lin("Engine " + n + "Spread", "%", 0.0, 100.0, 0.0, 0);
        p[eng(e, kFilter)] = logp("Engine " + n + "Filter", "Hz", 100.0, 20000.0, 20000.0, 0);
        p[eng(e, kReso)] = lin("Engine " + n + "Reso", "%", 0.0, 100.0, 0.0, 0);
        p[eng(e, kEngGain)] = lin("Engine " + n + "Gain", "dB", -24.0, 12.0, 0.0, 1);
    }
    p[kFocus] = lin("Formant Focus", "%", 0.0, 100.0, 50.0, 0);
    p[kShift] = lin("Formant Shift", "st", -12.0, 12.0, 0.0, 1);
    p[kSpeed] = logp("Formant Speed", "ms", 1.0, 200.0, 20.0, 1);
    p[kDynamics] = lin("Formant Dynamics", "%", 0.0, 100.0, 0.0, 0);
    p[kPan] = lin("Formant Pan", "", -100.0, 100.0, 0.0, 0);
    p[kFmtGain] = lin("Formant Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kAToMix] = toggle("A to Mix", true);
    p[kBToMix] = toggle("B to Mix", true);
    p[kRouting] = list("Routing", {"PARALLEL", "SERIES"}, kParallel);
    p[kBands] = list("Bands", {"16 BANDS", "24 BANDS", "32 BANDS"}, 1);
    p[kMidiOut] = toggle("MIDI Out", false);
    p[kMixVoice] = lin("Mixer Voice", "%", 0.0, 100.0, 0.0, 0);
    p[kToneVoice] = lin("Mixer Voice Tone", "", -100.0, 100.0, 0.0, 0);
    p[kMixSynth] = lin("Mixer Synth", "%", 0.0, 100.0, 0.0, 0);
    p[kToneSynth] = lin("Mixer Synth Tone", "", -100.0, 100.0, 0.0, 0);
    p[kMixProc] = lin("Mixer Processed", "%", 0.0, 100.0, 100.0, 0);
    p[kToneProc] = lin("Mixer Processed Tone", "", -100.0, 100.0, 0.0, 0);
    p[kLimiter] = toggle("Limiter", true);
    p[kBreath] = lin("Breath", "%", 0.0, 100.0, 0.0, 0);
    p[kClarity] = lin("Clarity", "%", 0.0, 100.0, 0.0, 0);
    p[kCorrection] = lin("Correction", "%", 0.0, 100.0, 100.0, 0);
    p[kHarmonics] = lin("Harmony", "%", 0.0, 100.0, 0.0, 0);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kFxSel] = list("FX Slot View", {"CHORUS", "DELAY", "REVERB", "DRIVE"}, kSelDelay);
    p[kFxSel].display = true;
    p[kChOn] = toggle("Chorus On", false);
    p[kChRate] = logp("Chorus Rate", "Hz", 0.1, 5.0, 0.8, 2);
    p[kChDepth] = lin("Chorus Depth", "%", 0.0, 100.0, 50.0, 0);
    p[kChMix] = lin("Chorus Mix", "%", 0.0, 100.0, 50.0, 0);
    p[kDlOn] = toggle("Delay On", false);
    p[kDlFilter] = logp("Delay Filter", "Hz", 500.0, 20000.0, 6000.0, 0);
    p[kDlTime] = logp("Delay Time", "ms", 10.0, 2000.0, 375.0, 0);
    p[kDlSync] = toggle("Delay Sync", false);
    p[kDlFeedback] = lin("Delay Feedback", "%", 0.0, 90.0, 35.0, 0);
    p[kDlMix] = lin("Delay Mix", "%", 0.0, 100.0, 30.0, 0);
    p[kRvOn] = toggle("Reverb On", false);
    p[kRvDecay] = logp("Reverb Decay", "s", 0.3, 8.0, 2.0, 2);
    p[kRvDamp] = logp("Reverb Damp", "Hz", 1000.0, 20000.0, 8000.0, 0);
    p[kRvMix] = lin("Reverb Mix", "%", 0.0, 100.0, 25.0, 0);
    p[kDrOn] = toggle("Drive On", false);
    p[kDrDrive] = lin("Drive Amount", "%", 0.0, 100.0, 40.0, 0);
    p[kDrTone] = lin("Drive Tone", "", -100.0, 100.0, 0.0, 0);
    p[kDrMix] = lin("Drive Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kBypass] = toggle("Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Classic Robot", {{engA(kOscX), 0.0}, {engA(kUnison), 2.0}, {engA(kSpread), 25.0}, {kBreath, 30.0}, {kClarity, 30.0}}},
        {"Daft Choir", {{engA(kUnison), 6.0}, {engA(kSpread), 60.0}, {engB(kEnable), 1.0}, {engB(kCoarse), -12.0}, {engB(kOscX), 50.0},
                        {kHarmonics, 70.0}, {kScale, kMajor}, {kChOn, 1.0}, {kRvOn, 1.0}, {kBreath, 25.0}}},
        {"Talkbox Lead", {{engA(kOscX), 70.0}, {engA(kCharacter), 40.0}, {engA(kFilter), 5000.0}, {kFocus, 75.0}, {kSpeed, 8.0},
                          {kCorrection, 60.0}, {kBreath, 20.0}}},
        {"Dark Bass Voice", {{engA(kCoarse), -12.0}, {engA(kFilter), 2500.0}, {engA(kReso), 30.0}, {kShift, -4.0}, {kClarity, 0.0},
                             {kDrOn, 1.0}, {kDrDrive, 35.0}}},
        {"Bright Pad Vocoder", {{engA(kUnison), 4.0}, {engA(kSpread), 80.0}, {engA(kOscY), 15.0}, {kClarity, 60.0}, {kSpeed, 60.0},
                                {kRvOn, 1.0}, {kRvDecay, 4.0}, {kRvMix, 35.0}, {kChOn, 1.0}, {kOutput, -5.0}}},
        {"Arp Voice", {{kArpOn, 1.0}, {kArpRange, 1.0}, {kArpRate, 8.0}, {kHarmonics, 100.0}, {kScale, kMinor}, {kDlOn, 1.0}}},
        {"Series Growl", {{engB(kEnable), 1.0}, {kRouting, kSeries}, {engA(kCharacter), 70.0}, {engB(kFilter), 1800.0}, {engB(kReso), 60.0},
                          {engB(kOscX), 100.0}}},
        {"Whisper Machine", {{engA(kOscY), 100.0}, {kBreath, 60.0}, {kSpeed, 40.0}, {kMixVoice, 15.0}}},
        {"Voice + Synth Blend", {{kMixVoice, 40.0}, {kMixProc, 80.0}, {kMixSynth, 10.0}, {kToneSynth, -60.0}}},
        {"Slap Echo Robot", {{kDlOn, 1.0}, {kDlTime, 120.0}, {kDlFeedback, 20.0}, {kDlMix, 35.0}, {kBreath, 25.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::vcrs
