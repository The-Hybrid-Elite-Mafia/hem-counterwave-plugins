// HEM PeakCitadel - parameters (Plate Vault "HEM PEAKCITADEL": broadband & multiband limiting).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <utility>
#include <vector>

namespace hem::peakcitadel {

constexpr int kBands = 5;
enum : int {
    kMode = 0, kThreshold, kCeiling, kLink,
    kBandBase,                                   // per band: GAIN, SHARE, LINK, RELEASE
    kXover1 = kBandBase + 4 * kBands, kXover2, kXover3, kXover4,
    kIsolation, kMasterRelease, kRelBehavior, kProfile, kDomain, kDither, kQuantize, kShaping, kBypass,
    kNumParams
};
constexpr int kBGain = 0, kBShare = 1, kBLink = 2, kBRelease = 3;
constexpr int bp(int band, int field) { return kBandBase + 4 * band + field; }
enum Mode { kBasic = 0, kAdvanced, kMultiband };
enum RelBehavior { kManual = 0, kAuto, kAuto2 };
enum Profile { kTransparent = 0, kPunch, kAggressive };
enum Domain { kDigital = 0, kAnalog, kTruePeak };
enum Dither { kDitherNone = 0, kTypeA, kTypeB };
enum Quantize { kQ16 = 0, kQ20, kQ24 };
enum Shaping { kShapeNone = 0, kLight, kMedium, kStrong };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// THRESHOLD / CEILING LINK: moving one moves the other by the same amount
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old);

} // namespace hem::peakcitadel
