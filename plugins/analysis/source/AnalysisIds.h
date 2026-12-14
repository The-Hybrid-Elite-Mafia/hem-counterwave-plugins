// HEM Analysis Meters - parameter ids, class ids, ranges, display weighting and the processor -> editor wire format.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "AnalysisCore.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace hem::analysis {

enum ParamId : Steinberg::Vst::ParamID {
    // ---- controls (default load: the output is the input, bit for bit, no latency; the panel only measures)
    kParamScale = 0,  // METER SCALE: VU / LUFS / PEAK / K-14 (needle + readout)
    kParamWindow,     // TIME WINDOW: SLOW 3 s / FAST 1 s / INTEGRATED (since RESET) / MOMENTARY 400 ms
    kParamWeighting,  // DNA WEIGHTING: A / C / FLAT / MUSICAL - how the spectra and the map are shown (display only)
    kParamTarget,     // BUDGET TARGET 0.5..3.0 dB: limit of the budget's tonal-balance (band) item (app Normal = 1.0 dB)
    kParamDisplay,    // DISPLAY MODE: MAP (time x frequency) / SPECTRUM (per band, average and maximum)
    kParamBypass,     // BYPASS: the input, bit for bit, nothing measured
    kParamMonitor,    // MONITOR (RESIDUAL ONLY): hear processed - original (needs the original on the side-chain)
    kParamBalance,    // REF TONE BALANCE 0..100 %: crossfade from the input (0) to the side-chain original (100 %)
};

inline constexpr int kNumParams = 8;
inline constexpr double kTargetMinDb = 0.5, kTargetMaxDb = 3.0;

inline int scaleFromNorm(double n) { return std::clamp(static_cast<int>(std::lround(std::clamp(n, 0.0, 1.0) * 3.0)), 0, 3); }
inline int windowFromNorm(double n) { return scaleFromNorm(n); }
inline int weightingFromNorm(double n) { return scaleFromNorm(n); }
inline double targetFromNorm(double n) { return kTargetMinDb + std::clamp(n, 0.0, 1.0) * (kTargetMaxDb - kTargetMinDb); }

inline constexpr double kDefaults[kNumParams] = {
    1.0 / 3.0, // LUFS
    0.0,       // SLOW (short-term 3 s)
    2.0 / 3.0, // FLAT
    0.2,       // 1.0 dB (app Normal)
    0.0,       // MAP
    0.0,       // bypass off
    0.0,       // monitor off
    0.0,       // balance 0 % (the input)
};

inline Settings settingsFromNorm(const double* p) {
    Settings s;
    s.refBalance = std::clamp(p[kParamBalance], 0.0, 1.0);
    s.monitor = p[kParamMonitor] > 0.5;
    return s;
}

// ---- DNA WEIGHTING (display only): dB added to a band at frequency hz.
//   A, C : IEC 61672 A- and C-weighting curves (0 dB at 1 kHz)
//   FLAT : 0 dB
//   MUSICAL: +3 dB per octave re 1 kHz (a pink-noise reference: a typical mix, which falls about 3 dB per octave, reads level)
enum class Weighting { A = 0, C, Flat, Musical };
inline double weightingDb(Weighting w, double hz) {
    const double f2 = hz * hz;
    switch (w) {
    case Weighting::A: {
        const double ra = (12194.0 * 12194.0 * f2 * f2) /
                          ((f2 + 20.6 * 20.6) * std::sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
        return 20.0 * std::log10(std::max(ra, 1e-12)) + 2.0;
    }
    case Weighting::C: {
        const double rc = (12194.0 * 12194.0 * f2) / ((f2 + 20.6 * 20.6) * (f2 + 12194.0 * 12194.0));
        return 20.0 * std::log10(std::max(rc, 1e-12)) + 0.062;
    }
    case Weighting::Flat: return 0.0;
    case Weighting::Musical: return 3.0 * std::log2(std::max(hz, 1.0) / 1000.0);
    }
    return 0.0;
}

// ---- BUDGET TARGET applied to the measured band change; the other items keep the app's Normal limits.
// Returns the worst spent share (1 = 100 % of the budget) and whether the band item is the worst.
inline double budgetSpent(const Snapshot& s, double targetDb, bool* bandWorst = nullptr) {
    const double band = s.bandDb / std::max(1e-9, targetDb);
    if (bandWorst) *bandWorst = band >= s.budgetOtherSpent;
    return std::max(band, s.budgetOtherSpent);
}

// ---- wire format (processor -> controller, IMessage binary attributes)
inline constexpr int kLiveFloats = 18;
inline void packLive(const Live& L, float* f) {
    const double v[10] = {L.peakDb, L.rmsDb, L.momentaryLufs, L.fastLufs, L.shortLufs, L.integratedLufs, L.crestDb, L.residualDb,
                          L.original ? 1.0 : 0.0, L.seconds};
    for (int i = 0; i < 10; ++i) f[i] = static_cast<float>(v[i]);
    for (int i = 0; i < 4; ++i) {
        f[10 + i] = static_cast<float>(L.rmsWinDb[static_cast<std::size_t>(i)]);
        f[14 + i] = static_cast<float>(L.peakWinDb[static_cast<std::size_t>(i)]);
    }
}
inline Live unpackLive(const float* f) {
    Live L;
    L.peakDb = f[0];
    L.rmsDb = f[1];
    L.momentaryLufs = f[2];
    L.fastLufs = f[3];
    L.shortLufs = f[4];
    L.integratedLufs = f[5];
    L.crestDb = f[6];
    L.residualDb = f[7];
    L.original = f[8] > 0.5f;
    L.seconds = f[9];
    for (int i = 0; i < 4; ++i) {
        L.rmsWinDb[static_cast<std::size_t>(i)] = f[10 + i];
        L.peakWinDb[static_cast<std::size_t>(i)] = f[14 + i];
    }
    return L;
}

inline constexpr int kSnapHeader = 24;
inline constexpr std::size_t kMaxMarks = 256; // click / clip markers sent per window (counts are always exact)
inline std::vector<float> packSnapshot(const Snapshot& s) {
    const std::size_t nc = std::min(s.clickSec.size(), kMaxMarks), nk = std::min(s.clipSec.size(), kMaxMarks);
    const auto B = static_cast<std::size_t>(std::max(0, s.bands));
    std::vector<float> f;
    f.reserve(kSnapHeader + B * (4 + static_cast<std::size_t>(s.mapCols)) + nc + nk);
    const double h[kSnapHeader] = {s.valid ? 1.0 : 0.0, static_cast<double>(s.count), s.windowSec, s.endSec, s.hasOriginal ? 1.0 : 0.0,
                                   static_cast<double>(s.mapCols), static_cast<double>(s.bands), static_cast<double>(s.clicks),
                                   static_cast<double>(s.clipRuns), static_cast<double>(s.clipSamples), s.dnaJudged ? 1.0 : 0.0,
                                   s.dnaPass ? 1.0 : 0.0, s.dnaWorstRatio, s.tempoBpm, s.voicedShare, s.rangeLu, s.stereoCorr,
                                   s.budgetJudged ? 1.0 : 0.0, s.budgetOtherSpent, s.bandDb, static_cast<double>(nc),
                                   static_cast<double>(nk), static_cast<double>(s.specOrig.size()), static_cast<double>(s.specResidual.size())};
    for (double v : h) f.push_back(static_cast<float>(v));
    const auto put = [&](const std::vector<float>& v, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) f.push_back(i < v.size() ? v[i] : -240.0f);
    };
    put(s.bandHz, B);
    put(s.mapDb, B * static_cast<std::size_t>(std::max(0, s.mapCols)));
    put(s.clickSec, nc);
    put(s.clipSec, nk);
    put(s.specMain, B);
    put(s.specOrig, s.specOrig.size());
    put(s.specResidual, s.specResidual.size());
    return f;
}
inline bool unpackSnapshot(const float* f, std::size_t n, Snapshot& s) {
    if (n < static_cast<std::size_t>(kSnapHeader)) return false;
    s = Snapshot{};
    s.valid = f[0] > 0.5f;
    s.count = static_cast<int>(f[1]);
    s.windowSec = f[2];
    s.endSec = f[3];
    s.hasOriginal = f[4] > 0.5f;
    s.mapCols = static_cast<int>(f[5]);
    s.bands = static_cast<int>(f[6]);
    s.clicks = static_cast<std::size_t>(f[7]);
    s.clipRuns = static_cast<std::size_t>(f[8]);
    s.clipSamples = static_cast<std::size_t>(f[9]);
    s.dnaJudged = f[10] > 0.5f;
    s.dnaPass = f[11] > 0.5f;
    s.dnaWorstRatio = f[12];
    s.tempoBpm = f[13];
    s.voicedShare = f[14];
    s.rangeLu = f[15];
    s.stereoCorr = f[16];
    s.budgetJudged = f[17] > 0.5f;
    s.budgetOtherSpent = f[18];
    s.bandDb = f[19];
    const auto nc = static_cast<std::size_t>(f[20]), nk = static_cast<std::size_t>(f[21]);
    const auto no = static_cast<std::size_t>(f[22]), nr = static_cast<std::size_t>(f[23]);
    if (s.bands < 0 || s.mapCols < 0) return false;
    const auto B = static_cast<std::size_t>(s.bands), M = B * static_cast<std::size_t>(s.mapCols);
    if (n != static_cast<std::size_t>(kSnapHeader) + B + M + nc + nk + B + no + nr) return false;
    std::size_t p = kSnapHeader;
    const auto take = [&](std::vector<float>& v, std::size_t k) {
        v.assign(f + p, f + p + k);
        p += k;
    };
    take(s.bandHz, B);
    take(s.mapDb, M);
    take(s.clickSec, nc);
    take(s.clipSec, nk);
    take(s.specMain, B);
    take(s.specOrig, no);
    take(s.specResidual, nr);
    return true;
}

inline constexpr const char* kMsgDisplayRequest = "HEMAnalysisDispReq"; // attribute "snap" (int): 1 = also send the snapshot
inline constexpr const char* kMsgDisplay = "HEMAnalysisDisp";           // "live" floats, optional "snap" floats + strings
inline constexpr const char* kMsgReset = "HEMAnalysisReset";            // RESET MAX / HOLD

static const Steinberg::FUID kProcessorUID(0x48454D31, 0x4357414E, 0x4C5A5231, 0x50524F43); // "HEM1" "CWAN" "LZR1" "PROC"
static const Steinberg::FUID kControllerUID(0x48454D31, 0x4357414E, 0x4C5A5231, 0x43545231);

} // namespace hem::analysis
