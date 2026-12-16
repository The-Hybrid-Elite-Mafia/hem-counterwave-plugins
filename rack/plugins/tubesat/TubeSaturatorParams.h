// HEM Analog Tube Saturator - parameters (Plate Vault "HEM ANALOG TUBE SATURATOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::tubesat {

enum : int {
    kInput = 0, kDrive, kSaturation, kTone, kMix, kOutput,
    kPower, kBypass, kTubeType, kMode, kHpf, kLpf, kNumParams
};
enum TubeType { k12AX7 = 0, k12AU7, kECC83 };
enum Mode { kOd = 0, kDist, kFuzz };
inline constexpr double kHpfOff = 20.0, kLpfOff = 20000.0; // filter ends = filter out of the path

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::tubesat
