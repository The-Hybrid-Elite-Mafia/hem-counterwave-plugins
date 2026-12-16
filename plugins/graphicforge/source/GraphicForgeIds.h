// HEM GraphicForge - parameter ids, class ids, ranges, factory presets and the host-value -> engine mapping.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "GraphicForgeCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace hem::gforge {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load = every band 0 dB, EQ IN, ANALOG OFF, OUTPUT 0 dB: the input, bit for bit)
    kParamBand0 = 0,     // 31 Hz .. 16 kHz sliders, -12..+12 dB (ids 0..9)
    kParamEqIn = 10,     // EQ IN / OUT
    kParamAnalog,        // ANALOG ON / OFF
    kParamPolL,          // POLARITY left inverted
    kParamPolR,          // POLARITY right inverted
    kParamOutput,        // OUTPUT -18..+18 dB
    kParamBypass,        // MASTER BYPASS (host bypass)
    kParamPreset,        // preset number shown in the PRESET window (not automatable; saved with the project)
    // ---- read-only values the processor reports (measured on the output)
    kOutPeakL = 100,     // block peak, (dBFS + 70) / 76  (-70..+6 dBFS)
    kOutPeakR,
    kOutHeld,            // highest peak since RESET, same scale
    kOutClipL,           // went over 0 dBFS since CLIP RESET
    kOutClipR,
};

inline constexpr int kNumParams = 17;
inline constexpr int kSnapshotParams = 15; // what presets, A/B and UNDO cover: bands, EQ, ANALOG, POLARITY, OUTPUT
inline constexpr int kMaxPresets = 256;
inline constexpr double kMeterFloorDb = -70.0, kMeterTopDb = 6.0;

inline double meterNorm(double db) { return std::clamp((db - kMeterFloorDb) / (kMeterTopDb - kMeterFloorDb), 0.0, 1.0); }
inline double meterDb(double n) { return kMeterFloorDb + std::clamp(n, 0.0, 1.0) * (kMeterTopDb - kMeterFloorDb); }
inline double bandDbFromNorm(double n) { return -kBandRangeDb + 2.0 * kBandRangeDb * std::clamp(n, 0.0, 1.0); }
inline double normFromBandDb(double db) { return std::clamp((db + kBandRangeDb) / (2.0 * kBandRangeDb), 0.0, 1.0); }
inline double outDbFromNorm(double n) { return kOutMinDb + (kOutMaxDb - kOutMinDb) * std::clamp(n, 0.0, 1.0); }
inline double normFromOutDb(double db) { return std::clamp((db - kOutMinDb) / (kOutMaxDb - kOutMinDb), 0.0, 1.0); }
inline double presetFromNorm(double n) { return std::round(std::clamp(n, 0.0, 1.0) * (kMaxPresets - 1)); }
inline double normFromPreset(int i) { return static_cast<double>(std::clamp(i, 0, kMaxPresets - 1)) / (kMaxPresets - 1); }

inline const double kDefaults[kNumParams] = {
    0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, // bands 0 dB
    1.0,                                              // EQ IN
    0.0,                                              // ANALOG OFF
    0.0, 0.0,                                         // polarity normal
    0.5,                                              // OUTPUT 0 dB
    0.0,                                              // not bypassed
    0.0,                                              // preset 0 (EQ Clean)
};

inline Settings settingsFromNorm(const double* p) {
    Settings s;
    for (int b = 0; b < kBands; ++b) s.bandDb[static_cast<std::size_t>(b)] = bandDbFromNorm(p[kParamBand0 + b]);
    s.eqIn = p[kParamEqIn] > 0.5;
    s.analog = p[kParamAnalog] > 0.5;
    s.invert = {p[kParamPolL] > 0.5, p[kParamPolR] > 0.5};
    s.outputDb = outDbFromNorm(p[kParamOutput]);
    s.bypass = p[kParamBypass] > 0.5;
    return s;
}

// ---- factory presets (Hybrid Elite Mafia sound: banjo, slide guitar, fiddle, 808, trap hats; no snare / piano curves)
struct FactoryPreset {
    const char* name;
    std::array<double, kBands> db;
    bool analog;
    double outputDb;
};
inline constexpr std::array<FactoryPreset, 13> kFactory{{
    {"EQ Clean", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, false, 0.0},
    {"Forge Signature", {3, 2, 0, -2, -3, -1, 1, 3, 2, 1}, true, -1.0},
    {"808 Weight", {4, 3, 1, 0, -2, -1, 0, 0, 0, 0}, false, -2.0},
    {"Banjo Sparkle", {-4, -3, -1, 0, -1, 1, 2, 3, 2, 1}, false, 0.0},
    {"Slide Guitar Body", {-3, 0, 2, 1, -1, 0, 1, 1, 0, -1}, true, -0.5},
    {"Fiddle Air", {-6, -4, -1, 0, -1, 0, 1, 2, 3, 4}, false, -1.0},
    {"Vocal Presence", {-8, -4, -1, 0, -1, 0, 2, 3, 1, 1}, false, 0.0},
    {"Hi-Hat Crisp", {-12, -9, -6, -3, 0, 0, 1, 2, 3, 3}, false, 0.0},
    {"Low Cut Clean", {-12, -8, -3, 0, 0, 0, 0, 0, 0, 0}, false, 0.0},
    {"Mud Remover", {0, 0, -2, -4, -2, 0, 0, 0, 0, 0}, false, 0.0},
    {"Harmonica Tame", {-4, -2, 0, 0, 1, -3, -4, -1, 0, 0}, false, 0.0},
    {"Loudness Smile", {5, 3, 0, -2, -3, -2, 0, 2, 3, 4}, false, -3.0},
    {"Telephone", {-12, -12, -12, -6, 2, 6, 4, -6, -12, -12}, false, 0.0},
}};
inline constexpr int kNumFactory = static_cast<int>(kFactory.size());

// normalized snapshot values of a factory preset (the first kSnapshotParams parameters)
inline std::array<double, kSnapshotParams> factorySnapshot(int i) {
    const FactoryPreset& f = kFactory[static_cast<std::size_t>(std::clamp(i, 0, kNumFactory - 1))];
    std::array<double, kSnapshotParams> v{};
    for (int b = 0; b < kBands; ++b) v[static_cast<std::size_t>(b)] = normFromBandDb(f.db[static_cast<std::size_t>(b)]);
    v[kParamEqIn] = 1.0;
    v[kParamAnalog] = f.analog ? 1.0 : 0.0;
    v[kParamPolL] = 0.0;
    v[kParamPolR] = 0.0;
    v[kParamOutput] = normFromOutDb(f.outputDb);
    return v;
}

inline constexpr const char* kMsgReset = "HEMGForgeReset"; // attribute "what": 1 = peak hold, 2 = clip lamps

static const Steinberg::FUID kProcessorUID(0x48454D32, 0x47464F52, 0x47454551, 0x50524F43); // "HEM2" "GFOR" "GEEQ" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D32, 0x47464F52, 0x47454551, 0x43545231);

} // namespace hem::gforge
