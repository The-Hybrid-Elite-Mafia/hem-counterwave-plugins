// HEM ConsoleCore - parameter ids, value laws, factory presets and the host-value -> engine mapping.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
// Plain C++ (no VST3 headers) so the engine tests use the very same defaults and value laws as the plugin.
#pragma once

#include "ConsoleCoreEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hem::ccore {

enum ParamId : std::uint32_t {
    // INPUT
    kParamLineGain = 0, kParamDrive, kParamThd, kParamPad, kParamPolarity, kParamHp, kParamLp, kParamFilterSplit,
    // DYNAMICS
    kParamCompThresh, kParamCompRatio, kParamCompFast, kParamCompRelease,
    kParamGateMode, kParamGateThresh, kParamGateRange, kParamGateFast, kParamGateRelease,
    kParamDynEnable, kParamExtSc,
    // FOUR-BAND EQ
    kParamLfFreq, kParamLfGain, kParamLfBell,
    kParamHmfFreq, kParamHmfGain, kParamHmfQ,
    kParamLmfFreq, kParamLmfGain, kParamLmfQ,
    kParamHfFreq, kParamHfGain, kParamHfBell,
    kParamEqChar, kParamEqSolo, kParamEqEnable, kParamEqToSc,
    // MASTER
    kParamOutput, kParamWidth, kParamReverse, kParamMaxWidth, kParamProtectLows, kParamVuSource, kParamFamily,
    // bottom row
    kParamOrder, kParamRouting,
    kParamBypass,      // MASTER BYPASS (host bypass)
    kParamClipReset,   // hidden: each change clears the clip lamp
    kParamPreset,      // hidden: preset number
    // ---- read-only values the processor reports
    kOutCompGr = 200,  // compressor gain reduction, dB / 24
    kOutGateGr,        // gate gain reduction, dB / 24
    kOutPeakL,         // output peak (fader meter), (dBFS + 60) / 60
    kOutPeakR,
    kOutVu,            // VU, (VU dB + 20) / 23 (-20 .. +3 VU)
    kOutClip,          // clip lamp held
};

inline constexpr int kNumParams = kParamPreset + 1;        // 47
inline constexpr int kSnapshotParams = kParamRouting + 1;  // presets, A/B and UNDO cover every sound control (0..43)
inline constexpr int kMaxPresets = 256;
inline constexpr double kMeterFloorDb = -60.0;
inline constexpr double kGrMeterDb = 24.0;

// ------------------------------------------------------------------------------------------------ value laws
inline double cl01(double n) { return std::clamp(n, 0.0, 1.0); }
inline double logMap(double n, double lo, double hi) { return lo * std::pow(hi / lo, cl01(n)); }
inline double logNorm(double v, double lo, double hi) { return cl01(std::log(std::clamp(v, lo, hi) / lo) / std::log(hi / lo)); }
inline double linMap(double n, double lo, double hi) { return lo + (hi - lo) * cl01(n); }
inline double linNorm(double v, double lo, double hi) { return cl01((v - lo) / (hi - lo)); }
inline int listIndex(double n, int count) { return static_cast<int>(std::lround(cl01(n) * (count - 1))); }
inline double listNorm(int i, int count) { return count > 1 ? static_cast<double>(std::clamp(i, 0, count - 1)) / (count - 1) : 0.0; }
inline bool on(double n) { return n > 0.5; }

// HP FREQ: fully left = OFF, then 20 Hz .. 1 kHz. LP FREQ: 1 .. 20 kHz, fully right = OFF.
inline constexpr double kOffEdge = 0.0005;
inline double hpFromNorm(double n) { return n <= kOffEdge ? 0.0 : logMap(n, 20.0, 1000.0); }
inline double normFromHp(double hz) { return hz <= 0.0 ? 0.0 : std::max(0.001, logNorm(hz, 20.0, 1000.0)); }
inline double lpFromNorm(double n) { return n >= 1.0 - kOffEdge ? 0.0 : logMap(n, 1000.0, 20000.0); }
inline double normFromLp(double hz) { return hz <= 0.0 ? 1.0 : std::min(0.999, logNorm(hz, 1000.0, 20000.0)); }
// RATIO: the knob sweeps the compression slope 1 - 1/ratio (1:1 at the left, 2:1 half way, inf:1 at the right)
inline double ratioFromNorm(double n) { return n >= 0.9995 ? 1e9 : 1.0 / (1.0 - cl01(n)); }
inline double normFromRatio(double r) { return r >= 1e8 ? 1.0 : cl01(1.0 - 1.0 / std::max(r, 1.0)); }
inline double releaseFromNorm(double n) { return logMap(n, 10.0, 2000.0); }
inline double normFromRelease(double ms) { return logNorm(ms, 10.0, 2000.0); }
inline double eqDbFromNorm(double n) { return linMap(n, -18.0, 18.0); }
inline double normFromEqDb(double db) { return linNorm(db, -18.0, 18.0); }
inline double qFromNorm(double n) { return logMap(n, 0.3, 10.0); }
inline double normFromQ(double q) { return logNorm(q, 0.3, 10.0); }

// OUTPUT fader: the marks +18 +12 +6 0 -6 -12 -18 -24 -36 sit evenly from the top of the travel down (the mockup's
// uneven spacing is fixed); under -36 the fader fades to silence at the bottom. normalized = fader position.
inline constexpr std::array<double, 9> kFaderMarksDb{18.0, 12.0, 6.0, 0.0, -6.0, -12.0, -18.0, -24.0, -36.0};
inline constexpr int kFaderGaps = 8;
inline constexpr double kFaderMarkTop = 1.0, kFaderMarkBottom = 0.06; // = the faceplate script's MARK_BOTTOM_POS
inline double faderMarkPos(int k) { return kFaderMarkTop - (kFaderMarkTop - kFaderMarkBottom) * k / kFaderGaps; }
inline double faderDbFromNorm(double n) {
    n = cl01(n);
    if (n < kFaderMarkBottom) return n <= 0.0 ? -200.0 : -36.0 + 20.0 * std::log10(n / kFaderMarkBottom);
    for (int k = 0; k < kFaderGaps; ++k) {
        const double a = faderMarkPos(k), b = faderMarkPos(k + 1);
        if (n >= b)
            return kFaderMarksDb[static_cast<std::size_t>(k + 1)] +
                   (n - b) / (a - b) * (kFaderMarksDb[static_cast<std::size_t>(k)] - kFaderMarksDb[static_cast<std::size_t>(k + 1)]);
    }
    return -36.0;
}
inline double faderGainFromNorm(double n) {
    n = cl01(n);
    if (n <= 0.0) return 0.0;
    if (n < kFaderMarkBottom) return std::pow(10.0, -36.0 / 20.0) * (n / kFaderMarkBottom);
    return std::pow(10.0, faderDbFromNorm(n) / 20.0);
}
inline double normFromFaderDb(double db) {
    if (db <= -36.0) return kFaderMarkBottom;
    for (int k = 0; k < kFaderGaps; ++k) {
        const double hi = kFaderMarksDb[static_cast<std::size_t>(k)], lo = kFaderMarksDb[static_cast<std::size_t>(k + 1)];
        if (db >= lo) return faderMarkPos(k + 1) + (std::min(db, hi) - lo) / (hi - lo) * (faderMarkPos(k) - faderMarkPos(k + 1));
    }
    return kFaderMarkBottom;
}
// output meter beside the fader uses the same scale (dB -> fader position), clamped to the travel
inline double faderPosFromDb(double db) { return db <= -36.0 ? kFaderMarkBottom * std::pow(10.0, (db + 36.0) / 20.0) : normFromFaderDb(std::min(db, 18.0)); }

// SIGNAL ORDER: the 24 orders of FILTER (F), DYNAMICS (D), EQ (E), OUTPUT (O); 0 = F > D > E > O
inline constexpr int kNumOrders = 24;
inline std::array<int, kNumBlocks> orderFromIndex(int idx) {
    std::array<int, kNumBlocks> pool{kBlockFilter, kBlockDynamics, kBlockEq, kBlockOutput}, out{};
    idx = std::clamp(idx, 0, kNumOrders - 1);
    int n = kNumBlocks, fact = 6;
    for (int k = 0; k < kNumBlocks; ++k) {
        const int pick = idx / fact;
        idx %= fact;
        out[static_cast<std::size_t>(k)] = pool[static_cast<std::size_t>(pick)];
        for (int j = pick; j < n - 1; ++j) pool[static_cast<std::size_t>(j)] = pool[static_cast<std::size_t>(j + 1)];
        --n;
        fact = n > 1 ? fact / n : 1;
    }
    return out;
}
inline int indexFromOrder(const std::array<int, kNumBlocks>& o) {
    for (int i = 0; i < kNumOrders; ++i)
        if (orderFromIndex(i) == o) return i;
    return 0;
}
inline constexpr std::array<char, kNumBlocks> kBlockLetters{'F', 'D', 'E', 'O'};

inline double meterNorm(double db) { return cl01((db - kMeterFloorDb) / -kMeterFloorDb); }
inline double meterDb(double n) { return kMeterFloorDb * (1.0 - cl01(n)); }
inline double grNorm(double db) { return cl01(db / kGrMeterDb); }
inline double vuNorm(double vuDb) { return cl01((vuDb + 20.0) / 23.0); }
inline double vuDbFromNorm(double n) { return -20.0 + 23.0 * cl01(n); }
inline double presetFromNorm(double n) { return std::round(cl01(n) * (kMaxPresets - 1)); }
inline double normFromPreset(int i) { return static_cast<double>(std::clamp(i, 0, kMaxPresets - 1)) / (kMaxPresets - 1); }

using Snapshot = std::array<double, kSnapshotParams>;

// ------------------------------------------------------------------------------------------------ presets
// Every preset is written in real units here and turned into knob positions once.
struct PresetUnits {
    const char* name;
    double line, drive, thd;
    bool pad, pol;
    double hp, lp;             // 0 = OFF
    bool split;
    double cThr, cRatio;       // ratio >= 1e8 = inf
    bool cFast;
    double cRel;
    bool gExpand;
    double gThr, gRange;
    bool gFast;
    double gRel;
    bool dyn, ext;
    double lfHz, lfDb;
    bool lfBell;
    double hmfHz, hmfDb, hmfQ, lmfHz, lmfDb, lmfQ, hfHz, hfDb;
    bool hfBell, charB, solo, eq, eqToSc;
    double outDb, width;
    bool rev, mw;
    double protect;
    bool vuOut, ext2;          // ext2 = FAMILY EXTENDED
    int order, routing;
};

inline constexpr int kNumFactory = 11;
inline constexpr std::array<PresetUnits, kNumFactory> kFactory{{
    // name               line drive thd  pad    pol    hp     lp      split cThr  cRat  cFast cRel  gExp   gThr  gRng gFast gRel  dyn   ext    lfHz  lfDb lfBel  hmfHz  hmfDb hmfQ lmfHz lmfDb lmfQ hfHz    hfDb hfBel  chB    solo   eq    toSc   out  width rev    mw     prot  vuOut ext2   ord rt
    {"Neutral",           0.0, 35.0, 0.0, false, false, 0.0,   0.0,    true, 0.0, 1.0, true, 120.0, false, -36.0, 0.0, true, 250.0, true, false, 100.0, 0.0, false, 2000.0, 0.0, 1.0, 400.0, 0.0, 0.7, 12000.0, 0.0, false, false, false, true, false, 0.0, 100.0, false, false, 120.0, false, false, 0, kRouteIns},
    {"808 Keeper",        0.0, 35.0, 2.0, false, false, 0.0,   0.0,    true, -18.0, 3.0, false, 200.0, false, -60.0, 0.0, true, 250.0, true, false, 55.0, 3.0, true, 2500.0, 0.0, 1.0, 250.0, -2.0, 1.0, 10000.0, 1.0, false, false, false, true, false, 0.0, 100.0, false, false, 150.0, false, false, 0, kRouteIns},
    {"Banjo Bite",        0.0, 35.0, 1.5, false, false, 120.0, 0.0,    true, -20.0, 3.0, true, 90.0, false, -50.0, 12.0, true, 150.0, true, false, 150.0, -1.0, false, 3000.0, 3.0, 1.4, 300.0, -2.0, 1.0, 10000.0, 2.0, false, false, false, true, false, 0.0, 110.0, false, false, 150.0, false, false, 0, kRouteIns},
    {"Vocal Up Front",    0.0, 35.0, 1.0, false, false, 90.0,  0.0,    true, -22.0, 4.0, true, 120.0, true, -50.0, 12.0, true, 200.0, true, false, 100.0, 0.0, false, 3500.0, 2.5, 1.0, 250.0, -2.5, 1.2, 12000.0, 3.0, false, false, false, true, false, 0.0, 100.0, false, false, 120.0, false, false, 0, kRouteIns},
    {"Fiddle Air",        0.0, 35.0, 1.0, false, false, 150.0, 0.0,    true, -20.0, 2.5, false, 150.0, false, -55.0, 10.0, true, 250.0, true, false, 100.0, 0.0, false, 1200.0, -2.0, 2.0, 500.0, -1.0, 1.0, 15000.0, 3.0, false, true, false, true, false, 0.0, 110.0, false, false, 150.0, false, false, 0, kRouteIns},
    {"Harmonica Tame",    0.0, 35.0, 1.0, false, false, 200.0, 9000.0, true, -24.0, 4.0, true, 100.0, false, -50.0, 12.0, true, 200.0, true, false, 100.0, 0.0, false, 2500.0, -4.0, 3.0, 400.0, 1.5, 1.0, 12000.0, 0.0, false, false, false, true, false, 0.0, 100.0, false, false, 120.0, false, true, 0, kRouteIns},
    {"Slide Guitar Sheen",0.0, 35.0, 2.0, false, false, 100.0, 0.0,    true, -20.0, 3.0, false, 180.0, false, -55.0, 10.0, true, 250.0, true, false, 120.0, -1.0, false, 4000.0, 2.0, 1.2, 600.0, -1.5, 1.4, 12000.0, 3.0, false, true, false, true, false, 0.0, 120.0, false, false, 180.0, false, false, 0, kRouteIns},
    {"Trap Hats Crisp",   0.0, 35.0, 0.5, false, false, 300.0, 0.0,    true, -60.0, 1.0, true, 120.0, false, -40.0, 30.0, true, 60.0, true, false, 100.0, 0.0, false, 5000.0, 0.0, 1.0, 400.0, 0.0, 1.0, 14000.0, 3.0, false, false, false, true, false, 0.0, 120.0, false, false, 300.0, false, true, 0, kRouteIns},
    {"Bus Glue",          0.0, 35.0, 2.0, false, false, 0.0,   0.0,    true, -16.0, 2.0, false, 300.0, false, -60.0, 0.0, true, 250.0, true, false, 100.0, 0.0, false, 2000.0, 0.0, 1.0, 400.0, 0.0, 1.0, 12000.0, 0.0, false, false, false, true, false, 0.0, 100.0, false, false, 120.0, false, false, 0, kRoutePost},
    {"Analog Warmth",     0.0, 45.0, 4.0, false, false, 0.0,   0.0,    true, -60.0, 1.0, false, 200.0, false, -60.0, 0.0, true, 250.0, true, false, 80.0, 2.0, false, 2000.0, 0.0, 1.0, 400.0, 0.0, 1.0, 12000.0, 1.5, false, true, false, true, false, -1.0, 100.0, false, false, 120.0, false, false, 0, kRouteIns},
    {"Studio Clean",      0.0, 35.0, 1.5, false, false, 0.0,   0.0,    true, -24.0, 4.0, true, 120.0, false, -36.0, 24.0, true, 250.0, true, false, 100.0, 3.0, false, 2000.0, -1.5, 1.0, 400.0, 2.5, 0.7, 12000.0, 4.0, false, false, false, true, false, 0.0, 100.0, false, false, 120.0, false, false, 0, kRouteIns},  // the faceplate as painted (the default before 0.5.2)
}};

inline Snapshot snapshotFromUnits(const PresetUnits& u) {
    Snapshot s{};
    const auto b = [](bool v) { return v ? 1.0 : 0.0; };
    s[kParamLineGain] = linNorm(u.line, -20.0, 20.0);
    s[kParamDrive] = linNorm(u.drive, 0.0, 60.0);
    s[kParamThd] = linNorm(u.thd, 0.0, 10.0);
    s[kParamPad] = b(u.pad);
    s[kParamPolarity] = b(u.pol);
    s[kParamHp] = normFromHp(u.hp);
    s[kParamLp] = normFromLp(u.lp);
    s[kParamFilterSplit] = b(u.split);
    s[kParamCompThresh] = linNorm(u.cThr, -60.0, 0.0);
    s[kParamCompRatio] = normFromRatio(u.cRatio);
    s[kParamCompFast] = b(u.cFast);
    s[kParamCompRelease] = normFromRelease(u.cRel);
    s[kParamGateMode] = b(u.gExpand);
    s[kParamGateThresh] = linNorm(u.gThr, -60.0, 0.0);
    s[kParamGateRange] = linNorm(u.gRange, 0.0, 60.0);
    s[kParamGateFast] = b(u.gFast);
    s[kParamGateRelease] = normFromRelease(u.gRel);
    s[kParamDynEnable] = b(u.dyn);
    s[kParamExtSc] = b(u.ext);
    s[kParamLfFreq] = logNorm(u.lfHz, 20.0, 500.0);
    s[kParamLfGain] = normFromEqDb(u.lfDb);
    s[kParamLfBell] = b(u.lfBell);
    s[kParamHmfFreq] = logNorm(u.hmfHz, 500.0, 5000.0);
    s[kParamHmfGain] = normFromEqDb(u.hmfDb);
    s[kParamHmfQ] = normFromQ(u.hmfQ);
    s[kParamLmfFreq] = logNorm(u.lmfHz, 50.0, 1000.0);
    s[kParamLmfGain] = normFromEqDb(u.lmfDb);
    s[kParamLmfQ] = normFromQ(u.lmfQ);
    s[kParamHfFreq] = logNorm(u.hfHz, 5000.0, 20000.0);
    s[kParamHfGain] = normFromEqDb(u.hfDb);
    s[kParamHfBell] = b(u.hfBell);
    s[kParamEqChar] = b(u.charB);
    s[kParamEqSolo] = b(u.solo);
    s[kParamEqEnable] = b(u.eq);
    s[kParamEqToSc] = b(u.eqToSc);
    s[kParamOutput] = normFromFaderDb(u.outDb);
    s[kParamWidth] = linNorm(u.width, 0.0, 200.0);
    s[kParamReverse] = b(u.rev);
    s[kParamMaxWidth] = b(u.mw);
    s[kParamProtectLows] = logNorm(u.protect, 20.0, 500.0);
    s[kParamVuSource] = b(u.vuOut);
    s[kParamFamily] = b(u.ext2);
    s[kParamOrder] = listNorm(u.order, kNumOrders);
    s[kParamRouting] = listNorm(u.routing, 3);
    return s;
}
inline Snapshot factorySnapshot(int i) { return snapshotFromUnits(kFactory[static_cast<std::size_t>(std::clamp(i, 0, kNumFactory - 1))]); }

inline std::array<double, kNumParams> defaultParams() {
    std::array<double, kNumParams> p{};
    const Snapshot s = factorySnapshot(0);
    for (int i = 0; i < kSnapshotParams; ++i) p[static_cast<std::size_t>(i)] = s[static_cast<std::size_t>(i)];
    p[kParamBypass] = 0.0;
    p[kParamClipReset] = 0.0;
    p[kParamPreset] = 0.0;
    return p;
}

inline Settings settingsFromNorm(const double* p) {
    Settings s;
    s.lineGainDb = linMap(p[kParamLineGain], -20.0, 20.0);
    s.driveDb = linMap(p[kParamDrive], 0.0, 60.0);
    s.thdPct = linMap(p[kParamThd], 0.0, 10.0);
    s.pad = on(p[kParamPad]);
    s.polarity = on(p[kParamPolarity]);
    s.hpHz = hpFromNorm(p[kParamHp]);
    s.lpHz = lpFromNorm(p[kParamLp]);
    s.filterSplit = on(p[kParamFilterSplit]);
    s.compThreshDb = linMap(p[kParamCompThresh], -60.0, 0.0);
    s.compRatio = ratioFromNorm(p[kParamCompRatio]);
    s.compFast = on(p[kParamCompFast]);
    s.compReleaseMs = releaseFromNorm(p[kParamCompRelease]);
    s.gateExpand = on(p[kParamGateMode]);
    s.gateThreshDb = linMap(p[kParamGateThresh], -60.0, 0.0);
    s.gateRangeDb = linMap(p[kParamGateRange], 0.0, 60.0);
    s.gateFast = on(p[kParamGateFast]);
    s.gateReleaseMs = releaseFromNorm(p[kParamGateRelease]);
    s.dynEnable = on(p[kParamDynEnable]);
    s.extSc = on(p[kParamExtSc]);
    s.routing = listIndex(p[kParamRouting], 3);
    s.lfHz = logMap(p[kParamLfFreq], 20.0, 500.0);
    s.lfDb = eqDbFromNorm(p[kParamLfGain]);
    s.lfBell = on(p[kParamLfBell]);
    s.hmfHz = logMap(p[kParamHmfFreq], 500.0, 5000.0);
    s.hmfDb = eqDbFromNorm(p[kParamHmfGain]);
    s.hmfQ = qFromNorm(p[kParamHmfQ]);
    s.lmfHz = logMap(p[kParamLmfFreq], 50.0, 1000.0);
    s.lmfDb = eqDbFromNorm(p[kParamLmfGain]);
    s.lmfQ = qFromNorm(p[kParamLmfQ]);
    s.hfHz = logMap(p[kParamHfFreq], 5000.0, 20000.0);
    s.hfDb = eqDbFromNorm(p[kParamHfGain]);
    s.hfBell = on(p[kParamHfBell]);
    s.eqCharB = on(p[kParamEqChar]);
    s.eqSolo = on(p[kParamEqSolo]);
    s.eqEnable = on(p[kParamEqEnable]);
    s.eqToSc = on(p[kParamEqToSc]);
    s.outputGain = faderGainFromNorm(p[kParamOutput]);
    s.widthPct = linMap(p[kParamWidth], 0.0, 200.0);
    s.reverse = on(p[kParamReverse]);
    s.maxWidth = on(p[kParamMaxWidth]);
    s.protectLowsHz = logMap(p[kParamProtectLows], 20.0, 500.0);
    s.vuOut = on(p[kParamVuSource]);
    s.extended = on(p[kParamFamily]);
    s.order = orderFromIndex(listIndex(p[kParamOrder], kNumOrders));
    s.bypass = on(p[kParamBypass]);
    return s;
}

} // namespace hem::ccore
