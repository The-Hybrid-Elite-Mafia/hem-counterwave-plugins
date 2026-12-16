// HEM DrumKey - parameters (Plate Vault "HEM DRUMKEY", percussion retuning).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::drumkey {

enum : int { kFocusLo = 0, kFocusHi, kMonitor, kThreshold, kShift, kSpeed, kTrim, kOutput, kMode, kBypass, kNumParams };
enum Mode { kQuality = 0, kLowLatency };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::drumkey
