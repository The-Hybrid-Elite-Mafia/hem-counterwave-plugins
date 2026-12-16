// HEM AirEmber - parameters (Plate Vault "HEM AIREMBER", harmonic presence enhancement).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::airember {

enum : int { kInput = 0, kAmount, kOutput, kVuSource, kCalibration, kRouting, kNoiseLevel, kNoiseOn, kHum, kBypass, kNumParams };
enum VuSource { kVuInput = 0, kVuExcitation, kVuOutput };
enum Routing { kTonePass = 0, kBlendA, kBlendB, kEffectOnly };
enum Hum { kHumOff = 0, kHum50, kHum60 };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::airember
