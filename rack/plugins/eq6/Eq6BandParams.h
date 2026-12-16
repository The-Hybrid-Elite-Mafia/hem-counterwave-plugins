// HEM EQ 6-Band - parameters (Plate Vault "EQ 6-BAND").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::eq6 {

enum : int {
    kPower = 0,
    kBand0 = 1, // band b: kBand0 + 4b = TYPE, +1 FREQ, +2 GAIN, +3 Q
    kHpOn = 25, kHpFreq, kHpSlope, kLpOn, kLpFreq, kLpSlope, kMode, kShelfSlope,
    kNumParams
};
inline constexpr int bandType(int b) { return kBand0 + 4 * b; }
inline constexpr int bandFreq(int b) { return kBand0 + 4 * b + 1; }
inline constexpr int bandGain(int b) { return kBand0 + 4 * b + 2; }
inline constexpr int bandQ(int b) { return kBand0 + 4 * b + 3; }

enum Mode { kParametric = 0, kGraphic, kDynamic, kLinear };
enum Type { kTBell = 0, kTLowShelf, kTHighShelf, kTNotch };

struct BandDef { double fMin, fMax, fDef; int type; };
inline constexpr std::array<BandDef, 6> kBands{{
    {20.0, 200.0, 80.0, kTLowShelf},
    {60.0, 500.0, 200.0, kTBell},
    {200.0, 2000.0, 630.0, kTBell},
    {500.0, 5000.0, 1600.0, kTBell},
    {2000.0, 10000.0, 5000.0, kTBell},
    {5000.0, 20000.0, 10000.0, kTHighShelf},
}};
inline constexpr double kGainRange = 18.0;

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::eq6
