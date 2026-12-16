// HEM ThroatShift - parameters (Plate Vault "HEM THROATSHIFT - PITCH & FORMANT EFFECTS").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::throat {

inline constexpr int kPoints = 32; // drawable points per modulator shape
enum : int {
    kFlatten = 0, kNote, kRange,
    kPitch, kPitchM1, kPitchM2, kPitchAM, kPitchPT,
    kLink, kFine,
    kFormant, kFormM1, kFormM2, kFormAM, kFormPT,
    kMix,
    kM1Mode, kM1Rate, kM1Sync, kM1Phase, kM1Warp, kM1Smooth, kM1Level, kM1Shape,
    kM2Mode, kM2Steps, kM2Rate, kM2Sync, kM2Phase, kM2Warp, kM2Smooth, kM2Level, kM2Shape,
    kAmLive, kAmAttack, kAmRelease, kAmLevel,
    kPtLive, kPtSmooth, kPtOffset, kPtLevel,
    kRouteSource, kRouteTarget, kRouteDepth,
    kBypass,
    kM1Pts, // kPoints hidden values (-1..1): M1's drawn shape
    kM2Pts = kM1Pts + kPoints,
    kNumParams = kM2Pts + kPoints
};
enum ModMode { kLfo = 0, kSeq };
enum Shape { kSine = 0, kTriangle, kSawUp, kSawDown, kSquare, kRandom, kDrawn, kNumShapes };
enum Source { kSrcM1 = 0, kSrcM2, kSrcAM, kSrcPT };
enum Target { kTgtPitch = 0, kTgtFormant };

// the depth knob for a source -> target pair
inline constexpr int depthParam(int source, int target) { return (target == kTgtPitch ? kPitchM1 : kFormM1) + source; }
// value of a stock shape at phase p (0..1), -1..1
double stockShape(int shape, double p);
// a modulator's value (-1..1) at cycle position p (0..1) after PHASE (degrees) and WARP (%); SEQ holds each of
// `steps` steps; DRAWN reads the 32 points (linear between them, or held in SEQ). Shared by the engine and the screens.
double shapeAt(int shape, bool seq, int steps, double phaseDeg, double warpPct, const double* points, double p);

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::throat
