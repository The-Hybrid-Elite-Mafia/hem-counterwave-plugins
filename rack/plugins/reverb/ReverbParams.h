// HEM Reverb - parameters (Plate Vault "HEM REVERB").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::reverb {

enum : int {
    kPreDelay = 0, kSize, kDecay, kDamping, kDiffusion, kEarly, kModulation, kMix, kOutput,
    kAlgorithm, kLowCut, kHighCut, kWidth, kFreeze, kBypass, kNumParams
};
enum Algorithm { kHall = 0, kPlate, kRoom, kChamber, kSpring };
inline constexpr double kLowCutOff = 20.0, kHighCutOff = 20000.0;

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::reverb
