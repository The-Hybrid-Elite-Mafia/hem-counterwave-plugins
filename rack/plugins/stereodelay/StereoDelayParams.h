// HEM Stereo Delay - parameters (Plate Vault "HEM STEREO DELAY").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::stereodelay {

enum : int {
    kTimeL = 0, kTimeR, kFeedbackL, kFeedbackR, kRouting, kMode, kSync, kBpm,
    kHpf, kLpf, kMix, kWidth, kModDepth, kModRate, kDiffusion, kDamping, kNumParams
};
enum Routing { kStereo = 0, kPingPong };
enum Mode { kNormal = 0, kModePingPong, kDual, kWide };

// note values: 1/64 .. 4 bars, straight / triplet (T) / dotted (D); length in whole notes (4 beats)
inline constexpr int kNumDivs = 18;
inline constexpr double kDivWhole[kNumDivs] = {
    1.0 / 64, 1.0 / 48, 1.0 / 32, 1.0 / 24, 1.0 / 16, 3.0 / 32, 1.0 / 12, 1.0 / 8, 3.0 / 16,
    1.0 / 6, 1.0 / 4, 3.0 / 8, 1.0 / 3, 1.0 / 2, 3.0 / 4, 1.0, 2.0, 4.0};
inline constexpr double kHpfOff = 20.0, kLpfOff = 20000.0;
inline constexpr double kMaxSeconds = 8.0; // longest echo (4 bars at 120 BPM)

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::stereodelay
