// HEM BandMotion - parameters (Plate Vault "HEM BANDMOTION", six-band dynamic EQ).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <utility>
#include <vector>

namespace hem::bandmotion {

inline constexpr int kBands = 6;
// per band: kPerBand parameters starting at band * kPerBand
enum BandParam : int { kEnable = 0, kChan, kType, kFreq, kQ, kGain, kRange, kThr, kAttack, kRelease, kPerBand };
enum : int {
    kHpOn = kBands * kPerBand, kHpFreq, kHpSlope, kHpChan, kHpSolo,
    kLpOn, kLpFreq, kLpSlope, kLpChan, kLpSolo,
    kScSource, kDetector, kScSolo, kRelMode, kLinkAll, kMix, kOutput, kBypass,
    kSelBand, kAnFill, kAnDet, kAnTilt, kAnAvg, kAnChan, kAnSrc, // display only
    kNumParams
};
enum Chan { kStereo = 0, kMid, kSide };
enum Type { kBell = 0, kLowShelf, kHighShelf };
enum ScSource { kInternal = 0, kExternal };
enum Detector { kBandOnly = 0, kFullRange };
enum RelMode { kRelAuto = 0, kRelManual };
enum AnFill { kFilled = 0, kBar };
enum AnDet { kAnPeak = 0, kAnRms };
enum AnTilt { kPink = 0, kWhite, kAnBands };
enum AnAvg { kAverage = 0, kMovingAvg, kMaxHold };
enum AnChan { kAnL = 0, kAnR, kAnMid, kAnSides };
enum AnSrc { kPre = 0, kPost, kSc, kAnOff };
inline int bp(int band, int p) { return band * kPerBand + p; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// LINK ALL BANDS (faceplate edit hook): when parameter p of band b moved from `old` to v[p] and LINK is on, every
// other band's same control moves by the same amount (dB controls by the same dB, ATTACK / RELEASE by the same ratio),
// clamped to its range. Returns the (index, new plain value) moves.
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old);

} // namespace hem::bandmotion
