// HEM Compressor - parameters (Plate Vault "HEM COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::compressor {

enum : int { kThreshold = 0, kRatio, kAttack, kRelease, kKnee, kMakeup, kMix, kMode, kSidechain, kNumParams };
inline constexpr double kRatios[7] = {1.0, 2.0, 4.0, 8.0, 12.0, 20.0, 1000.0};
enum Mode { kClean = 0, kPunch, kVintage };
enum Sc { kScOff = 0, kScHpf, kScExt };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::compressor
