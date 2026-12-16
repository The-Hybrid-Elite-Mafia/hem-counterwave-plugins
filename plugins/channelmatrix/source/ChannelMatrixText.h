// HEM ChannelMatrix - parameter names, list items and readout text (host automation lanes and the faceplate).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChannelMatrixParams.h"

#include <cstdio>
#include <string>
#include <vector>

namespace hem::cmatrix {

struct ParamText {
    const char* title;
    std::vector<const char*> items; // empty = continuous (readout from readoutText)
};

inline const std::vector<const char*>& modeItems() {
    static const std::vector<const char*> v{"Stereo", "Dual", "M/S"};
    return v;
}
inline const std::vector<const char*>& offOn() {
    static const std::vector<const char*> v{"Off", "On"};
    return v;
}

// title and list items of every parameter id below kNumParams
inline ParamText paramText(std::uint32_t id) {
    switch (id) {
    case kParamPreEnable: return {"Pre Enable", offOn()};
    case kParamPreMode: return {"Pre Mode", modeItems()};
    case kParamSatAmount: return {"Saturation", {}};
    case kParamSatType: return {"Saturation Type", {"Odd", "Even", "Dense", "Extreme"}};
    case kParamPreHp: return {"Pre HP", {}};
    case kParamPreLp: return {"Pre LP", {}};
    case kParamPreSlope: return {"Filter Slope", {"6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct"}};
    case kParamPreReso: return {"Filter Resonance", {}};
    case kParamPreBump: return {"Low Bump", {"Off", "+2 dB", "+4 dB"}};
    case kParamEqEnable: return {"EQ Enable", offOn()};
    case kParamEqMode: return {"EQ Mode", modeItems()};
    case kParamLowFreq: return {"Low Freq", {}};
    case kParamLowGain: return {"Low Gain", {}};
    case kParamLowQ: return {"Low Q", {}};
    case kParamLowType: return {"Low Type", {"Shelf", "Bell"}};
    case kParamLmFreq: return {"Low-Mid Freq", {}};
    case kParamLmGain: return {"Low-Mid Gain", {}};
    case kParamLmQ: return {"Low-Mid Q", {}};
    case kParamLmType: return {"Low-Mid Type", {"Wide", "Narrow", "Param"}};
    case kParamHmFreq: return {"High-Mid Freq", {}};
    case kParamHmGain: return {"High-Mid Gain", {}};
    case kParamHmQ: return {"High-Mid Q", {}};
    case kParamHmType: return {"High-Mid Type", {"Wide", "Narrow", "Param"}};
    case kParamHiFreq: return {"High Freq", {}};
    case kParamHiGain: return {"High Gain", {}};
    case kParamHiQ: return {"High Q", {}};
    case kParamHiType: return {"High Type", {"Shelf", "Bell"}};
    case kParamDualEnable: return {"Dual Dyn Enable", offOn()};
    case kParamDualMode: return {"Dual Dyn Mode", modeItems()};
    case kParamB1Type: return {"Band 1 Type", {"Comp", "Expand", "Limit"}};
    case kParamB1Freq: return {"Band 1 Freq", {}};
    case kParamB1Thresh: return {"Band 1 Threshold", {}};
    case kParamB1Listen: return {"Band 1 Listen", offOn()};
    case kParamB1Out: return {"Band 1 Out", {}};
    case kParamB2Type: return {"Band 2 Type", {"Comp", "Expand", "Limit"}};
    case kParamB2Freq: return {"Band 2 Freq", {}};
    case kParamB2Thresh: return {"Band 2 Threshold", {}};
    case kParamB2Listen: return {"Band 2 Listen", offOn()};
    case kParamB2Out: return {"Band 2 Out", {}};
    case kParamCompEnable: return {"Comp Enable", offOn()};
    case kParamCompMode: return {"Comp Mode", modeItems()};
    case kParamCompChar: return {"Comp Character", {"VCA", "FET", "OPT", "Soft"}};
    case kParamCompThresh: return {"Comp Threshold", {}};
    case kParamCompRatio: return {"Comp Ratio", {}};
    case kParamCompAttack: return {"Comp Attack", {}};
    case kParamCompRelease: return {"Comp Release", {}};
    case kParamCompMix: return {"Comp Mix", {}};
    case kParamCompOut: return {"Comp Output", {}};
    case kParamCompScType: return {"Comp SC Filter", {"Low Shelf", "Bell", "HP"}};
    case kParamCompScFreq: return {"Comp SC Freq", {}};
    case kParamCompScQ: return {"Comp SC Q", {}};
    case kParamCompListen: return {"Comp SC Listen", offOn()};
    case kParamGateEnable: return {"Gate Enable", offOn()};
    case kParamGateMode: return {"Gate Mode", modeItems()};
    case kParamGateExpand: return {"Gate / Expand", {"Gate", "Expand"}};
    case kParamGateThresh: return {"Gate Threshold", {}};
    case kParamGateFloor: return {"Gate Floor", {}};
    case kParamGateClose: return {"Gate Close", {}};
    case kParamGateAttack: return {"Gate Attack", {}};
    case kParamGateRelease: return {"Gate Release", {}};
    case kParamGateScHp: return {"Gate SC HP", offOn()};
    case kParamGateScLp: return {"Gate SC LP", offOn()};
    case kParamGateHpFreq: return {"Gate SC HP Freq", {}};
    case kParamGateLpFreq: return {"Gate SC LP Freq", {}};
    case kParamGateListen: return {"Gate SC Listen", offOn()};
    case kParamGateLink: return {"Gate SC Link", offOn()};
    case kParamInsEnable: return {"Insert Enable", offOn()};
    case kParamInsMode: return {"Insert Mode", modeItems()};
    case kParamInsMix: return {"Insert Mix", {}};
    case kParamInsDryWet: return {"Insert Dry/Wet", offOn()};
    case kParamInsScExt: return {"Insert Side-chain", {"Main", "Ext"}};
    case kParamInsListen: return {"Insert Listen", offOn()};
    case kParamInput: return {"Input", {}};
    case kParamOutput: return {"Output", {}};
    case kParamWidth: return {"Width", {}};
    case kParamMonitor: return {"Monitor", {"Stereo", "Mono", "Left", "Right", "Mid", "Side"}};
    case kParamLimiter: return {"Limiter", offOn()};
    case kParamPolarity: return {"Polarity", {"Normal", "Inverted"}};
    case kParamVuSource: return {"VU Source", {"In", "Out", "GR"}};
    case kParamVuCal: return {"VU Cal", {}};
    case kParamOrder: return {"Module Order", {}};
    case kParamKeySource: return {"Key Source", {"Internal", "External"}};
    case kParamKeyChannel: return {"Key Channel", {"L+R", "L", "R", "Mid", "Side"}};
    case kParamKeyHp: return {"Key HP 100 Hz", offOn()};
    case kParamKeyLp: return {"Key LP 8 kHz", offOn()};
    case kParamBypass: return {"Master Bypass", offOn()};
    case kParamFocus: return {"Expanded Module", {"PRE", "EQ", "DUAL DYN", "COMP", "GATE", "INSERT"}};
    case kParamLinkMode: return {"Channel Link", {"Off", "Link"}};
    case kParamGroup: return {"Link Group", {"A", "B", "C", "D"}};
    case kParamScopeAll: return {"Link Scope All", offOn()};
    case kParamScopeEq: return {"Link Scope EQ", offOn()};
    case kParamScopeDyn: return {"Link Scope Dual Dyn", offOn()};
    case kParamScopeGate: return {"Link Scope Gate", offOn()};
    case kParamScopeComp: return {"Link Scope Comp", offOn()};
    case kParamScopeInsert: return {"Link Scope Insert", offOn()};
    case kParamExcludeSc: return {"Link Exclude Side-chain", offOn()};
    case kParamFocusAll: return {"Link Focus", {"Current", "All"}};
    case kParamPreset: return {"Preset", {}};
    default: return {"", {}};
    }
}

inline std::string fmtHz(double hz) {
    char b[32];
    if (hz >= 1000.0) std::snprintf(b, sizeof b, hz >= 10000.0 ? "%.1f kHz" : "%.2f kHz", hz / 1000.0);
    else std::snprintf(b, sizeof b, "%.0f Hz", hz);
    return b;
}
inline std::string fmtDb(double db, bool sign = true) {
    char b[32];
    if (std::abs(db) < 0.05) db = 0.0;
    std::snprintf(b, sizeof b, sign ? "%+.1f dB" : "%.1f dB", db);
    return b;
}
inline std::string fmtMs(double ms) {
    char b[32];
    if (ms >= 1000.0) std::snprintf(b, sizeof b, "%.2f s", ms / 1000.0);
    else std::snprintf(b, sizeof b, ms < 10.0 ? "%.1f ms" : "%.0f ms", ms);
    return b;
}
inline std::string fmtPct(double pct) {
    char b[32];
    std::snprintf(b, sizeof b, "%.0f%%", pct);
    return b;
}
inline std::string fmtNum(const char* f, double v) {
    char b[48];
    std::snprintf(b, sizeof b, f, v);
    return b;
}
inline std::string orderText(int idx) {
    const auto o = orderFromIndex(idx);
    std::string t;
    for (int k = 0; k < kNumModules; ++k) {
        if (k) t += " > ";
        t += kModuleShort[static_cast<std::size_t>(o[static_cast<std::size_t>(k)])];
    }
    return t;
}

// what a control shows / the host's automation lane says for a normalized value
inline std::string readoutText(std::uint32_t id, double n) {
    n = cl01(n);
    if (id < static_cast<std::uint32_t>(kNumParams)) {
        const ParamText pt = paramText(id);
        if (!pt.items.empty()) return pt.items[static_cast<std::size_t>(listIndex(n, static_cast<int>(pt.items.size())))];
    }
    switch (id) {
    case kParamSatAmount: case kParamCompMix: case kParamInsMix: return fmtPct(n * 100.0);
    case kParamPreHp: { const double hz = preHpFromNorm(n); return hz <= 0.0 ? "OFF" : fmtHz(hz); }
    case kParamPreLp: { const double hz = preLpFromNorm(n); return hz <= 0.0 ? "OFF" : fmtHz(hz); }
    case kParamPreReso: return fmtNum("%.2f", logMap(n, 0.1, 2.0));
    case kParamLowFreq: return fmtHz(logMap(n, kEqLo[0], kEqHi[0]));
    case kParamLmFreq: return fmtHz(logMap(n, kEqLo[1], kEqHi[1]));
    case kParamHmFreq: return fmtHz(logMap(n, kEqLo[2], kEqHi[2]));
    case kParamHiFreq: return fmtHz(logMap(n, kEqLo[3], kEqHi[3]));
    case kParamLowGain: case kParamLmGain: case kParamHmGain: case kParamHiGain: return fmtDb(linMap(n, -18.0, 18.0));
    case kParamLowQ: case kParamLmQ: case kParamHmQ: case kParamHiQ: case kParamCompScQ: return fmtNum("Q %.2f", qFromNorm(n));
    case kParamB1Freq: return fmtHz(logMap(n, 20.0, 5000.0));
    case kParamB2Freq: return fmtHz(logMap(n, 500.0, 20000.0));
    case kParamB1Thresh: case kParamB2Thresh: case kParamCompThresh: case kParamGateThresh: case kParamGateFloor: case kParamGateClose:
        return fmtDb(linMap(n, -60.0, 0.0), false);
    case kParamB1Out: case kParamB2Out: case kParamCompOut: case kParamVuCal: return fmtDb(linMap(n, -24.0, 24.0));
    case kParamCompRatio: return fmtNum("%.1f:1", logMap(n, 1.0, 20.0));
    case kParamCompAttack: return fmtMs(logMap(n, 0.1, 200.0));
    case kParamCompRelease: return fmtMs(logMap(n, 5.0, 2000.0));
    case kParamCompScFreq: return fmtHz(logMap(n, 20.0, 1000.0));
    case kParamGateAttack: return fmtMs(logMap(n, 0.1, 100.0));
    case kParamGateRelease: return fmtMs(logMap(n, 10.0, 2000.0));
    case kParamGateHpFreq: return fmtHz(logMap(n, 20.0, 2000.0));
    case kParamGateLpFreq: return fmtHz(logMap(n, 1000.0, 20000.0));
    case kParamInput: case kParamOutput: { const double db = faderDbFromNorm(n); return db <= -120.0 ? "-inf dB" : fmtDb(db); }
    case kParamWidth: return fmtPct(linMap(n, 0.0, 200.0));
    case kParamOrder: return orderText(listIndex(n, kNumOrders));
    case kParamPreset: return fmtNum("%.0f", presetFromNorm(n) + 1.0);
    default: return fmtNum("%.2f", n);
    }
}

} // namespace hem::cmatrix
