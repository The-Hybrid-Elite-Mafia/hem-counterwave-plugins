// HEM Resonance Guard - parameter ids, class ids, ranges and the mapping from host values to engine settings.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ResonanceCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace hem::res {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load = DEPTH 0 %: the output is the input, delayed by the latency, bit for bit)
    kParamThreshold = 0, // THRESHOLD 3..15 dB: how far a peak stands above every other peak within +-1/3 octave (app 8)
    kParamSensitivity,   // SENSITIVITY 0..100 %: margin over the local median 25 .. 5 dB (50 % = 15 dB, app)
    kParamBand,          // BAND SELECT ALL (2-12 kHz, app) / LOW 2-4 / MID 4-8 / HIGH 8-12 / WIDE 0.5-16 kHz
    kParamSharpness,     // SHARPNESS / Q 0..100 %: neighbour spread 0 .. 3 bins (50 % = +-1 bin, app)
    kParamRecovery,      // RECOVERY / RELEASE 0..100 %: release factor 0.60 .. 0.97 per frame (50 % = 0.85, app)
    kParamBudget,        // BUDGET LIMIT 0.5..3.0 dB per 1/3-octave band over 4 s (default 3.0)
    kParamDepth,         // DEPTH 0..100 % = the app's stage strength (Gentle 60 %, Deep 100 %). Default 0 = flat
    kParamDetection,     // DETECTION FAST (+-6 frames) / SMOOTH (+-12 frames, app). Changes the latency
    kParamBypass,        // BYPASS (host bypass): delayed input, bit for bit
    kParamHear,          // HEAR / MONITOR (RES ONLY): hear only what is removed
    kParamLock,          // LOCK: hold the current notches
    // ---- read-only values the processor reports (measured)
    kOutInputDb = 100,   // input peak, (dB + 60) / 60
    kOutGrDb,            // deepest cut now, dB / 12
    kOutBudgetUsed,      // worst band loss / BUDGET LIMIT, clamped 0..1
    kOutCount,           // notches deeper than 1 dB now / 32
};

inline constexpr int kNumParams = 11;
inline constexpr double kThrMinDb = 3.0, kThrMaxDb = 15.0;
inline constexpr double kBudgetMinDb = 0.5, kBudgetMaxDb = 3.0;
inline constexpr double kMaxCutDb = 12.0;
inline constexpr int kBandCount = 5;

inline double widthFromNorm(double n) {
    n = std::clamp(n, 0.0, 1.0);
    return n <= 0.5 ? 2.0 * n : 1.0 + 4.0 * (n - 0.5); // 0 .. 1 (app) .. 3 bins
}
inline double releaseFromNorm(double n) {
    n = std::clamp(n, 0.0, 1.0);
    return n <= 0.5 ? 0.60 + 0.50 * n : 0.85 + 0.24 * (n - 0.5); // 0.60 .. 0.85 (app) .. 0.97
}
inline double releaseMs(double factor, double hopSec) { return 1000.0 * hopSec / std::max(1e-6, 1.0 - factor); } // time constant
inline Band bandFromNorm(double n) { return static_cast<Band>(std::clamp(static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * (kBandCount - 1))), 0, kBandCount - 1)); }
inline int halfWindowFromNorm(double n) { return n > 0.5 ? 12 : 6; }

inline constexpr double kDefaults[kNumParams] = {
    (8.0 - kThrMinDb) / (kThrMaxDb - kThrMinDb), // threshold 8 dB (app Gentle)
    0.5,                                         // sensitivity: 15 dB (app)
    0.0,                                         // ALL
    0.5,                                         // +-1 bin (app)
    0.5,                                         // release 0.85 (app)
    1.0,                                         // budget 3.0 dB
    0.0,                                         // depth 0 (flat)
    1.0,                                         // SMOOTH (app)
    0.0,                                         // bypass off
    0.0,                                         // hear off
    0.0,                                         // lock off
};

inline Settings settingsFromNorm(const double* p) {
    auto c = [](double v) { return std::clamp(v, 0.0, 1.0); };
    Settings s;
    s.thresholdDb = kThrMinDb + c(p[kParamThreshold]) * (kThrMaxDb - kThrMinDb);
    s.medianMarginDb = 25.0 - 20.0 * c(p[kParamSensitivity]);
    s.band = bandFromNorm(p[kParamBand]);
    s.widthBins = widthFromNorm(p[kParamSharpness]);
    s.release = releaseFromNorm(p[kParamRecovery]);
    s.budgetDb = kBudgetMinDb + c(p[kParamBudget]) * (kBudgetMaxDb - kBudgetMinDb);
    s.depth = c(p[kParamDepth]);
    s.lock = p[kParamLock] > 0.5;
    return s;
}

inline constexpr int kDispFloats = 2 * ResonanceCore::kDisplayBands + 4;
inline constexpr const char* kMsgDisplayRequest = "HEMResDispReq";
inline constexpr const char* kMsgDisplay = "HEMResDisp";

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x43575245, 0x534F4E31, 0x50524F43); // "HEM1" "CWRE" "SON1" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D31, 0x43575245, 0x534F4E31, 0x43545231);

} // namespace hem::res
