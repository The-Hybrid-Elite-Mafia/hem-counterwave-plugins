// HEM BusFoundry - parameters (Plate Vault "HEM BUSFOUNDRY", flexible bus dynamics).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::busfoundry {

enum : int {
    kThreshold = 0, kMakeup, kAutoMakeup, kVuMode, kAttack, kRatio, kRelease, kVarRelease, kKnee, kWeight, kTopology,
    kLink, kLinkFilter, kAnalog, kCompIn, kExtSc, kBypass, kNumParams
};
enum AutoMakeup { kAuto = 0, kManual };
enum VuMode { kVuIn = 0, kVuGr, kVuOut };
enum Knee { kHard = 0, kMedium, kSoft };
enum Weight { kNormal = 0, kWeightMedium, kStrong };
enum Topology { kFeedback = 0, kFeedforward };
enum LinkFilter { kLfOff = 0, kLfHp, kLfLp, kLfBp };
enum CompIn { kCompOut = 0, kCompOn };
inline constexpr int kReleaseVar = 6;

double attackMs(int i);   // 0.03 .. 30 ms
double ratioOf(int i);    // 1.5 .. 1000 (INF)
double releaseMs(int i);  // 50 .. 2000 ms (index 6 = VAR)
double linkOf(int i);     // 0 (IND) .. 1
double kneeDb(int i);     // 0 / 6 / 12

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::busfoundry
