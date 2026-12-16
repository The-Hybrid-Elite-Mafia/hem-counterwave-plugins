// HEM V.P.R.A - Vocal Presence & Resonance Architect - parameters (Plate Vault "V.P.R.A").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::vpra {

enum : int {
    kResMode = 0, kResFreq, kResQ, kResAmount,
    kLowCut, kBody, kMud, kPresence, kBrightness, kAir,
    kDeresMode, kDeresFreq, kDeresQ, kDeresAmount,
    kSatMode, kSatDrive, kSatMix,
    kFocus,
    kImageMode, kWidth, kCenter,
    kProcMode, kOutput, kBypass,
    kAnalyzerView, kMapView,                       // display only
    kBodyF, kMudF, kPresF, kBrightF, kAirF,        // hidden: EQ FOCUS = CUSTOM frequencies (drag on the screen)
    kNumParams
};
enum ResMode { kNarrow = 0, kDynamicRes, kBroad };
enum DeresMode { kDeresOff = 0, kIntelligent, kAggressive };
enum SatMode { kClean = 0, kWarm, kRich };
enum Focus { kVocal = 0, kMusic, kCustom };
enum ImageMode { kMonoImg = 0, kNaturalImg, kWideImg };
enum ProcMode { kNaturalProc = 0, kModern, kAggressiveProc };
enum AnalyzerView { kLive = 0, kAvg, kPeak };
enum MapView { kMapBody = 0, kMapPresence, kMapAir };
inline constexpr double kLowCutOff = 20.0;

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// the five tone frequencies (body, mud, presence, brightness, air) for an EQ FOCUS (CUSTOM: the given ones)
void focusFreqs(int focus, const double custom[5], double out[5]);

} // namespace hem::vpra
