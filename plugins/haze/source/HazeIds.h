// HEM Haze Clean - parameter ids, class ids, ranges and the mapping from host values to engine settings.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HazeCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace hem::haze {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load = HAZE DEPTH 0 %: the output is the input, delayed by the latency, bit for bit)
    kParamThreshold = 0, // THRESHOLD -6..+6 dB: scales the haze-floor estimate (0 dB = app x2.5)
    kParamDepth,         // HAZE DEPTH 0..100 % = the app's stage strength (Gentle 51 %, Deep 100 %). Default 0 = flat
    kParamFocus,         // HF FOCUS 4..18 kHz (log): where cleaning reaches full weight (5 kHz = app)
    kParamTransient,     // TRANSIENT PRESERVE 0..100 % (50 % = app)
    kParamSmoothing,     // SMOOTHING FAST 1x1 / NATURAL 3x3 (app) / DEEP 5x5
    kParamBudget,        // BUDGET LIMIT 0.5..3.0 dB per 1/3-octave band over 4 s (used when AUTO CLEAN is lit)
    kParamMix,           // MIX 0..100 %: share of the correction applied (100 % default)
    kParamMode,          // MODE: AUTO (steadiness gate, app; lever up) / MANUAL (gate off)
    kParamBypass,        // BYPASS (host bypass): delayed input, bit for bit
    kParamListen,        // LISTEN (HAZE ONLY): hear only what is removed
    kParamAutoClean,     // AUTO CLEAN: budget self-limit on
    // ---- read-only values the processor reports (measured)
    kOutInputDb = 100,   // input peak, (dB + 60) / 60
    kOutReductionDb,     // 2-20 kHz level drop now, dB / 12
    kOutBudgetUsed,      // worst band loss / BUDGET LIMIT, clamped 0..1 (0 while AUTO CLEAN is off)
    kOutShimmer,         // SHIMMER INDEX 0..1
};

inline constexpr int kNumParams = 11;
inline constexpr double kThrMinDb = -6.0, kThrMaxDb = 6.0;
inline constexpr double kFocusMinHz = 4000.0, kFocusMaxHz = 18000.0;
inline constexpr double kBudgetMinDb = 0.5, kBudgetMaxDb = 3.0;
inline constexpr double kMaxRedDb = 12.0;

inline double focusHzFromNorm(double n) { return kFocusMinHz * std::pow(kFocusMaxHz / kFocusMinHz, std::clamp(n, 0.0, 1.0)); }
inline double normFromFocusHz(double hz) {
    return std::log(std::clamp(hz, kFocusMinHz, kFocusMaxHz) / kFocusMinHz) / std::log(kFocusMaxHz / kFocusMinHz);
}
inline int smoothFromNorm(double n) { return std::clamp(static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * 2.0)), 0, 2); }

inline const double kDefaults[kNumParams] = {
    0.5,                     // threshold 0 dB (app)
    0.0,                     // depth 0 (flat)
    normFromFocusHz(5000.0), // 5 kHz (app)
    0.5,                     // transient preserve 50 % (app)
    0.5,                     // NATURAL (app)
    1.0,                     // budget 3.0 dB
    1.0,                     // mix 100 %
    1.0,                     // AUTO (app)
    0.0,                     // bypass off
    0.0,                     // listen off
    0.0,                     // auto clean off
};

inline Settings settingsFromNorm(const double* p) {
    auto c = [](double v) { return std::clamp(v, 0.0, 1.0); };
    Settings s;
    s.thresholdDb = kThrMinDb + c(p[kParamThreshold]) * (kThrMaxDb - kThrMinDb);
    s.depth = c(p[kParamDepth]);
    s.focusHz = focusHzFromNorm(p[kParamFocus]);
    s.transient = c(p[kParamTransient]);
    s.smoothRadius = smoothFromNorm(p[kParamSmoothing]);
    s.budgetDb = kBudgetMinDb + c(p[kParamBudget]) * (kBudgetMaxDb - kBudgetMinDb);
    s.mix = c(p[kParamMix]);
    s.autoMode = p[kParamMode] > 0.5;
    s.budget = p[kParamAutoClean] > 0.5;
    return s;
}

inline constexpr int kDispFloats = 3 * HazeCore::kDisplayBands + 2;
inline constexpr const char* kMsgDisplayRequest = "HEMHazeDispReq";
inline constexpr const char* kMsgDisplay = "HEMHazeDisp";

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x4357485A, 0x434C4E31, 0x50524F43); // "HEM1" "CWHZ" "CLN1" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D31, 0x4357485A, 0x434C4E31, 0x43545231);

} // namespace hem::haze
