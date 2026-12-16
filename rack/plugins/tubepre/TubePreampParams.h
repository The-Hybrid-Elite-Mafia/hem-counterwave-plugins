// HEM Tube Preamp - parameters (Plate Vault "TUBE PREAMP").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::tubepre {

enum : int {
    kGain = 0, kBass, kBassFreq, kMid, kMidFreq, kTreble, kTrebleFreq, kOutput,
    kTube, kDrive, kCharacter, kPresence, kHpf, kLpf,
    kNumParams
};
enum Tube { k12AX7 = 0, k12AU7, k6L6 };
enum Character { kClean = 0, kWarm, kVintage };
inline constexpr double kHpfOff = 20.0, kLpfOff = 20000.0;

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::tubepre
