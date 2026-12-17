// HEM ImpactGuide - parameters (Plate Vault "HEM IMPACTGUIDE": adaptive spectral dynamics / resonance tamer).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <cmath>

namespace hem::impactguide {

enum : int {
    kThreshold = 0, kFocusFreq, kFocusGain, kFocusShape, kTilt, kSpeed, kKnee, kMix, kOutput, kAutoGain, kMode, kBypass, kNumParams
};
enum FocusShape { kBell = 0, kLowShelf, kHighShelf };
enum Knee { kHard = 0, kMed, kSoft };
enum Mode { kQuality = 0, kLowLatency };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// SPEED 0..100 = SLOW 500 ms .. FAST 5 ms (50 = 50 ms)
inline double speedMs(double s) { return 500.0 * std::pow(0.01, s / 100.0); }
inline double kneeDb(int k) { return k == kHard ? 0.0 : k == kMed ? 6.0 : 12.0; }
inline int fftSize(int mode) { return mode == kLowLatency ? 512 : 2048; }
// FOCUS weighting (dB) at f: positive = the region is watched harder (more reduction), negative = left alone more
double focusDb(double f, double fc, double gainDb, int shape);

} // namespace hem::impactguide
