// HEM ChannelMatrix - parameter ids, value laws and factory presets (no VST3 headers: shared by the plug-in and tests).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChannelMatrixEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace hem::cmatrix {

enum ParamId : std::uint32_t {
    // PRE
    kParamPreEnable = 0, kParamPreMode, kParamSatAmount, kParamSatType, kParamPreHp, kParamPreLp, kParamPreSlope, kParamPreReso, kParamPreBump,
    // EQ
    kParamEqEnable, kParamEqMode,
    kParamLowFreq, kParamLowGain, kParamLowQ, kParamLowType,
    kParamLmFreq, kParamLmGain, kParamLmQ, kParamLmType,
    kParamHmFreq, kParamHmGain, kParamHmQ, kParamHmType,
    kParamHiFreq, kParamHiGain, kParamHiQ, kParamHiType,
    // DUAL DYNAMICS
    kParamDualEnable, kParamDualMode,
    kParamB1Type, kParamB1Freq, kParamB1Thresh, kParamB1Listen, kParamB1Out,
    kParamB2Type, kParamB2Freq, kParamB2Thresh, kParamB2Listen, kParamB2Out,
    // COMPRESSOR
    kParamCompEnable, kParamCompMode, kParamCompChar, kParamCompThresh, kParamCompRatio, kParamCompAttack, kParamCompRelease,
    kParamCompMix, kParamCompOut, kParamCompScType, kParamCompScFreq, kParamCompScQ, kParamCompListen,
    // GATE
    kParamGateEnable, kParamGateMode, kParamGateExpand, kParamGateThresh, kParamGateFloor, kParamGateClose, kParamGateAttack,
    kParamGateRelease, kParamGateScHp, kParamGateScLp, kParamGateHpFreq, kParamGateLpFreq, kParamGateListen, kParamGateLink,
    // INSERT
    kParamInsEnable, kParamInsMode, kParamInsMix, kParamInsDryWet, kParamInsScExt, kParamInsListen,
    // MASTER
    kParamInput, kParamOutput, kParamWidth, kParamMonitor, kParamLimiter, kParamPolarity, kParamVuSource, kParamVuCal,
    // module order and EXT SIDECHAIN
    kParamOrder, kParamKeySource, kParamKeyChannel, kParamKeyHp, kParamKeyLp,
    // not part of presets / A-B / undo
    kParamBypass,      // MASTER BYPASS (host bypass)
    kParamFocus,       // which module EXPAND marks (the expanded editor's CURRENT module)
    kParamLinkMode,    // CHANNEL LINK: OFF / LINK (live link with the other ChannelMatrix channels in the same group)
    kParamGroup,       // GROUP A..D
    kParamScopeAll, kParamScopeEq, kParamScopeDyn, kParamScopeGate, kParamScopeComp, kParamScopeInsert, kParamExcludeSc,
    kParamFocusAll,    // FOCUS: CURRENT (only the EXPANDed module) / ALL (the LINK SCOPE)
    kParamPreset,      // hidden: preset number
    // read-only outputs to the faceplate
    kOutInPeakL = 200, kOutInPeakR, kOutOutPeakL, kOutOutPeakR, // (dBFS + 60) / 60
    kOutB1Gr, kOutB2Gr, kOutCompGr, kOutGateGr,                  // dB / 24
    kOutVu,                                                      // (VU + 20) / 23
    kOutListening,
};
inline constexpr int kNumParams = kParamPreset + 1;
inline constexpr int kSnapshotParams = kParamKeyLp + 1;  // presets, A/B, UNDO and LINK / COPY cover these
inline constexpr int kMaxPresets = 256;
inline constexpr double kMeterFloorDb = -60.0;
inline constexpr double kGrMeterDb = 24.0;
inline constexpr int kNumGroups = 4;

// ------------------------------------------------------------------------------------------------ value laws
inline double cl01(double n) { return std::clamp(n, 0.0, 1.0); }
inline double logMap(double n, double lo, double hi) { return lo * std::pow(hi / lo, cl01(n)); }
inline double logNorm(double v, double lo, double hi) { return cl01(std::log(std::clamp(v, lo, hi) / lo) / std::log(hi / lo)); }
inline double linMap(double n, double lo, double hi) { return lo + (hi - lo) * cl01(n); }
inline double linNorm(double v, double lo, double hi) { return cl01((v - lo) / (hi - lo)); }
inline int listIndex(double n, int count) { return static_cast<int>(std::lround(cl01(n) * (count - 1))); }
inline double listNorm(int i, int count) { return count > 1 ? static_cast<double>(std::clamp(i, 0, count - 1)) / (count - 1) : 0.0; }
inline bool on(double n) { return n > 0.5; }

// PRE HP: fully left = OFF; LP: fully right = OFF; otherwise 20 Hz - 20 kHz
inline constexpr double kOffEdge = 0.0005;
inline double preHpFromNorm(double n) { return n <= kOffEdge ? 0.0 : logMap(n, 20.0, 20000.0); }
inline double normFromPreHp(double hz) { return hz <= 0.0 ? 0.0 : std::max(0.001, logNorm(hz, 20.0, 20000.0)); }
inline double preLpFromNorm(double n) { return n >= 1.0 - kOffEdge ? 0.0 : logMap(n, 20.0, 20000.0); }
inline double normFromPreLp(double hz) { return hz <= 0.0 ? 1.0 : std::min(0.999, logNorm(hz, 20.0, 20000.0)); }
inline constexpr std::array<double, 4> kEqLo{20.0, 50.0, 500.0, 5000.0}, kEqHi{500.0, 1000.0, 5000.0, 20000.0};
inline double qFromNorm(double n) { return logMap(n, 0.1, 10.0); }
inline double normFromQ(double q) { return logNorm(q, 0.1, 10.0); }

// INPUT / OUTPUT faders: the marks +18 +12 +6 0 -6 -12 -18 -24 sit evenly from the top of the travel down; under
// -24 the fader fades to silence at the bottom. normalized = fader position.
inline constexpr std::array<double, 8> kFaderMarksDb{18.0, 12.0, 6.0, 0.0, -6.0, -12.0, -18.0, -24.0};
inline constexpr int kFaderGaps = 7;
inline constexpr double kFaderMarkTop = 1.0, kFaderMarkBottom = 0.06; // = the faceplate script's MARK_BOTTOM_POS
inline constexpr double kFaderLowDb = -24.0;
inline double faderMarkPos(int k) { return kFaderMarkTop - (kFaderMarkTop - kFaderMarkBottom) * k / kFaderGaps; }
inline double faderDbFromNorm(double n) {
    n = cl01(n);
    if (n < kFaderMarkBottom) return n <= 0.0 ? -200.0 : kFaderLowDb + 20.0 * std::log10(n / kFaderMarkBottom);
    for (int k = 0; k < kFaderGaps; ++k) {
        const double a = faderMarkPos(k), b = faderMarkPos(k + 1);
        if (n >= b)
            return kFaderMarksDb[static_cast<std::size_t>(k + 1)] +
                   (n - b) / (a - b) * (kFaderMarksDb[static_cast<std::size_t>(k)] - kFaderMarksDb[static_cast<std::size_t>(k + 1)]);
    }
    return kFaderLowDb;
}
inline double faderGainFromNorm(double n) {
    n = cl01(n);
    if (n <= 0.0) return 0.0;
    if (n < kFaderMarkBottom) return std::pow(10.0, kFaderLowDb / 20.0) * (n / kFaderMarkBottom);
    return std::pow(10.0, faderDbFromNorm(n) / 20.0);
}
inline double normFromFaderDb(double db) {
    if (db <= kFaderLowDb) return kFaderMarkBottom;
    for (int k = 0; k < kFaderGaps; ++k) {
        const double hi = kFaderMarksDb[static_cast<std::size_t>(k)], lo = kFaderMarksDb[static_cast<std::size_t>(k + 1)];
        if (db >= lo) return faderMarkPos(k + 1) + (std::min(db, hi) - lo) / (hi - lo) * (faderMarkPos(k) - faderMarkPos(k + 1));
    }
    return kFaderMarkBottom;
}
inline double faderPosFromDb(double db) {
    return db <= kFaderLowDb ? kFaderMarkBottom * std::pow(10.0, (db - kFaderLowDb) / 20.0) : normFromFaderDb(std::min(db, 18.0));
}

// module order: the 720 orders of the six modules, 0 = PRE > EQ > DUAL DYN > COMP > GATE > INSERT
inline constexpr int kNumOrders = 720;
inline std::array<int, kNumModules> orderFromIndex(int idx) {
    std::array<int, kNumModules> pool{kModPre, kModEq, kModDual, kModComp, kModGate, kModInsert}, out{};
    idx = std::clamp(idx, 0, kNumOrders - 1);
    int n = kNumModules, fact = 120;
    for (int k = 0; k < kNumModules; ++k) {
        const int pick = idx / fact;
        idx %= fact;
        out[static_cast<std::size_t>(k)] = pool[static_cast<std::size_t>(pick)];
        for (int j = pick; j < n - 1; ++j) pool[static_cast<std::size_t>(j)] = pool[static_cast<std::size_t>(j + 1)];
        --n;
        fact = n > 1 ? fact / n : 1;
    }
    return out;
}
inline int indexFromOrder(const std::array<int, kNumModules>& o) {
    std::array<int, kNumModules> pool{kModPre, kModEq, kModDual, kModComp, kModGate, kModInsert};
    int n = kNumModules, fact = 120, idx = 0;
    for (int k = 0; k < kNumModules; ++k) {
        int pick = 0;
        while (pick < n && pool[static_cast<std::size_t>(pick)] != o[static_cast<std::size_t>(k)]) ++pick;
        if (pick >= n) return 0; // not a permutation
        idx += pick * fact;
        for (int j = pick; j < n - 1; ++j) pool[static_cast<std::size_t>(j)] = pool[static_cast<std::size_t>(j + 1)];
        --n;
        fact = n > 1 ? fact / n : 1;
    }
    return idx;
}
inline constexpr std::array<const char*, kNumModules> kModuleNames{"PRE", "EQ", "DUAL DYNAMICS", "COMPRESSOR", "GATE", "INSERT"};
inline constexpr std::array<const char*, kNumModules> kModuleShort{"PRE", "EQ", "DUAL DYN", "COMP", "GATE", "INSERT"};

inline double meterNorm(double db) { return cl01((db - kMeterFloorDb) / -kMeterFloorDb); }
inline double meterDb(double n) { return kMeterFloorDb * (1.0 - cl01(n)); }
inline double grNorm(double db) { return cl01(db / kGrMeterDb); }
inline double vuNorm(double vuDb) { return cl01((vuDb + 20.0) / 23.0); }
inline double vuDbFromNorm(double n) { return -20.0 + 23.0 * cl01(n); }
inline double presetFromNorm(double n) { return std::round(cl01(n) * (kMaxPresets - 1)); }
inline double normFromPreset(int i) { return static_cast<double>(std::clamp(i, 0, kMaxPresets - 1)) / (kMaxPresets - 1); }

// ------------------------------------------------------------------------------------------------ settings <-> knobs
using Snapshot = std::array<double, kSnapshotParams>;

inline Settings settingsFromNorm(const double* p) {
    Settings s;
    s.pre.enable = on(p[kParamPreEnable]);
    s.pre.mode = listIndex(p[kParamPreMode], kNumModes);
    s.pre.satPct = linMap(p[kParamSatAmount], 0.0, 100.0);
    s.pre.satType = listIndex(p[kParamSatType], kNumSatTypes);
    s.pre.hpHz = preHpFromNorm(p[kParamPreHp]);
    s.pre.lpHz = preLpFromNorm(p[kParamPreLp]);
    s.pre.slope = listIndex(p[kParamPreSlope], 4);
    s.pre.reso = logMap(p[kParamPreReso], 0.1, 2.0);
    s.pre.bump = listIndex(p[kParamPreBump], 3);
    s.eq.enable = on(p[kParamEqEnable]);
    s.eq.mode = listIndex(p[kParamEqMode], kNumModes);
    for (std::size_t b = 0; b < 4; ++b) {
        const std::uint32_t base = kParamLowFreq + static_cast<std::uint32_t>(b) * 4;
        s.eq.band[b].hz = logMap(p[base], kEqLo[b], kEqHi[b]);
        s.eq.band[b].db = linMap(p[base + 1], -18.0, 18.0);
        s.eq.band[b].q = qFromNorm(p[base + 2]);
        s.eq.band[b].type = listIndex(p[base + 3], (b == 1 || b == 2) ? 3 : 2);
    }
    s.dual.enable = on(p[kParamDualEnable]);
    s.dual.mode = listIndex(p[kParamDualMode], kNumModes);
    for (std::size_t b = 0; b < 2; ++b) {
        const std::uint32_t base = kParamB1Type + static_cast<std::uint32_t>(b) * 5;
        s.dual.band[b].type = listIndex(p[base], 3);
        s.dual.band[b].hz = b == 0 ? logMap(p[base + 1], 20.0, 5000.0) : logMap(p[base + 1], 500.0, 20000.0);
        s.dual.band[b].threshDb = linMap(p[base + 2], -60.0, 0.0);
        s.dual.band[b].listen = on(p[base + 3]);
        s.dual.band[b].outDb = linMap(p[base + 4], -24.0, 24.0);
    }
    s.comp.enable = on(p[kParamCompEnable]);
    s.comp.mode = listIndex(p[kParamCompMode], kNumModes);
    s.comp.character = listIndex(p[kParamCompChar], 4);
    s.comp.threshDb = linMap(p[kParamCompThresh], -60.0, 0.0);
    s.comp.ratio = logMap(p[kParamCompRatio], 1.0, 20.0);
    s.comp.attackMs = logMap(p[kParamCompAttack], 0.1, 200.0);
    s.comp.releaseMs = logMap(p[kParamCompRelease], 5.0, 2000.0);
    s.comp.mixPct = linMap(p[kParamCompMix], 0.0, 100.0);
    s.comp.outDb = linMap(p[kParamCompOut], -24.0, 24.0);
    s.comp.scType = listIndex(p[kParamCompScType], 3);
    s.comp.scHz = logMap(p[kParamCompScFreq], 20.0, 1000.0);
    s.comp.scQ = qFromNorm(p[kParamCompScQ]);
    s.comp.listen = on(p[kParamCompListen]);
    s.gate.enable = on(p[kParamGateEnable]);
    s.gate.mode = listIndex(p[kParamGateMode], kNumModes);
    s.gate.expand = on(p[kParamGateExpand]);
    s.gate.threshDb = linMap(p[kParamGateThresh], -60.0, 0.0);
    s.gate.floorDb = linMap(p[kParamGateFloor], -60.0, 0.0);
    s.gate.closeDb = linMap(p[kParamGateClose], -60.0, 0.0);
    s.gate.attackMs = logMap(p[kParamGateAttack], 0.1, 100.0);
    s.gate.releaseMs = logMap(p[kParamGateRelease], 10.0, 2000.0);
    s.gate.scHp = on(p[kParamGateScHp]);
    s.gate.scLp = on(p[kParamGateScLp]);
    s.gate.scHpHz = logMap(p[kParamGateHpFreq], 20.0, 2000.0);
    s.gate.scLpHz = logMap(p[kParamGateLpFreq], 1000.0, 20000.0);
    s.gate.listen = on(p[kParamGateListen]);
    s.gate.link = on(p[kParamGateLink]);
    s.ins.enable = on(p[kParamInsEnable]);
    s.ins.mode = listIndex(p[kParamInsMode], kNumModes);
    s.ins.mixPct = linMap(p[kParamInsMix], 0.0, 100.0);
    s.ins.dryWet = on(p[kParamInsDryWet]);
    s.ins.scExt = on(p[kParamInsScExt]);
    s.ins.listen = on(p[kParamInsListen]);
    s.inputGain = faderGainFromNorm(p[kParamInput]);
    s.outputGain = faderGainFromNorm(p[kParamOutput]);
    s.widthPct = linMap(p[kParamWidth], 0.0, 200.0);
    s.monitor = listIndex(p[kParamMonitor], kNumMonitors);
    s.limiter = on(p[kParamLimiter]);
    s.polarity = on(p[kParamPolarity]);
    s.vuSource = listIndex(p[kParamVuSource], 3);
    s.vuCalDb = linMap(p[kParamVuCal], -24.0, 24.0);
    s.order = orderFromIndex(listIndex(p[kParamOrder], kNumOrders));
    s.keyExternal = on(p[kParamKeySource]);
    s.keyChannel = listIndex(p[kParamKeyChannel], kNumKeyChannels);
    s.keyHp = on(p[kParamKeyHp]);
    s.keyLp = on(p[kParamKeyLp]);
    s.bypass = on(p[kParamBypass]);
    return s;
}

inline Snapshot snapshotFromSettings(const Settings& s) {
    Snapshot p{};
    const auto b = [](bool v) { return v ? 1.0 : 0.0; };
    p[kParamPreEnable] = b(s.pre.enable);
    p[kParamPreMode] = listNorm(s.pre.mode, kNumModes);
    p[kParamSatAmount] = linNorm(s.pre.satPct, 0.0, 100.0);
    p[kParamSatType] = listNorm(s.pre.satType, kNumSatTypes);
    p[kParamPreHp] = normFromPreHp(s.pre.hpHz);
    p[kParamPreLp] = normFromPreLp(s.pre.lpHz);
    p[kParamPreSlope] = listNorm(s.pre.slope, 4);
    p[kParamPreReso] = logNorm(s.pre.reso, 0.1, 2.0);
    p[kParamPreBump] = listNorm(s.pre.bump, 3);
    p[kParamEqEnable] = b(s.eq.enable);
    p[kParamEqMode] = listNorm(s.eq.mode, kNumModes);
    for (std::size_t i = 0; i < 4; ++i) {
        const std::uint32_t base = kParamLowFreq + static_cast<std::uint32_t>(i) * 4;
        p[base] = logNorm(s.eq.band[i].hz, kEqLo[i], kEqHi[i]);
        p[base + 1] = linNorm(s.eq.band[i].db, -18.0, 18.0);
        p[base + 2] = normFromQ(s.eq.band[i].q);
        p[base + 3] = listNorm(s.eq.band[i].type, (i == 1 || i == 2) ? 3 : 2);
    }
    p[kParamDualEnable] = b(s.dual.enable);
    p[kParamDualMode] = listNorm(s.dual.mode, kNumModes);
    for (std::size_t i = 0; i < 2; ++i) {
        const std::uint32_t base = kParamB1Type + static_cast<std::uint32_t>(i) * 5;
        p[base] = listNorm(s.dual.band[i].type, 3);
        p[base + 1] = i == 0 ? logNorm(s.dual.band[i].hz, 20.0, 5000.0) : logNorm(s.dual.band[i].hz, 500.0, 20000.0);
        p[base + 2] = linNorm(s.dual.band[i].threshDb, -60.0, 0.0);
        p[base + 3] = b(s.dual.band[i].listen);
        p[base + 4] = linNorm(s.dual.band[i].outDb, -24.0, 24.0);
    }
    p[kParamCompEnable] = b(s.comp.enable);
    p[kParamCompMode] = listNorm(s.comp.mode, kNumModes);
    p[kParamCompChar] = listNorm(s.comp.character, 4);
    p[kParamCompThresh] = linNorm(s.comp.threshDb, -60.0, 0.0);
    p[kParamCompRatio] = logNorm(s.comp.ratio, 1.0, 20.0);
    p[kParamCompAttack] = logNorm(s.comp.attackMs, 0.1, 200.0);
    p[kParamCompRelease] = logNorm(s.comp.releaseMs, 5.0, 2000.0);
    p[kParamCompMix] = linNorm(s.comp.mixPct, 0.0, 100.0);
    p[kParamCompOut] = linNorm(s.comp.outDb, -24.0, 24.0);
    p[kParamCompScType] = listNorm(s.comp.scType, 3);
    p[kParamCompScFreq] = logNorm(s.comp.scHz, 20.0, 1000.0);
    p[kParamCompScQ] = normFromQ(s.comp.scQ);
    p[kParamCompListen] = b(s.comp.listen);
    p[kParamGateEnable] = b(s.gate.enable);
    p[kParamGateMode] = listNorm(s.gate.mode, kNumModes);
    p[kParamGateExpand] = b(s.gate.expand);
    p[kParamGateThresh] = linNorm(s.gate.threshDb, -60.0, 0.0);
    p[kParamGateFloor] = linNorm(s.gate.floorDb, -60.0, 0.0);
    p[kParamGateClose] = linNorm(s.gate.closeDb, -60.0, 0.0);
    p[kParamGateAttack] = logNorm(s.gate.attackMs, 0.1, 100.0);
    p[kParamGateRelease] = logNorm(s.gate.releaseMs, 10.0, 2000.0);
    p[kParamGateScHp] = b(s.gate.scHp);
    p[kParamGateScLp] = b(s.gate.scLp);
    p[kParamGateHpFreq] = logNorm(s.gate.scHpHz, 20.0, 2000.0);
    p[kParamGateLpFreq] = logNorm(s.gate.scLpHz, 1000.0, 20000.0);
    p[kParamGateListen] = b(s.gate.listen);
    p[kParamGateLink] = b(s.gate.link);
    p[kParamInsEnable] = b(s.ins.enable);
    p[kParamInsMode] = listNorm(s.ins.mode, kNumModes);
    p[kParamInsMix] = linNorm(s.ins.mixPct, 0.0, 100.0);
    p[kParamInsDryWet] = b(s.ins.dryWet);
    p[kParamInsScExt] = b(s.ins.scExt);
    p[kParamInsListen] = b(s.ins.listen);
    p[kParamInput] = normFromFaderDb(20.0 * std::log10(std::max(s.inputGain, 1e-9)));
    p[kParamOutput] = normFromFaderDb(20.0 * std::log10(std::max(s.outputGain, 1e-9)));
    p[kParamWidth] = linNorm(s.widthPct, 0.0, 200.0);
    p[kParamMonitor] = listNorm(s.monitor, kNumMonitors);
    p[kParamLimiter] = b(s.limiter);
    p[kParamPolarity] = b(s.polarity);
    p[kParamVuSource] = listNorm(s.vuSource, 3);
    p[kParamVuCal] = linNorm(s.vuCalDb, -24.0, 24.0);
    p[kParamOrder] = listNorm(indexFromOrder(s.order), kNumOrders);
    p[kParamKeySource] = b(s.keyExternal);
    p[kParamKeyChannel] = listNorm(s.keyChannel, kNumKeyChannels);
    p[kParamKeyHp] = b(s.keyHp);
    p[kParamKeyLp] = b(s.keyLp);
    return p;
}

// ------------------------------------------------------------------------------------------------ factory presets
// Each preset is Studio Clean (the faceplate as painted, with the HP and LP off so 808s keep their weight) plus
// a few changes, written in real units.
inline Settings studioClean() { return Settings{}; }
// Neutral: Steve's rule - every dial starts at 0 unless it needs a set number to work. Amounts at 0 (SATURATION 0 %,
// EQ gains 0 dB, band and compressor THRESH 0 dB with RATIO 1:1, gate FLOOR 0 dB); frequencies, Q, times keep working
// values so a control does something the moment it is turned. This is the default load and the first preset.
inline Settings neutral() {
    Settings s;
    s.pre.satPct = 0.0;
    for (auto& b : s.eq.band) b.db = 0.0;
    for (auto& b : s.dual.band) b.threshDb = 0.0;
    s.comp.threshDb = 0.0;
    s.comp.ratio = 1.0;
    s.gate.floorDb = 0.0;
    return s;
}
struct FactoryPreset {
    const char* name;
    void (*tweak)(Settings&);
};
inline constexpr int kNumFactory = 11;
inline const std::array<FactoryPreset, kNumFactory> kFactory{{
    {"Neutral", [](Settings& s) { s = neutral(); }},
    {"808 Sub Control", [](Settings& s) {
         s.pre.satPct = 20.0;
         s.pre.satType = kSatEven;
         s.eq.band[0] = {55.0, 2.0, 0.8, 1};
         s.eq.band[1] = {250.0, -2.5, 1.0, 2};
         s.eq.band[2] = {2000.0, 0.0, 1.0, 2};
         s.eq.band[3] = {12000.0, 0.0, 0.7, 0};
         s.dual.band[0] = {kBandComp, 120.0, -18.0, false, 0.0};
         s.dual.band[1] = {kBandComp, 4000.0, -30.0, false, 0.0};
         s.comp.threshDb = -18.0;
         s.comp.ratio = 3.0;
         s.comp.attackMs = 30.0;
         s.comp.releaseMs = 200.0;
         s.comp.scType = kScHp;
         s.comp.scHz = 30.0;
         s.gate.floorDb = -12.0;
         s.gate.threshDb = -50.0;
         s.gate.closeDb = -56.0;
     }},
    {"Banjo Pop", [](Settings& s) {
         s.pre.hpHz = 100.0;
         s.pre.satPct = 25.0;
         s.eq.band[1] = {300.0, -2.0, 1.2, 2};
         s.eq.band[2] = {3000.0, 3.0, 1.4, 2};
         s.eq.band[3] = {10000.0, 2.0, 0.7, 0};
         s.comp.character = kCharFet;
         s.comp.threshDb = -20.0;
         s.comp.ratio = 4.0;
         s.comp.attackMs = 3.0;
         s.comp.releaseMs = 90.0;
         s.gate.threshDb = -50.0;
         s.gate.closeDb = -56.0;
         s.gate.floorDb = -20.0;
     }},
    {"Fiddle Silk", [](Settings& s) {
         s.pre.hpHz = 150.0;
         s.pre.satPct = 15.0;
         s.eq.band[1] = {500.0, -1.0, 1.0, 2};
         s.eq.band[2] = {1200.0, -2.0, 2.0, 2};
         s.eq.band[3] = {15000.0, 3.0, 0.7, 0};
         s.dual.band[1] = {kBandComp, 3500.0, -26.0, false, 0.0};
         s.comp.character = kCharOpt;
         s.comp.threshDb = -22.0;
         s.comp.ratio = 2.5;
         s.comp.attackMs = 20.0;
         s.comp.releaseMs = 150.0;
         s.gate.floorDb = -15.0;
     }},
    {"Harmonica Smooth", [](Settings& s) {
         s.pre.hpHz = 200.0;
         s.pre.lpHz = 9000.0;
         s.eq.band[2] = {2500.0, -4.0, 3.0, 2};
         s.eq.band[1] = {400.0, 1.5, 1.0, 2};
         s.dual.band[1] = {kBandComp, 2500.0, -30.0, false, 0.0};
         s.comp.character = kCharSoft;
         s.comp.threshDb = -24.0;
         s.comp.ratio = 4.0;
         s.gate.threshDb = -50.0;
         s.gate.closeDb = -56.0;
         s.gate.floorDb = -20.0;
     }},
    {"Slide Guitar Glide", [](Settings& s) {
         s.pre.hpHz = 100.0;
         s.pre.satPct = 30.0;
         s.pre.satType = kSatDense;
         s.eq.band[1] = {600.0, -1.5, 1.4, 2};
         s.eq.band[2] = {4000.0, 2.0, 1.2, 2};
         s.eq.band[3] = {12000.0, 3.0, 0.7, 0};
         s.comp.character = kCharOpt;
         s.comp.threshDb = -20.0;
         s.comp.ratio = 3.0;
         s.comp.releaseMs = 180.0;
         s.widthPct = 120.0;
         s.gate.floorDb = -10.0;
     }},
    {"Trap Hat Shine", [](Settings& s) {
         s.pre.hpHz = 300.0;
         s.pre.satPct = 10.0;
         s.eq.band[1] = {400.0, 0.0, 1.0, 2};
         s.eq.band[2] = {5000.0, 0.0, 1.0, 2};
         s.eq.band[3] = {14000.0, 3.0, 0.7, 0};
         s.dual.band[1] = {kBandLimit, 6000.0, -12.0, false, 0.0};
         s.comp.ratio = 1.0;
         s.gate.threshDb = -40.0;
         s.gate.closeDb = -46.0;
         s.gate.floorDb = -30.0;
         s.gate.attackMs = 0.5;
         s.gate.releaseMs = 60.0;
         s.widthPct = 120.0;
     }},
    {"Lead Vocal Forward", [](Settings& s) {
         s.pre.hpHz = 90.0;
         s.pre.satPct = 15.0;
         s.eq.band[1] = {250.0, -2.5, 1.2, 2};
         s.eq.band[2] = {3500.0, 2.5, 1.0, 2};
         s.eq.band[3] = {12000.0, 3.0, 0.7, 0};
         s.dual.band[0] = {kBandComp, 150.0, -30.0, false, 0.0};
         s.dual.band[1] = {kBandComp, 6500.0, -30.0, false, 0.0}; // de-ess
         s.comp.threshDb = -22.0;
         s.comp.ratio = 4.0;
         s.comp.attackMs = 8.0;
         s.comp.releaseMs = 120.0;
         s.gate.expand = true;
         s.gate.threshDb = -50.0;
         s.gate.floorDb = -12.0;
     }},
    {"Bagpipe Tame", [](Settings& s) {
         s.pre.hpHz = 150.0;
         s.pre.lpHz = 12000.0;
         s.eq.band[1] = {500.0, -1.5, 1.0, 2};
         s.eq.band[2] = {1800.0, -3.5, 2.5, 2};
         s.eq.band[3] = {12000.0, -1.0, 0.7, 0};
         s.dual.band[1] = {kBandComp, 2000.0, -28.0, false, 0.0};
         s.comp.character = kCharSoft;
         s.comp.threshDb = -20.0;
         s.comp.ratio = 2.0;
         s.gate.floorDb = -6.0;
     }},
    {"Mix Bus Glue", [](Settings& s) {
         s.pre.satPct = 15.0;
         s.eq.band[0] = {100.0, 0.0, 0.7, 0};
         s.eq.band[1] = {250.0, 0.0, 1.0, 2};
         s.eq.band[2] = {2000.0, 0.0, 1.0, 2};
         s.eq.band[3] = {12000.0, 1.0, 0.7, 0};
         s.dual.enable = false;
         s.comp.threshDb = -16.0;
         s.comp.ratio = 2.0;
         s.comp.attackMs = 30.0;
         s.comp.releaseMs = 300.0;
         s.comp.scHz = 60.0;
         s.gate.enable = false;
     }},
    {"Studio Clean", [](Settings&) {}}, // the faceplate as painted (was the default before 0.5.2)
}};
inline Settings factorySettings(int i) {
    Settings s = studioClean();
    kFactory[static_cast<std::size_t>(std::clamp(i, 0, kNumFactory - 1))].tweak(s);
    return s;
}
inline Snapshot factorySnapshot(int i) { return snapshotFromSettings(factorySettings(i)); }

inline std::array<double, kNumParams> defaultParams() {
    std::array<double, kNumParams> p{};
    const Snapshot s = factorySnapshot(0);
    for (int i = 0; i < kSnapshotParams; ++i) p[static_cast<std::size_t>(i)] = s[static_cast<std::size_t>(i)];
    p[kParamBypass] = 0.0;
    p[kParamFocus] = 0.0;
    p[kParamLinkMode] = 0.0;
    p[kParamGroup] = 0.0;
    p[kParamScopeAll] = 1.0;
    p[kParamScopeEq] = p[kParamScopeDyn] = p[kParamScopeGate] = p[kParamScopeComp] = p[kParamScopeInsert] = 0.0;
    p[kParamExcludeSc] = 0.0;
    p[kParamFocusAll] = 0.0;
    p[kParamPreset] = 0.0;
    return p;
}

// which parameters belong to each module (LINK SCOPE / FOCUS / COPY); module index or -1 = MASTER / global
inline int moduleOfParam(std::uint32_t id) {
    if (id <= kParamPreBump) return kModPre;
    if (id <= kParamHiType) return kModEq;
    if (id <= kParamB2Out) return kModDual;
    if (id <= kParamCompListen) return kModComp;
    if (id <= kParamGateLink) return kModGate;
    if (id <= kParamInsListen) return kModInsert;
    return -1;
}
// side-chain settings (EXCLUDE SIDECHAIN keeps these out of LINK and COPY)
inline bool isSideChainParam(std::uint32_t id) {
    return (id >= kParamCompScType && id <= kParamCompScQ) || (id >= kParamGateScHp && id <= kParamGateLpFreq) || id == kParamGateLink ||
           id == kParamInsScExt || (id >= kParamKeySource && id <= kParamKeyLp);
}

} // namespace hem::cmatrix
