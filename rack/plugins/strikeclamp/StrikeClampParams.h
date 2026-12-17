// HEM StrikeClamp - parameters (Plate Vault "HEM STRIKECLAMP": fast character compression, FET style).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <cmath>

namespace hem::strikeclamp {

enum : int { kInput = 0, kOutput, kMeter, kAttack, kRatio, kRelease, kModel, kCompression, kAutoMakeup, kMix, kTrim, kNoise, kBypass, kNumParams };
enum Meter { kMeterIn = 0, kMeterGr, kMeterOut };
enum Ratio { kR4 = 0, kR8, kR12, kR20, kRMax };
enum Model { kModeA = 0, kModeB };
enum Noise { kNoiseOff = 0, kHum50, kHum60 };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// the classic FET dials: 1 = slowest, 7 = fastest. ATTACK 800 us .. 20 us, RELEASE 1100 ms .. 50 ms (log steps)
inline double attackMs(double k) { return 0.8 * std::pow(0.02 / 0.8, (k - 1.0) / 6.0); }
inline double releaseMs(double k) { return 1100.0 * std::pow(50.0 / 1100.0, (k - 1.0) / 6.0); }
inline double ratioOf(int r) { return r == kR4 ? 4.0 : r == kR8 ? 8.0 : r == kR12 ? 12.0 : r == kR20 ? 20.0 : 1000.0; }
// fixed threshold: INPUT drives the signal into it, OUTPUT sets the level. The soft knee STARTS at 0 dBFS, so with
// INPUT 0 nothing a normal track holds (under 0 dBFS) is touched: the zero rule.
constexpr double kThresholdDb = 0.0;
inline double kneeOf(int r, int model) {
    const double k = r == kR4 ? 6.0 : r == kR8 ? 4.0 : r == kR12 ? 3.0 : r == kR20 ? 2.0 : 3.0;
    return k + (model == kModeB ? 4.0 : 0.0);
}

} // namespace hem::strikeclamp
