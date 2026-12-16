// HEM Transient Shaper - parameters (Plate Vault "HEM Elite Rack - Transient Shaper").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::trans {

enum : int { kAttack = 0, kSustain, kSensitivity, kWidth, kMix, kMode, kDetection, kHpf, kHpfFreq, kNumParams };
enum Mode { kTransient = 0, kSustainOnly, kBoth };
enum Detection { kInt = 0, kExt };

// telemetry
enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTInVu, kTOutVu, kTGain, kTGainHold, kTAttackAmt, kTSustainAmt, kTExtActive };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::trans
