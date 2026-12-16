// HEM Vocal Doubler - parameters (Plate Vault "VOCAL DOUBLER").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::vdoubler {

enum : int {
    kVoice1 = 0, kVoice2, kSolo1, kMute1, kSolo2, kMute2, kPan1, kPan2, kOffset, kWidth, kMix, kSpread, kPhase,
    kMode, kRate, kDepth, kDetune, kFormant, kBlend,
    kNumParams
};
enum Mode { kNatural = 0, kWide, kOctave, kHarmony };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::vdoubler
