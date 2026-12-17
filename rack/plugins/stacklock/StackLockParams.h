// HEM StackLock - parameters (Plate Vault "HEM STACKLOCK": vocal stack time + pitch alignment).
// One instance = one vocal track (put one on the lead, every double, harmony and ad-lib). The instances of a session
// find each other: the track list shows them all, one track per REF GROUP is the reference, and every other track of
// that group is locked to it in time and pitch once it has been captured.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <string>
#include <vector>

namespace hem::stacklock {

constexpr int kRefGroups = 4, kMaxTracks = 16, kNumNames = 14;

enum : int {
    // this track
    kName = 0, kRef, kRefGroup, kCap, kSolo, kMute, kLvl,
    // GLOBAL ALIGN (shared by every linked track when LINK is on)
    kTimeOn, kTimeLock, kPitchOn, kPitchLock, kLink, kResolution, kStereo, kSoloMode,
    // TRACK
    kTimeMode, kPitchMode, kTranspose, kFormant, kFine, kNoise,
    // SELECTED REGION
    kRegA, kRegB, kRegTime, kRegPitch, kRegTimeMode, kRegTranspose, kRegFormant, kRegFine, kRegLinkPlay, kRegBypass, kSkipRef,
    // view (display only)
    kMarkers, kOverlay, kZoom, kScroll, kAutoScroll, kTooltips, kWarnings, kBank,
    kBypass,
    kNumParams
};
enum Res { kResLow = 0, kResMed, kResHigh };
enum Stereo { kSum = 0, kDual, kMidSide };
enum SoloMode { kSoloNormal = 0, kSoloExclusive };
enum TimeMode { kTimeA = 0, kTimeB };
enum PitchMode { kNatural = 0, kVibrato };
enum Noise { kNoiseAuto = 0, kNoiseOn, kNoiseOff };

// the GLOBAL ALIGN controls LINK shares between tracks
constexpr int kGlobalParams[8] = {kTimeOn, kTimeLock, kPitchOn, kPitchLock, kResolution, kStereo, kSoloMode, kSkipRef};
constexpr int kNumGlobal = 8;

// engine actions
enum : int { kActCaptureAll = 1, kActSplit = 2, kActExport = 4, kActClearCapture = 5, kActClearCache = 6, kActUiOnly = 99 };

const std::vector<std::string>& trackNames();
std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::stacklock
