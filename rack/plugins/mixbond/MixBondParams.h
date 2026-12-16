// HEM MixBond - stereo bus compressor: parameters (Plate Vault "HEM MixBond").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::mixbond {

enum : int {
    kThreshold = 0, kMakeup, kAttack, kRelease, kRatio, kScHpf, kScHpfFreq, kExtSc, kFadeTime, kFade, kMix, kTrim, kAnalog, kCompIn,
    kMasterBypass, kNumParams
};
enum Release { kRel01 = 0, kRel03, kRel06, kRel12, kRelAuto };
inline constexpr double kAttackMs[6] = {0.1, 0.3, 1.0, 3.0, 10.0, 30.0};
inline constexpr double kReleaseS[4] = {0.1, 0.3, 0.6, 1.2};
inline constexpr double kRatios[3] = {2.0, 4.0, 10.0};
// the THRESHOLD scale reads like the classic console bus compressor: 0 on the knob = -15 dBFS on the detector
inline constexpr double kThresholdOffset = -15.0;

// telemetry
enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTGr, kTGrMax, kTFade, kTKeyExt, kTFading };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::mixbond
