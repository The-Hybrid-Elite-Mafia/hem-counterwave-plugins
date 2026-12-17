// HEM ChoirForge - parameters (Plate Vault "HEM CHOIRFORGE": eight-voice harmony engine).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <utility>
#include <vector>

namespace hem::choirforge {

inline constexpr int kVoices = 8, kSnaps = 8, kModSources = 9;
// per voice: kPerVoice parameters starting at voice * kPerVoice
enum VoiceParam : int {
    kOn = 0, kSolo, kPitch, kFine, kFormant, kDelay, kDelaySync, kFeedback, kFilter, kFilterType, kPan, kLevel, kFixed, kHarmony,
    kPerVoice
};
inline constexpr int kG = kVoices * kPerVoice;
enum : int {
    kKey = kG, kScale, kChord, kLock, kTimeTol, kCentsTol, kGlide, kGlideSync, kFormantComp, kGlobalPitch, kGlobalFormant, kSpread,
    kMapMode, kScaleNote0, // 12 custom-scale toggles C..B
    kSourceIn = kScaleNote0 + 12, kCorrection, kOutput, kSnapshot,
    kModDepth0,                                   // kModSources depths
    kModTarget0 = kModDepth0 + kModSources,       // kModSources targets
    kLfoRate0 = kModTarget0 + kModSources,        // 4 LFO rates
    kLfoShape0 = kLfoRate0 + 4,                   // 4 LFO shapes
    kEnvAttack0 = kLfoShape0 + 4,                 // 2 envelope attacks
    kEnvRelease0 = kEnvAttack0 + 2,               // 2 envelope releases
    kBypass = kEnvRelease0 + 2,
    kVoiceSel, kTab, kModSel,                     // display only
    kSnapData,                                    // hidden: kSnaps x kVoices x {pitch, fixed}
    kSnapUsed = kSnapData + kSnaps * kVoices * 2, // hidden: kSnaps flags
    kNumParams = kSnapUsed + kSnaps
};
enum FilterType { kLp = 0, kHp, kBp };
enum Scale { kMajor = 0, kMinor, kHarmMinor, kDorian, kMixolydian, kPentMajor, kPentMinor, kBlues, kChromatic, kCustom };
enum Chord { kAuto = 0, kMajTriad, kMinTriad, kSus4, kDom7, kMaj7, kMin7, kPower };
enum MapMode { kSemitones = 0, kScaleSteps, kMidiNotes };
enum Correction { kCorrOff = 0, kSoft, kStrong, kToNotes };
enum Tab { kTabGlobal = 0, kTabMapping, kTabModulation, kTabMixer };
enum ModSource { kLfo1 = 0, kLfo2, kLfo3, kLfo4, kEnv1, kEnv2, kLoud, kTrack, kSpreadSrc };
enum LfoShape { kSine = 0, kTriangle, kSquare, kSampleHold };
// modulation targets: OFF, ALL x 6, then voice n pitch / pan / level
enum ModTarget { kTOff = 0, kTAllPitch, kTAllFormant, kTAllPan, kTAllLevel, kTAllDelay, kTAllFilter, kTVoicePitch0, kTVoicePan0 = kTVoicePitch0 + 8,
                 kTVoiceLevel0 = kTVoicePan0 + 8, kNumTargets = kTVoiceLevel0 + 8 };
inline constexpr int kFixedOff = 23;            // FIXED NOTE list index 0 = OFF, then MIDI 24 (C1) .. 96 (C7)
inline int vp(int voice, int p) { return voice * kPerVoice + p; }
inline int snapIdx(int snap, int voice, int what) { return kSnapData + (snap * kVoices + voice) * 2 + what; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// the scale as a 12-bit mask of pitch classes relative to the key (bit 0 = the key's root); CUSTOM reads the toggles
unsigned scaleMask(const std::vector<double>& v);
unsigned scaleMask(int scale, const double* customToggles);
// GENERATE NOTES (the dice): voice PITCH values for the CHORD (AUTO = from the scale) in the current MAPPING MODE,
// `variant` picks the voicing (inversion / octave layout). Returns (index, plain) moves.
std::vector<std::pair<int, double>> generateNotes(const std::vector<double>& v, unsigned variant);
// SNAPSHOT ADD / DELETE: store the voice PITCH + FIXED NOTE into the next free slot (and select it) / clear the slot
std::vector<std::pair<int, double>> snapshotAdd(const std::vector<double>& v);
std::vector<std::pair<int, double>> snapshotDelete(const std::vector<double>& v);

} // namespace hem::choirforge
