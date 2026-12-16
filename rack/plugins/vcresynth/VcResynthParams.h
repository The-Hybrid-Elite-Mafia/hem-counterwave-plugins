// HEM VoiceCircuit Vocal Resynthesis Engine - parameters (Plate Vault "HEM VOICECIRCUIT").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::vcrs {

// one synth engine's controls, in this order, from engA() / engB()
enum EngineParam : int {
    kEnable = 0, kOscX, kOscY, kCharacter, kHarm, kCoarse, kFine, kUnison, kSpread, kFilter, kReso, kEngGain, kEngParams
};
enum : int {
    kVoiceSrc = 0, kVoiceGate, kVoiceGain,
    kCarrierSrc, kCarrierDrive, kCarrierGain,
    kNoteSrc, kMinNote, kTolerance,
    kArpOn, kArpRange, kArpDir, kArpRate, kArpSync,
    kRoot, kScale, kMap0, kLock = kMap0 + 12,
    kEngA, kEngB = kEngA + kEngParams,
    kFocus = kEngB + kEngParams, kShift, kSpeed, kDynamics, kPan, kFmtGain,
    kAToMix, kBToMix, kRouting,
    kBands, kMidiOut,
    kMixVoice, kToneVoice, kMixSynth, kToneSynth, kMixProc, kToneProc, kLimiter,
    kBreath, kClarity, kCorrection, kHarmonics, kMix, kOutput,
    kFxSel,
    kChOn, kChRate, kChDepth, kChMix,
    kDlOn, kDlFilter, kDlTime, kDlSync, kDlFeedback, kDlMix,
    kRvOn, kRvDecay, kRvDamp, kRvMix,
    kDrOn, kDrDrive, kDrTone, kDrMix,
    kBypass,
    kNumParams
};
inline constexpr int engA(int p) { return kEngA + p; }
inline constexpr int engB(int p) { return kEngB + p; }
inline constexpr int eng(int e, int p) { return (e == 0 ? kEngA : kEngB) + p; }
enum VoiceSrc { kMic = 0, kSideVoice };
enum CarrierSrc { kInternal = 0, kExternal };
enum NoteSrc { kMidiNotes = 0, kAutoNotes };
enum ArpDir { kUp = 0, kDown, kUpDown, kRandom };
enum Scale { kChromatic = 0, kMajor, kMinor, kDorian, kMixolydian, kHarmMinor, kMajPent, kMinPent, kBlues, kCustom };
enum Routing { kParallel = 0, kSeries };
enum FxSel { kSelChorus = 0, kSelDelay, kSelReverb, kSelDrive };
inline constexpr double kGateOff = -80.0;
inline constexpr int kMinNoteLo = 24; // MIN NOTE list starts at C1
inline constexpr int bandCount(double sel) { return sel < 0.5 ? 16 : sel < 1.5 ? 24 : 32; }
unsigned scaleMask(int scale);        // bit n = n semitones above ROOT allowed (CUSTOM: 0, read the MAP toggles)
double divisionBeats(int index);      // SYNC divisions, index 0..kDivisions-1
inline constexpr int kDivisions = 9;  // 1/1 1/2 1/4 1/4T 1/8 1/8T 1/16 1/16T 1/32
const char* divisionName(int index);
int nearestDivision(double seconds, double bpm);

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::vcrs
