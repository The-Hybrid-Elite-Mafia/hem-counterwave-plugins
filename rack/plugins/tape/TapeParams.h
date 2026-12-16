// HEM Tape Saturator - parameters (Plate Vault "HEM Elite Rack - Tape Saturator").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::tape {

enum : int { kDrive = 0, kBias, kOutput, kMix, kTapeType, kSpeed, kFormula, kHfRolloff, kWow, kTapeIn, kNumParams };
enum TapeType { kA456 = 0, kGP9, kQTR };
enum Speed { kIps75 = 0, kIps15 };
enum Formula { kClean = 0, kWarm, kThick };

// telemetry
enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTInVu, kTOutVu, kTReel, kTSat, kTRunning };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::tape
