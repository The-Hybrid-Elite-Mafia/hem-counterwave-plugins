// HEM Sub-Bass & 808 Architect - parameters (Plate Vault "HEM Elite Rack - Sub-Bass & 808 Architect").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::sub808 {

enum : int {
    kView = 0,
    kDrive, kPunch, kTight, kTrim, kClip, kCharacter, kMonoLock,
    kDuckOn, kDuckAmount, kDuckAttack, kDuckRelease, kDuckFreq,
    kPhaseOn, kInvert, kLinkLR, kPhaseAngle,
    kTrackOn, kTrackMode, kSensitivity, kManualNote,
    kLowCutOn, kLowCut, kHarm2, kHarmWeight,
    kMixOn, kMix, kMonoMaker, kMonoCutoff,
    kOversampling, kQuality,
    kNumParams
};
enum View { kViewAnalyzer = 0, kViewWaveform, kViewHarmonics, kViewFundamental, kViewLevels };
enum Clip { kClipOff = 0, kClipSoft, kClipHard };
enum Character { kClean808 = 0, kSubBoom, kAnalogWeight, kChestPunch, kCustom };
enum TrackMode { kAuto = 0, kManual };
enum Quality { kEco = 0, kNormal, kHigh, kUltra };

// telemetry slots
enum : int {
    kTInL = 0, kTInR, kTOutL, kTOutR, kTInHoldL, kTInHoldR, kTOutHoldL, kTOutHoldR,
    kTF0, kTFUse, kTConf, kTSubPeak, kTHeadroom, kTCorr, kTDuck, kTPunch, kTTight, kTHarm, kTSubLevel,
    kTInRms, kTOutRms, kTLampHarm, kTLampPhase, kTLampMono, kTLampClean, kTSplit, kTSideActive,
    kTSpecOut = 100, kTSpecIn = 200, kTWave = 300, kTHarmBars = 600, kTPitch = 700
};
inline constexpr int kSpecPoints = 96, kWavePoints = 256, kHarmBars = 8, kPitchPoints = 128;
inline constexpr double kSpecLo = 20.0, kSpecHi = 250.0;

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::sub808
