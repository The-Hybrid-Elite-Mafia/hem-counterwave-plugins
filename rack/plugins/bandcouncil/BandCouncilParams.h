// HEM BandCouncil - parameters (Plate Vault "HEM BANDCOUNCIL", six-band dynamics).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::bandc {

inline constexpr int kBandsN = 6; // 0 = FREE 1 (floating bell), 1..4 = BAND 2..5 (crossover bands), 5 = FREE 6
// per band, in this order from bandParam(b, x); FREQ and Q are used by the two FREE bands only
enum BandParam : int { kFreq = 0, kQ, kThr, kGain, kRange, kAttack, kRelease, kBandBypass, kSolo, kSc, kListen, kDetector, kBandParams };
enum : int {
    kBand0 = 0,
    kLowX = kBand0 + kBandsN * kBandParams, kMidX, kHighX, kXQ,
    kMThr, kMGain, kMRange, kMAttack, kMRelease, kMRelMode, kMBehavior, kMKnee,
    kOutput, kBypass,
    kNumParams
};
inline constexpr int bandParam(int b, int x) { return kBand0 + b * kBandParams + x; }
enum ScSource { kScInt = 0, kScExt };
enum Detector { kFullRange = 0, kBandOnly };
enum RelMode { kAutoRel = 0, kManualRel };
enum Behavior { kSmooth = 0, kFast };
enum Knee { kSoftKnee = 0, kHardKnee };
inline constexpr double kRatio = 4.0; // every band and the master: 4:1 above THRESHOLD, never more than RANGE

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::bandc
