// HEM LevelPilot - automatic vocal leveling: parameters (Plate Vault "HEM LevelPilot").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::levelpilot {

enum : int {
    kTarget = 0, kVoiceDetect, kMusicDetect, kSpeed, kMaxGain, kMinGain, kIdleGain, kOutTrim, kLowLatency, kBleedGuard, kAutomation, kRide,
    kBypass, kNumParams
};
enum Speed { kFast = 0, kSlow };
enum Automation { kAutoOff = 0, kAutoWrite, kAutoRead };
inline constexpr double kLookaheadMs = 20.0;

// telemetry
enum : int { kTRide = 0, kTLevel, kTTargetEff, kTMusic, kTSide, kTMusicInf, kTRiding, kTResting, kTClip, kTOutPk };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::levelpilot
