// HEM CounterWave Render - parameter ids, class ids and parameter ranges.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace hem::render {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (all start dead flat)
    kParamDenoise = 0,  // DE-NOISE 0..100 %
    kParamDeclip,       // DE-CLIP 0..100 %
    kParamDeclick,      // DE-CLICK 0..100 %
    kParamHum,          // DE-HUM 0..100 %
    kParamSpectral,     // SPECTRAL (haze / sibilance / resonance stage) 0..100 %
    kParamDeep,         // CLEAN MODE: 0 = Gentle, 1 = Deep
    kParamDepth,        // RESTORATION DEPTH 0..100 % (master strength)
    kParamGain,         // OUTPUT GAIN -12..+12 dB
    kParamGuard,        // BUDGET GUARD on / off
    kParamBypass,       // BYPASS (host bypass)
    kParamMonitor,      // MONITOR: 0 = restored, 1 = removed (restored - original)
    kParamAnalyze,      // ANALYZE button (momentary)
    kParamRender,       // RENDER button (momentary)
    // ---- PRIVATE BUILD (Steve's PC only; not in the free release)
    kParamGapMethod,    // GAP METHOD: LSAR (app) / FWD-BWD AR / REFEREE / REFEREE + FWD-BWD (list of 4)
    kParamAiRecipe,     // AI REBUILD: OFF / VOCALS / GUITAR / BASS / KEYS / SYNTH / ORCHESTRAL / DRUMS / PERCUSSION (list of 9)
    kParamSpace,        // SPACE RECLAIM 0..100 % (app Space Reclaim / dereverb; cuts whenever turned up). After the private ids so saved private projects keep their values
    // ---- read-only values the processor reports (measured)
    kOutState = 100,    // State as index / 8
    kOutCaptured,       // captured seconds / 600
    kOutDnaPass,        // DNA checks passed / judged
    kOutDnaMargin,      // 1 - worst ratio, clamped 0..1
    kOutBudgetUsed,     // worst budget item spent, 0..1 (1 = at the limit; clamped)
    kOutChange,         // change re song, (dB + 60) / 60 clamped 0..1
    kOutPlaying,        // 1 while restored audio is being played
};

inline constexpr double kGainMinDb = -12.0, kGainMaxDb = 12.0;
inline constexpr double kMaxCaptureSeconds = 600.0; // 10 minutes per clip
inline double gainDbFromNorm(double n) { return kGainMinDb + (kGainMaxDb - kGainMinDb) * std::clamp(n, 0.0, 1.0); }
inline double gainNormFromDb(double db) { return (db - kGainMinDb) / (kGainMaxDb - kGainMinDb); }

// Message ids between controller and processor (UI thread only).
inline constexpr const char* kMsgSnapshotRequest = "HEMRenderSnapReq";
inline constexpr const char* kMsgSnapshot = "HEMRenderSnap";
inline constexpr const char* kMsgAiPack = "HEMRenderAiPack"; // PRIVATE BUILD: "path" (UTF-8 bytes), controller <-> processor

// PRIVATE BUILD list parameters (normalized value <-> index)
inline int listIndex(double norm, int count) { return std::clamp(static_cast<int>(std::lround(std::clamp(norm, 0.0, 1.0) * (count - 1))), 0, count - 1); }
inline double listNorm(int index, int count) { return count > 1 ? static_cast<double>(index) / (count - 1) : 0.0; }

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x43575245, 0x4E445031, 0x50524F43); // "HEM1" "CWRE" "NDP1" "PROC" (PRIVATE BUILD: own IDs)
static const Steinberg::FUID kControllerUID(0x48454D31, 0x43575245, 0x4E445031, 0x43545231); // PRIVATE BUILD

} // namespace hem::render
