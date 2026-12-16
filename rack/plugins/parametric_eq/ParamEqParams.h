// HEM Parametric EQ - parameter table and presets (shared by engine, plugin, faceplate and tests).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::peq {

using hem::rack::Param;

enum : int {
    kMode = 0, kAnalyzer, kView, kScale,
    kBand0 = 4,               // band b: kBand0 + 3b = FREQ, +1 = GAIN, +2 = Q
    kHpFreq = 22, kHpSlope, kLpFreq, kLpSlope,
    kInGain, kOutGain, kMix,
    kNumParams
};
inline constexpr int bandFreq(int b) { return kBand0 + 3 * b; }
inline constexpr int bandGain(int b) { return kBand0 + 3 * b + 1; }
inline constexpr int bandQ(int b) { return kBand0 + 3 * b + 2; }

enum Mode { kDigital = 0, kAnalog, kLinearPhase, kMinimumPhase };
enum BandType { kLowShelf, kBell, kHighShelf };

struct BandDef {
    const char* name;
    BandType type;
    double fMin, fMax, fDef, qDef;
};
inline constexpr std::array<BandDef, 6> kBands{{
    {"LOW SHELF", kLowShelf, 20.0, 500.0, 60.0, 0.71},
    {"LOW MID", kBell, 20.0, 1000.0, 150.0, 1.0},
    {"MID", kBell, 20.0, 5000.0, 600.0, 1.0},
    {"HIGH MID", kBell, 20.0, 10000.0, 2500.0, 1.0},
    {"HIGH SHELF", kHighShelf, 20.0, 20000.0, 6000.0, 0.71},
    {"AIR", kHighShelf, 5000.0, 20000.0, 12000.0, 0.71},
}};

// telemetry slots
enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTGrid = 8, kTRate = 9, kTPre = 10, kTPost = 200 };

std::vector<Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::peq
