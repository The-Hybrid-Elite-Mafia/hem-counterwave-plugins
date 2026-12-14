// HEM Declip Live - parameter ids, class ids, ranges and the mapping from host values to engine settings.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DeclipCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace hem::declip {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load = DRY / WET 0 %: the output is the input, delayed by the latency, bit for bit)
    kParamThreshold = 0, // CLIP THRESHOLD -12..0 dBFS (used when AUTO THRESH is off)
    kParamCurve,         // REPAIR CURVE SOFT 97 % / LINEAR 99 % / HARD 100 % of the clip level (HARD = app)
    kParamPunch,         // PUNCH / TRANSIENT 0..100 %: restored peaks bounded at 1x..4x the clip level (100 % = app)
    kParamHf,            // HF RESTORE 0..10: AR model order 8..48 (6 = 32, app)
    kParamTrim,          // OUTPUT TRIM -12..+12 dB
    kParamBudget,        // BUDGET LIMIT 0.5..3.0 dB: most the repairs may raise the level over 4 s
    kParamMix,           // DRY / WET MIX 0..100 % (100 % = app strength 1.0). Default 0 = flat
    kParamAuto,          // AUTO THRESH: clip level = 99.9 % of the running peak when it reaches 0.98 FS (app)
    kParamBypass,        // BYPASS (host bypass): delayed input, bit for bit
    kParamDelta,         // DELTA LISTEN: hear only the change
    kParamLock,          // PEAK LOCK: hold the clip level found so far
    // ---- read-only values the processor reports (measured)
    kOutInputDb = 100,   // input peak, (dB + 48) / 54
    kOutRepairDb,        // tallest restored peak above the clip level, dB / 12
    kOutOutputDb,        // output peak, (dB + 48) / 54
    kOutBudgetUsed,      // level rise over 4 s / BUDGET LIMIT, 0..1
};

inline constexpr int kNumParams = 11;
inline constexpr double kThrMinDb = -12.0, kThrMaxDb = 0.0;
inline constexpr double kTrimMinDb = -12.0, kTrimMaxDb = 12.0;
inline constexpr double kBudgetMinDb = 0.5, kBudgetMaxDb = 3.0;
inline constexpr double kMeterFloorDb = -48.0, kMeterSpanDb = 54.0; // -48 .. +6 dBFS
inline constexpr double kMaxRepairDb = 12.0;                        // 4 x the clip level

inline int curveFromNorm(double n) { return std::clamp(static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * 2.0)), 0, 2); }
inline double hfFromNorm(double n) { return std::clamp(n, 0.0, 1.0) * 10.0; }
inline int orderFromNorm(double n) { return static_cast<int>(std::lround(8.0 + 4.0 * hfFromNorm(n))); }

inline constexpr double kDefaults[kNumParams] = {
    1.0, // threshold 0 dBFS
    1.0, // HARD (app)
    1.0, // punch 100 % (app 4x)
    0.6, // HF RESTORE 6 = order 32 (app)
    0.5, // trim 0 dB
    1.0, // budget 3.0 dB
    0.0, // mix 0 (flat)
    1.0, // AUTO THRESH on (app)
    0.0, // bypass off
    0.0, // delta off
    0.0, // peak lock off
};

inline Settings settingsFromNorm(const double* p) {
    auto c = [](double v) { return std::clamp(v, 0.0, 1.0); };
    Settings s;
    s.thresholdDb = kThrMinDb + c(p[kParamThreshold]) * (kThrMaxDb - kThrMinDb);
    s.curve = curveFromNorm(p[kParamCurve]);
    s.punch = c(p[kParamPunch]);
    s.arOrder = orderFromNorm(p[kParamHf]);
    s.trimDb = kTrimMinDb + c(p[kParamTrim]) * (kTrimMaxDb - kTrimMinDb);
    s.budgetDb = kBudgetMinDb + c(p[kParamBudget]) * (kBudgetMaxDb - kBudgetMinDb);
    s.mix = c(p[kParamMix]);
    s.autoThresh = p[kParamAuto] > 0.5;
    s.lock = p[kParamLock] > 0.5;
    return s;
}

inline constexpr int kScopeFloats = 2 * DeclipCore::kScopeLen;
inline constexpr int kDispFloats = kScopeFloats + 7;
inline constexpr const char* kMsgDisplayRequest = "HEMDeclipDispReq";
inline constexpr const char* kMsgDisplay = "HEMDeclipDisp";

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x43574443, 0x4C495031, 0x50524F43); // "HEM1" "CWDC" "LIP1" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D31, 0x43574443, 0x4C495031, 0x43545231);

} // namespace hem::declip
