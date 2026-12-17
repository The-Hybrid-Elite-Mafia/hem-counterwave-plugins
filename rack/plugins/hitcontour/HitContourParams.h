// HEM HitContour - parameters (Plate Vault "HEM HITCONTOUR": transient shaping).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <cmath>

namespace hem::hitcontour {

enum : int {
    kAtkAmount = 0, kAtkSens, kAtkShape, kAtkDuration,
    kSusAmount, kSusSens, kSusShape, kSusDuration,
    kMix, kOutput, kGuard, kBypass, kNumParams
};
enum AtkShape { kNeedle = 0, kNail, kBlunt };
enum SusShape { kLinear = 0, kNonLinear, kSoftLinear };
enum Guard { kGuardOff = 0, kGuardClip, kGuardLimit };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// SENSITIVITY 0..100: the level a hit must reach to be shaped (-30 .. -80 dBFS) and how strongly a small level jump
// counts (x0.25 .. x4)
inline double gateDb(double sens) { return -30.0 - 0.5 * sens; }
inline double sensGain(double sens) { return std::pow(2.0, (sens - 50.0) / 25.0); }
constexpr double kMaxDb = 18.0; // AMOUNT +-100 = up to +-18 dB of gain change

} // namespace hem::hitcontour
