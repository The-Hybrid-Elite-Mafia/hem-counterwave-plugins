// HEM VoiceCircuit Vocal Channel - parameters (Plate Vault "HEM VOICECIRCUIT vocal channel").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::vcch {

enum : int {
    kInput = 0,
    kGateThr, kGateAttack, kGateRelease,
    kCompThr, kCompRatio, kCompGain,
    kDsFreq, kDsThr, kDsRange,
    kEqLow, kEqHigh,
    kSatDrive, kSatTone, kSatMix,
    kAirAmount, kAirFreq, kAirMix,
    kPitch, kFormant, kPfMix, kLink,
    kKey, kScale, kRange, kReference,
    kBody, kPresence, kClarity, kDepth, kWidth,
    kFxType, kFxRate, kFxTime, kFxMix,
    kOutput, kActive, kBypass,
    kNumParams
};
enum Scale { kScaleOff = 0, kChromatic, kMajor, kMinor, kMajPent, kMinPent, kBlues };
enum Range { kLowVoice = 0, kMidVoice, kHighVoice };
enum FxType { kChorus = 0, kDelay, kReverb };
inline constexpr double referenceHz(double index) { return 430.0 + index; } // REFERENCE list item -> A4 in Hz
inline constexpr double kGateOff = -80.0; // GATE THRESHOLD at its bottom = gate off

// fixed working frequencies of the tone sections
inline constexpr double kLowHz = 120.0, kHighHz = 8000.0, kBodyHz = 200.0, kPresHz = 3500.0, kMudHz = 450.0, kClearHz = 2500.0;

// what RATE / TIME mean for each FX type (0..100 % -> real units)
double fxRateValue(int type, double pct); // CHORUS: LFO Hz   DELAY: feedback %   REVERB: pre-delay ms
double fxTimeValue(int type, double pct); // CHORUS: delay ms DELAY: time ms      REVERB: decay s

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::vcch
