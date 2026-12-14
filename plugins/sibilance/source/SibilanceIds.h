// HEM Sibilance Zero - parameter ids, class ids, ranges and the mapping from host values to engine settings.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "SibilanceCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace hem::sib {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load = RANGE 0 dB: the output is the input, delayed by the latency, bit for bit)
    kParamThreshold = 0, // THRESHOLD 0..15 dB above the band's running median (default 6, app value)
    kParamRange,         // RANGE 0..15 dB largest cut (default 0 = nothing changes)
    kParamFrequency,     // FREQUENCY 4.5..8 kHz lower edge of the band (default 4.5 kHz, app value)
    kParamShape,         // SHAPE 0..100 % narrow (only the burst above each bin's usual level) .. shelf
    kParamSpeed,         // SPEED / RELEASE 0..100 % = release factor 0.60 (fast) .. 0.95 (smooth); default 0.8 (app)
    kParamLookahead,     // LOOKAHEAD 1..6 frames (11..64 ms), default 6; changes the latency (applied on the next start)
    kParamVoiceGate,     // VOICE GATE off / on (default on, app behaviour)
    kParamBypass,        // BYPASS (host bypass): delayed input, bit for bit
    kParamListen,        // LISTEN / MONITOR: hear only what is removed
    kParamAuto,          // AUTO: Correction Budget self-limit on / off (default on)
    kParamBudget,        // BUDGET LIMIT 0.5..3.0 dB per 4 s phrase (default 2.4, app); last 30 s limit = a quarter of it
    kParamBurstCredit,   // BURST CREDIT 0..3 dB (app Gentle 0, Deep 2). Host parameter only: the faceplate has no knob for it
    // ---- read-only values the processor reports (measured)
    kOutInputDb = 100,   // input peak, (dB + 60) / 60
    kOutGrDb,            // largest cut this frame, dB / 15
    kOutBudgetUsed,      // phrase loss / phrase limit, clamped 0..1
};

inline constexpr int kNumParams = 12;

inline constexpr double kRangeMaxDb = 15.0, kThresholdMaxDb = 15.0;
inline constexpr double kFreqMinHz = 4500.0, kFreqMaxHz = 8000.0;
inline constexpr double kReleaseMin = 0.60, kReleaseMax = 0.95;
inline constexpr double kBudgetMinDb = 0.5, kBudgetMaxDb = 3.0, kBurstMaxDb = 3.0;

inline constexpr double kDefaults[kNumParams] = {
    6.0 / kThresholdMaxDb,                              // threshold 6 dB
    0.0,                                                // range 0 dB (flat)
    0.0,                                                // 4.5 kHz
    0.0,                                                // narrow
    (0.8 - kReleaseMin) / (kReleaseMax - kReleaseMin),  // release 0.8
    1.0,                                                // 6 frames
    1.0,                                                // voice gate on
    0.0,                                                // bypass off
    0.0,                                                // listen off
    1.0,                                                // auto on
    (2.4 - kBudgetMinDb) / (kBudgetMaxDb - kBudgetMinDb), // 2.4 dB
    0.0,                                                // burst credit 0
};

inline int lookaheadFromNorm(double n) { return 1 + static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * 5.0)); }

// Host (normalised) values -> engine settings. Shared by the processor and the tests.
inline Settings settingsFromNorm(const double* p) {
    auto c = [](double v) { return std::clamp(v, 0.0, 1.0); };
    Settings s;
    s.thresholdDb = c(p[kParamThreshold]) * kThresholdMaxDb;
    s.rangeDb = c(p[kParamRange]) * kRangeMaxDb;
    s.freqLoHz = kFreqMinHz + c(p[kParamFrequency]) * (kFreqMaxHz - kFreqMinHz);
    s.shape = c(p[kParamShape]);
    s.release = kReleaseMin + c(p[kParamSpeed]) * (kReleaseMax - kReleaseMin);
    s.voiceGate = p[kParamVoiceGate] > 0.5;
    s.budget = p[kParamAuto] > 0.5;
    s.phraseLimitDb = kBudgetMinDb + c(p[kParamBudget]) * (kBudgetMaxDb - kBudgetMinDb);
    s.songLimitDb = s.phraseLimitDb / 4.0;
    s.burstCreditDb = c(p[kParamBurstCredit]) * kBurstMaxDb;
    return s;
}

// Message ids between controller and processor (UI thread only).
inline constexpr const char* kMsgDisplayRequest = "HEMSibDispReq";
inline constexpr const char* kMsgDisplay = "HEMSibDisp";

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x43575349, 0x42494C31, 0x50524F43); // "HEM1" "CWSI" "BIL1" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D31, 0x43575349, 0x42494C31, 0x43545231);

} // namespace hem::sib
