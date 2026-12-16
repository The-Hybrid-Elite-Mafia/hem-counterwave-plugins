// HEM Dynamic EQ 8 - parameters (Plate Vault "HEM DYNAMIC EQ 8 - 8-BAND DYNAMIC EQUALIZER").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::dyneq8 {

enum : int {
    kInput = 0, kOutput, kActive, kBypass, kMode, kDetect, kAttack, kRelease, kKnee,
    kBand0 = 9, // band b: kBand0 + 6b = ON, +1 FREQ, +2 GAIN, +3 Q, +4 THRESH, +5 RATIO
    kNumParams = kBand0 + 6 * 8
};
inline constexpr int bandOn(int b) { return kBand0 + 6 * b; }
inline constexpr int bandFreq(int b) { return kBand0 + 6 * b + 1; }
inline constexpr int bandGain(int b) { return kBand0 + 6 * b + 2; }
inline constexpr int bandQ(int b) { return kBand0 + 6 * b + 3; }
inline constexpr int bandThr(int b) { return kBand0 + 6 * b + 4; }
inline constexpr int bandRatio(int b) { return kBand0 + 6 * b + 5; }

enum Mode { kDownward = 0, kUpward };
inline constexpr std::array<double, 8> kFreqDef{40.0, 100.0, 250.0, 600.0, 1500.0, 3500.0, 7000.0, 14000.0};

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::dyneq8
