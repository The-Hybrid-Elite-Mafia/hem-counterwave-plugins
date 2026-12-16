// HEM Tube Compressor - parameters (Plate Vault "HEM TUBE COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::tubecomp {

enum : int {
    kThreshold = 0, kRatio, kAttack, kRelease, kKnee, kDrive, kMix,
    kPower, kBypass, kCharacter, kOversample, kAutoGain, kNumParams
};
enum Character { kTube = 0, kOpto, kFet };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::tubecomp
