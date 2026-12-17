// HEM MonitorSphere - parameters (Plate Vault "HEM MONITORSPHERE": binaural reference monitoring on headphones).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>
#include <vector>

namespace hem::monitorsphere {

constexpr int kSpk = 8; // L R C LFE Ls Rs Lr Rr
constexpr int kL = 0, kR = 1, kC = 2, kLfe = 3, kLs = 4, kRs = 5, kLr = 6, kRr = 7;
constexpr int kSceneVals = 16; // SYSTEM, FORMAT, ROTATION, AMBIENCE, CENTER TRIM, FRONT / SIDE / REAR SPREAD, 8 levels
constexpr int kSlots = 4;      // user head-model presets

enum : int {
    kScene = 0, kSystem, kRotation, kFormat,
    kLevel0, kSolo0 = kLevel0 + kSpk, kMute0 = kSolo0 + kSpk,
    kTracking = kMute0 + kSpk, kDevice, kTrackYaw, kTrackPitch, kTrackRoll, kRate, kLockX, kLockY, kLockZ,
    kCenterYaw, kCenterPitch, kCenterRoll,
    kHeadSize, kUnits, kEarToEar, kUserSlot,
    kAmbience, kCenterTrim, kFrontSpread, kSideSpread, kRearSpread,
    kHpProfile, kCorrection, kEqOnly, kCorrSolo, kOutL, kOutR, kBypass,
    // hidden storage: the three scenes, the user head presets
    kSceneData, kSceneUsed = kSceneData + 3 * kSceneVals, kSlotData = kSceneUsed + 3, kSlotUsed = kSlotData + 2 * kSlots,
    kNumParams = kSlotUsed + kSlots
};
enum System { kSys20 = 0, kSys51, kSys71 };
enum Format { kFmtMono = 0, kFmtStereo, kFmtSurround, kFmtAmbix };
enum Device { kDevCc16 = 0, kDevCc1, kDevHost };
enum HpProfile { kHpOpen = 0, kHpClosed, kHpInEar, kHpOnEar };

// the scene's parameters, in kSceneData order
constexpr std::array<int, kSceneVals> kSceneParams{kSystem, kFormat, kRotation, kAmbience, kCenterTrim, kFrontSpread, kSideSpread, kRearSpread,
                                                   kLevel0, kLevel0 + 1, kLevel0 + 2, kLevel0 + 3, kLevel0 + 4, kLevel0 + 5, kLevel0 + 6, kLevel0 + 7};

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::monitorsphere
