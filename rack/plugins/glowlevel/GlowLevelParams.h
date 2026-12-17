// HEM GlowLevel - parameters (Plate Vault "HEM GLOWLEVEL": optical-style leveling).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::glowlevel {

enum : int { kGain = 0, kCompression, kMeter, kMode, kAutoMakeup, kHiFreq, kMix, kTrim, kNoise, kBypass, kNumParams };
enum Meter { kMeterIn = 0, kMeterGr, kMeterOut };
enum Mode { kCompress = 0, kLimiter };
enum Noise { kNoiseOff = 0, kHum50, kHum60 };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
inline double gainDb(double knob) { return 0.3 * knob; }           // GAIN 0..100 = 0..+30 dB makeup
inline double thresholdDb(double knob) { return -0.4 * knob; }     // COMPRESSION 0..100 = threshold 0..-40 dBFS

} // namespace hem::glowlevel
