// HEM Optical Compressor - parameters (Plate Vault "HEM OPTICAL COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::opticalcomp {

enum : int { kThreshold = 0, kRatio, kAttack, kRelease, kKnee, kMakeup, kMix, kMode, kSidechain, kNumParams };
inline constexpr double kRatios[5] = {1.5, 2.0, 4.0, 8.0, 12.0};
inline constexpr double kKneeDb[3] = {12.0, 6.0, 0.0}; // SOFT, MED, HARD
enum Knee { kSoft = 0, kMed, kHard };
enum Mode { kClean = 0, kSmooth, kVintage };
enum Sc { kScInt = 0, kScHpf, kScExt };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::opticalcomp
