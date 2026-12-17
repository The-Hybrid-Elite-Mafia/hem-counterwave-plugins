// HEM EmberStrip - parameters (Plate Vault "HEM EMBERSTRIP": saturating channel processor).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::emberstrip {

enum : int {
    kPolarity = 0, kHp, kSensitivity, kDrive,
    kBass, kBassShape, kMidFreq, kMidGain, kHigh, kHighShape,
    kExpand, kExpMode, kCompress, kAggressive,
    kOrder, kCalibration, kOutput, kBypass,
    kNumParams
};
enum Hp { kHpOff = 0, kHp60, kHp110 };
enum Shape { kShelf = 0, kBell };
enum ExpMode { kGate = 0, kExpandMode };
enum Order { kEqFirst = 0, kDynFirst };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::emberstrip
