// HEM LeadSuite - parameters (Plate Vault "LEAD SUITE" vocal channel strip).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::lead {

inline constexpr int kBands = 5; // LF (low shelf), LMF, MF, HMF (bells), HF (high shelf)
enum : int {
    kInput = 0,
    kGateThr, kGateAttack, kGateHold, kGateRelease,
    kCompThr, kCompRatio, kCompAttack, kCompRelease, kCompKnee,
    kBand0, // per band: ON, FREQ, GAIN, Q
    kDsFreq = kBand0 + 4 * kBands, kDsAmount,
    kSatDrive, kSatMode,
    kOutput, kBypass,
    kNumParams
};
inline constexpr int bandOn(int b) { return kBand0 + 4 * b; }
inline constexpr int bandFreq(int b) { return kBand0 + 4 * b + 1; }
inline constexpr int bandGain(int b) { return kBand0 + 4 * b + 2; }
inline constexpr int bandQ(int b) { return kBand0 + 4 * b + 3; }
enum Knee { kSoft = 0, kHard };
enum SatMode { kTape = 0, kTube, kAnalog, kSolid };
inline constexpr double kGateOff = -80.0; // GATE THRESHOLD at its bottom = gate off

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::lead
