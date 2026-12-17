// HEM SilkContour - parameters (Plate Vault "HEM SILKCONTOUR": broadband + midrange passive-style tone, two sections).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>

namespace hem::silkcontour {

enum : int {
    // BROADBAND
    kLowFreq = 0, kLowBoost, kLowAtten, kHighBoost, kHighFreq, kBandwidth, kHighAtten, kAttenFreq,
    kBbIn, kBbNoise, kBbTrim, kBbBypass,
    // MIDRANGE
    kLmBoost, kLmFreq, kMidDip, kMidFreq, kHmBoost, kHmFreq,
    kMrIn, kMrNoise, kMrTrim, kMrBypass,
    kNumParams
};
enum Noise { kNoiseOff = 0, kHum50, kHum60 };
enum Bandwidth { kSharp = 0, kMedium, kWide };

inline constexpr std::array<double, 4> kLowFreqs{20, 30, 60, 100};
inline constexpr std::array<double, 7> kHighFreqs{3000, 4000, 5000, 8000, 10000, 12000, 16000};
inline constexpr std::array<double, 3> kAttenFreqs{5000, 10000, 20000};
inline constexpr std::array<double, 5> kLmFreqs{200, 300, 500, 700, 1000};
inline constexpr std::array<double, 11> kMidFreqs{200, 300, 500, 700, 1000, 1500, 2000, 3000, 4000, 5000, 7000};
inline constexpr std::array<double, 5> kHmFreqs{1500, 2000, 3000, 4000, 5000};

// knob 0..10 -> dB (the passive network's ranges)
inline double lowBoostDb(double k) { return 1.35 * k; }    // +13.5 dB
inline double lowAttenDb(double k) { return -1.75 * k; }   // -17.5 dB
inline double highBoostDb(double k) { return 1.8 * k; }    // +18 dB
inline double highAttenDb(double k) { return -1.6 * k; }   // -16 dB
inline double lmBoostDb(double k) { return 1.0 * k; }      // +10 dB
inline double midDipDb(double k) { return -1.0 * k; }      // -10 dB
inline double hmBoostDb(double k) { return 1.0 * k; }      // +10 dB
inline double bandwidthQ(int b) { return b == kSharp ? 2.0 : b == kMedium ? 1.0 : 0.5; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::silkcontour
