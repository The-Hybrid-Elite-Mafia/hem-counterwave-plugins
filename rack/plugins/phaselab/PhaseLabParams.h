// HEM Stereo Phase Lab - parameters (Plate Vault "STEREO PHASE LAB").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::phaselab {

enum : int { kWidth = 0, kMonoBass, kBalance, kOutput, kMonoBassOn, kMono, kInvertL, kInvertR, kSwap, kNumParams };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::phaselab
