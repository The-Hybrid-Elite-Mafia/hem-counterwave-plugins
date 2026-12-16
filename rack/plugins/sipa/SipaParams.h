// HEM S.I.P.A - Stereo Image & Phase Architect - parameters (Plate Vault "S.I.P.A").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::sipa {

enum : int {
    kWidth = 0, kPanLaw, kCenterFocus, kDepth, kMonoBass, kOutput,
    kPhaseMode, kPhaseRotate,
    kStereoMode, kMsBalance,
    kHarmonicWidth, kAir, kHpfSide, kLpfSide, kDynWidth, kOutTrim,
    kMonoCheck, kBypass,
    kFieldView, kScopeView, // display only
    kNumParams
};
enum PhaseMode { kNormal = 0, kInvertL, kInvertR, kSwap };
enum StereoMode { kStereo = 0, kMidSide, kSideOnly, kMonoMode };
enum FieldView { kVector = 0, kPolar, kCorrView };
enum ScopeView { kLeft = 0, kBoth, kRight };
inline constexpr double kMonoBassOff = 20.0; // MONO BASS below this = off
inline constexpr double kHpfOff = 20.0, kLpfOff = 20000.0;

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::sipa
