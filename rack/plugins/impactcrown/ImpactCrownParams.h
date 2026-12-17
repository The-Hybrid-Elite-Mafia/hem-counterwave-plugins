// HEM ImpactCrown - parameters (Plate Vault "HEM IMPACTCROWN": enhancement + loudness).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::impactcrown {

enum : int {
    kInput = 0, kSens,
    kLowOn, kLow, kNote, kBodyOn, kBody, kEnhOn, kEnhance, kHighOn, kHigh,
    kFocus, kPunch, kImage,
    kDrive, kFinal, kCeiling, kOutAtt, kBypass, kNumParams
};
enum Sens { kSensLow = 0, kSensMed, kSensHigh };
enum Final { kClip = 0, kLimit };

// the LOW band's tuned note: D1 .. D#2 (default G1 = 49 Hz)
constexpr std::array<double, 14> kNoteHz{36.71, 38.89, 41.20, 43.65, 46.25, 49.00, 51.91, 55.00, 58.27, 61.74, 65.41, 69.30, 73.42, 77.78};
constexpr int kDefaultNote = 5;
// SENSITIVITY: the level where ENHANCE and DYNAMIC PUNCH start working (LOW needs a loud signal, HIGH reacts to quiet)
inline double sensThreshold(int s) { return s == kSensLow ? -12.0 : s == kSensMed ? -24.0 : -36.0; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::impactcrown
