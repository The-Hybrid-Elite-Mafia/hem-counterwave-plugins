// HEM Hum Null - parameter ids, class ids, ranges and the mapping from host values to engine settings.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HumCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace hem::hum {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load = HUM DEPTH 0 %: the output is the input, bit for bit, latency 0)
    kParamBase = 0,   // BASE FREQ 50 Hz / 60 Hz / AUTO (default AUTO)
    kParamDepth,      // HUM DEPTH 0..100 % (default 0 = nothing changes)
    kParamHarmonics,  // HARMONICS 1..16 (default 8)
    kParamWhine,      // WHINE FILTER: OFF, or a tone from 1 to 20 kHz (default OFF)
    kParamBandwidth,  // BANDWIDTH: tracking range of the fundamental, +-0.05 .. +-1 Hz (default +-0.2 Hz)
    kParamDecay,      // DECAY / SMOOTH: averaging time of the hum model, 0.25 .. 8 s (default 4 s)
    kParamAdapt,      // DYNAMIC ADAPTATION 0..100 %: speed of the frequency lock (default 50 %)
    kParamMode,       // MODE: FIXED / TRACKING (default TRACKING)
    kParamBypass,     // BYPASS (host bypass): the input, bit for bit
    kParamListen,     // LISTEN (HUM ONLY): hear only what is removed
    kParamNullLock,   // NULL LOCK: freeze the learned hum model (keeps subtracting it)
    // ---- read-only values the processor reports (measured)
    kOutInputDb = 100, // input peak, (dB + 60) / 60
    kOutRemovedDb,     // level of what is removed relative to the input, (dB + 60) / 60 (0 = -60 dB or less)
    kOutLocked,        // locked hum lines / 16
    kOutWhineDb,       // RMS level of the locked whine, (dB + 90) / 90
};

inline constexpr int kNumParams = 11;
inline constexpr int kMaxHarm = HumCore::kMaxHarmonics;

inline constexpr double kWhineOff = 0.02;                      // normalized values below this = OFF
inline constexpr double kWhineMinHz = 1000.0, kWhineMaxHz = 20000.0;
inline constexpr double kBandMinHz = 0.05, kBandMaxHz = 1.0;
inline constexpr double kDecayMinS = 0.25, kDecayMaxS = 8.0;

inline double whineHzFromNorm(double n) {
    n = std::clamp(n, 0.0, 1.0);
    if (n < kWhineOff) return 0.0;
    return kWhineMinHz * std::pow(kWhineMaxHz / kWhineMinHz, (n - kWhineOff) / (1.0 - kWhineOff));
}
inline double normFromWhineHz(double hz) {
    if (hz <= 0.0) return 0.0;
    const double t = std::log(std::clamp(hz, kWhineMinHz, kWhineMaxHz) / kWhineMinHz) / std::log(kWhineMaxHz / kWhineMinHz);
    return kWhineOff + t * (1.0 - kWhineOff);
}
inline double bandHzFromNorm(double n) { return kBandMinHz * std::pow(kBandMaxHz / kBandMinHz, std::clamp(n, 0.0, 1.0)); }
inline double normFromBandHz(double hz) { return std::log(std::clamp(hz, kBandMinHz, kBandMaxHz) / kBandMinHz) / std::log(kBandMaxHz / kBandMinHz); }
inline double decaySecFromNorm(double n) { return kDecayMinS * std::pow(kDecayMaxS / kDecayMinS, std::clamp(n, 0.0, 1.0)); }
inline double normFromDecaySec(double s) { return std::log(std::clamp(s, kDecayMinS, kDecayMaxS) / kDecayMinS) / std::log(kDecayMaxS / kDecayMinS); }
inline int harmonicsFromNorm(double n) { return 1 + static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * (kMaxHarm - 1))); }
inline Base baseFromNorm(double n) { return static_cast<Base>(std::clamp(static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * 2.0)), 0, 2)); }

inline const double kDefaults[kNumParams] = {
    1.0,                    // AUTO
    0.0,                    // depth 0 % (flat)
    7.0 / 15.0,             // 8 harmonics
    0.0,                    // whine off
    normFromBandHz(0.2),    // +-0.2 Hz
    normFromDecaySec(4.0),  // 4 s
    0.5,                    // adaptation 50 %
    1.0,                    // tracking
    0.0,                    // bypass off
    0.0,                    // listen off
    0.0,                    // null lock off
};

// Host (normalised) values -> engine settings. Shared by the processor and the tests.
inline Settings settingsFromNorm(const double* p) {
    Settings s;
    s.base = baseFromNorm(p[kParamBase]);
    s.depth = std::clamp(p[kParamDepth], 0.0, 1.0);
    s.harmonics = harmonicsFromNorm(p[kParamHarmonics]);
    s.whineHz = whineHzFromNorm(p[kParamWhine]);
    s.rangeHz = bandHzFromNorm(p[kParamBandwidth]);
    s.smoothSec = decaySecFromNorm(p[kParamDecay]);
    s.adaptation = std::clamp(p[kParamAdapt], 0.0, 1.0);
    s.tracking = p[kParamMode] > 0.5;
    s.nullLock = p[kParamNullLock] > 0.5;
    return s;
}

// Display sent from the processor to the editor (UI thread only, IMessage)
inline constexpr int kDisplayBands = 240;          // log bands 20 Hz .. 20 kHz
inline constexpr double kDisplayLoHz = 20.0, kDisplayHiHz = 20000.0;
inline constexpr int kDisplayFloats = 2 * kDisplayBands + 2 * kMaxHarm + 7;
inline constexpr const char* kMsgDisplayRequest = "HEMHumDispReq";
inline constexpr const char* kMsgDisplay = "HEMHumDisp";

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x43574855, 0x4D4E5531, 0x50524F43); // "HEM1" "CWHU" "MNU1" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D31, 0x43574855, 0x4D4E5531, 0x43545231);

} // namespace hem::hum
