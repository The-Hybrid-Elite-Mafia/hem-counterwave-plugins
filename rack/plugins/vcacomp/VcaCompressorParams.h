// HEM VCA Compressor - parameters (Plate Vault "HEM VCA COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::vcacomp {

enum : int { kThreshold = 0, kRatio, kAttack, kRelease, kKnee, kMakeup, kMix, kMode, kSidechain, kNumParams };
inline constexpr double kRatios[7] = {1.0, 1.5, 2.0, 4.0, 6.0, 10.0, 20.0};
enum Mode { kClean = 0, kPunch, kVintage };
enum Sc { kScInt = 0, kScHpf, kScExt };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::vcacomp
