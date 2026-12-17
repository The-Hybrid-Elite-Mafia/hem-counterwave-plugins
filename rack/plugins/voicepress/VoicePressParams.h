// HEM VoicePress - parameters (Plate Vault "HEM VOICEPRESS": vocal dynamics, gate > compress > limit).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::voicepress {

enum : int { kGate = 0, kComp, kCeiling, kLink, kGateOn, kCompOn, kLimitOn, kBypass, kNumParams };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

constexpr double kGateOff = -80.0;   // GATE fader at the bottom = OFF
constexpr double kRatio = 3.0, kKnee = 6.0;
// COMP + CEILING LINK: makeup that brings a full-scale (0 dBFS) peak, after the compressor, back up to the ceiling
inline double linkMakeupDb(double thr, double ceiling) { return -thr * (1.0 - 1.0 / kRatio) + ceiling; }

} // namespace hem::voicepress
