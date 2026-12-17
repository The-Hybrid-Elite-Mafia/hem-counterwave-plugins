// HEM MotionField - parameters (Plate Vault "HEM MOTIONFIELD": reactive spatial effects, chorus > delay > reverb with a
// morph slider that can drive any one parameter by hand or from the input's level).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::motionfield {

enum : int {
    kChOn = 0, kChIn, kChType, kChIntensity, kChWidth, kChToDelay,
    kDlOn, kDlIn, kDlPing, kDlSync, kDlNote, kDlMs, kDlFeedback, kDlHp, kDlLp, kDlModDepth, kDlModRate, kDlLrOffset, kDlModOffset, kDlToReverb,
    kRvOn, kRvIn, kRvType, kRvDecay, kRvHp, kRvLp, kRvPredelay, kRvDamp, kRvWidth,
    kMorphAuto, kAssign, kRangeMin, kRangeMax, kDirection, kMorph, kSens, kMAttack, kMRelease,
    kWetDry, kOutput, kBypass,
    kNumParams
};
enum ChType { kType1 = 0, kType2 };
enum RvType { kHuge = 0, kPlate };

// the delay's note values (SYNC ON), in quarter-note beats
inline constexpr std::array<double, 9> kNoteBeats{0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0};
// MORPH ASSIGN targets (index 0 = NONE)
inline constexpr std::array<int, 18> kMorphTargets{-1,        kChIn,       kChIntensity, kChWidth,   kChToDelay, kDlIn,
                                                   kDlFeedback, kDlHp,     kDlLp,        kDlModDepth, kDlModRate, kDlToReverb,
                                                   kRvIn,     kRvDecay,    kRvLp,        kRvPredelay, kRvDamp,    kWetDry};

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::motionfield
