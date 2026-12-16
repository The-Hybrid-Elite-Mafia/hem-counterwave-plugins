// HEM Dynamic EQ 6-Band - parameters (Plate Vault "DYNAMIC EQ" with six bands).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::dyneq6 {

enum : int {
    kInput = 0, kOutput, kDyn, kEq, kBypass, kMode,
    kBand0 = 6, // band b: kBand0 + 6b = ON, +1 SOLO, +2 UPWARD, +3 FREQ, +4 GAIN, +5 Q
    kThreshold = 42, kRatio, kAttack, kRelease,
    kNumParams
};
inline constexpr int bandOn(int b) { return kBand0 + 6 * b; }
inline constexpr int bandSolo(int b) { return kBand0 + 6 * b + 1; }
inline constexpr int bandUp(int b) { return kBand0 + 6 * b + 2; }
inline constexpr int bandFreq(int b) { return kBand0 + 6 * b + 3; }
inline constexpr int bandGain(int b) { return kBand0 + 6 * b + 4; }
inline constexpr int bandQ(int b) { return kBand0 + 6 * b + 5; }

enum Mode { kBell = 0, kShelf, kNotch };
inline constexpr std::array<double, 6> kFreqDef{80.0, 250.0, 1000.0, 2500.0, 5000.0, 10000.0};

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::dyneq6
