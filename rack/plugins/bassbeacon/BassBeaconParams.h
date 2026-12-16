// HEM BassBeacon - parameters (Plate Vault "HEM BASSBEACON", harmonic bass reinforcement).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::bassbeacon {

enum : int { kFrequency = 0, kIntensity, kOutput, kDryBass, kBypass, kNumParams };
enum DryBass { kDryIn = 0, kDryOut };
inline constexpr double kIntensityOff = -24.0; // the bottom of the INTENSITY fader = no harmonics
inline constexpr double kOutputOff = -30.0;    // the bottom of the OUTPUT GAIN fader = silence

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::bassbeacon
