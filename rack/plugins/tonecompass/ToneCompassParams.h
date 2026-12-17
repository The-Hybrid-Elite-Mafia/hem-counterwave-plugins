// HEM ToneCompass - parameters (Plate Vault "HEM TONECOMPASS": intelligent tonal shaping).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>
#include <cmath>
#include <vector>

namespace hem::tonecompass {

constexpr int kBands = 16;    // analysis / correction bands, 25 Hz .. 16 kHz, 0.62 octave apart
constexpr int kNodes = 8;     // hand-drawn EQ nodes
constexpr int kZones = 4;     // LOW / LOW-MID / HIGH-MID / HIGH limits
constexpr int kSlots = 5;     // learned TARGET 1-5

enum : int {
    kInstrument = 0, kCategory, kLearn, kShowTarget, kTarget, kAmount, kCut, kBoost, kHearCut, kHearBoost, kDynStatic, kLockTarget,
    kSel, kNodeBase,                                        // per node: FREQ, GAIN, Q, TYPE, ENABLE
    kSolo = kNodeBase + 5 * kNodes, kHpFreq, kHpSlope, kLpFreq, kLpSlope,
    kZoneBase,                                              // per zone: CUT LIMIT, BOOST LIMIT
    kTiltMode = kZoneBase + 2 * kZones, kPivot, kTilt, kOffset,
    kScOn, kScLevel, kScListen,
    kAttack, kRelease, kDetail, kAutoMakeup, kLimiter, kMix, kLock, kPolarity, kStereo, kBalance, kInGain, kOutGain,
    kShowInput, kShowProc, kBypass,
    kSlotBase,                                              // hidden: per slot LEARNED flag + kBands dB values
    kNumParams = kSlotBase + kSlots * (1 + kBands)
};
constexpr int kNFreq = 0, kNGain = 1, kNQ = 2, kNType = 3, kNOn = 4;
constexpr int np(int node, int field) { return kNodeBase + 5 * node + field; }
constexpr int zp(int zone, int cutOrBoost) { return kZoneBase + 2 * zone + cutOrBoost; }
constexpr int slotFlag(int s) { return kSlotBase + s * (1 + kBands); }
constexpr int slotBand(int s, int b) { return kSlotBase + s * (1 + kBands) + 1 + b; }
enum NodeType { kLowShelf = 0, kBell, kPeaking, kHighShelf };
enum Slope { k6 = 0, k12, k24, k48 };
enum TiltMode { kTiltFull = 0, kTiltTop, kTiltBottom, kTiltFlat };
enum Stereo { kLinked = 0, kSplit, kMidSide };
constexpr int kNumInstruments = 16, kNumCategories = 6;

constexpr double kBellQ = 1.6;     // correction bells
constexpr double kDetQ = 2.3;      // analysis band-passes
inline double bandFreq(int b) { return 25.0 * std::pow(640.0, b / 15.0); }
// zone of a band: LOW < 250 Hz, LOW-MID < 2 kHz, HIGH-MID < 6 kHz, HIGH above
inline int zoneOf(double f) { return f < 250.0 ? 0 : f < 2000.0 ? 1 : f < 6000.0 ? 2 : 3; }
// built-in target shape (dB per band, before normalising) for an INSTRUMENT + CATEGORY
std::array<double, kBands> builtInTarget(int instrument, int category);

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::tonecompass
