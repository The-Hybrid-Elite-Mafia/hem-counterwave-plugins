// HEM MasterCouncil - parameters (Plate Vault "HEM MASTERCOUNCIL": modular mastering chain).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>
#include <vector>

namespace hem::mastercouncil {

// the five modules, in signal order
constexpr int kModIn = 0, kModTone = 1, kModDyn = 2, kModFilter = 3, kModOut = 4, kNumMods = 5;
// per-module header controls (POWER, ENABLE, STEREO / DUAL / M/S, LINK): kHdr + 4 * module + field
constexpr int kPower = 0, kEnable = 1, kProcMode = 2, kLink = 3, kHdrFields = 4;
enum ProcMode { kStereo = 0, kDual, kMidSide };

enum : int {
    kHdr = 0,
    kTap = kHdr + kNumMods * kHdrFields, // which module's EXPAND is lit (meter bridge taps that module), 0 = none
    // INPUT
    kInGain, kTapeEq, kTapeSpeed, kPolarity, kSwap, kBalance, kPhase,
    // TONE: 4 bands x (FREQ, GAIN, SHAPE, ENABLE, SOLO)
    kBand0,
    kDynCharacter = kBand0 + 4 * 5, kDynRelease, kDynRatio, kDynAmount, kDynMakeup, kDynMix,
    kScType, kScListen, kScFreq, kScGain, kScQ,
    // FILTER
    kHighPass, kPresFreq, kPresGain, kLowPass,
    // OUTPUT
    kWidth, kMonitor, kOutL, kOutR,
    // METER BRIDGE + global
    kMeterType, kInstance, kBypass, kNumParams
};
enum BandField { kBFreq = 0, kBGain, kBShape, kBOn, kBSolo };
inline int bandParam(int band, int field) { return kBand0 + band * 5 + field; }
inline int hdr(int mod, int field) { return kHdr + mod * kHdrFields + field; }
enum Shape { kShLowShelf = 0, kShWide, kShMedium, kShNarrow, kShHighShelf };
enum TapeEq { kTapeFlat = 0, kNabToIec, kIecToNab };
enum Polarity { kPolNone = 0, kPolL, kPolR, kPolBoth };
enum Phase { kPhStereo = 0, kPhL90, kPhR90 };
enum Character { kCharA = 0, kCharB, kCharLimit };
enum ScType { kScHp = 0, kScBell, kScLp };
enum Monitor { kMonL = 0, kMonStereo, kMonR, kMonM, kMonMono, kMonS };
enum MeterType { kPpm = 0, kVu, kCorrelation };

constexpr std::array<double, 6> kReleaseMs{30.0, 60.0, 120.0, 250.0, 500.0, 1000.0};
constexpr double kLpOff = 22000.0; // LOW PASS at its top = open
inline double shapeQ(int s) { return s == kShWide ? 0.5 : s == kShMedium ? 1.0 : s == kShNarrow ? 2.5 : 0.7071; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// LINKed output faders: moving one moves the other by the same amount
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old);

} // namespace hem::mastercouncil
