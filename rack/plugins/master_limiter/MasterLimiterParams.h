// HEM Master Limiter - parameters (Plate Vault "HEM Elite Rack - Master Limiter").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::mlim {

enum : int {
    kThreshold = 0, kCeiling, kRelease, kLookahead, kCharacter,
    kInGain, kOutGain, kTruePeak, kIsp, kDither, kBitDepth,
    kMode, kOversampling, kReleaseMode, kLink,
    kNumParams
};
enum Character { kClean = 0, kPunch, kModern, kAnalog, kAggressive };
enum Mode { kBrickwall = 0, kTransparent, kLoud };
enum ReleaseMode { kAuto = 0, kFast, kSlow };
enum Link { kLinked = 0, kMid, kSide };

// telemetry
enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInVu, kTOutVu, kTGr, kTInHold, kTOutHold, kTGrMax };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::mlim
