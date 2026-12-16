// HEM DepthMatrix - parameter ids, ranges, factory presets and the host-value -> engine mapping.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
// Plain C++ (no VST3 headers) so the engine tests use the very same defaults and value laws as the plugin.
#pragma once

#include "DepthMatrixCore.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace hem::dmatrix {

// per-delay parameter offsets (delay d uses ids d * kDelayStride + offset)
enum DelayParam { kDTime1 = 0, kDTime2, kDSync, kDDiv1, kDDiv2, kDFeedback, kDOffset, kDModDepth, kDModRate, kDelayStride };
// per-reverb offsets (reverb r uses kParamReverb0 + r * kReverbStride + offset)
enum ReverbParam { kRPredelay = 0, kRRt, kRRtLow, kRRtHigh, kRSize, kReverbStride };
// per-strip offsets (strip s uses kParamStrip0 + s * kStripStride + offset)
enum StripParam { kSFader = 0, kSHp, kSLp, kSEn, kSSolo, kSMute, kStripStride };

enum ParamId : std::uint32_t {
    kParamDelay0 = 0,                                  // 4 delays x 9 (ids 0..35)
    kParamTrigEnable = kDelays * kDelayStride,         // 36 TRIGGER ECHO ENABLE
    kParamTrigAuto,                                    // 37 TRIGGER: AUTO (1) / MANUAL (0)
    kParamTrigManual,                                  // 38 MANUAL held: echo input open (dub throw)
    kParamVso,                                         // 39 SLAPBACK tape speed 7.5 / 15 / 30 IPS
    kParamEnsWidth,                                    // 40 ENSEMBLE NARROW .. WIDE
    kParamReverb0,                                     // 41 4 reverbs x 5 (ids 41..60)
    kParamMatrix0 = kParamReverb0 + kReverbs * kReverbStride, // 61 routing matrix [delay][plate, room, hall, huge, output]
    kParamStrip0 = kParamMatrix0 + kDelays * kSends,   // 81 8 strips x 6 (ids 81..128)
    kParamInput = kParamStrip0 + kStrips * kStripStride, // 129 INPUT -24..+24 dB
    kParamOutput,                                      // 130 OUTPUT -24..+24 dB
    kParamWet,                                         // 131 WET / DRY 0..100 %
    kParamLockMix,                                     // 132 LOCK MIX: presets and A/B keep the WET / DRY
    kParamBypass,                                      // 133 MASTER BYPASS (host bypass)
    kParamDelayTab,                                    // 134 which delay the DELAY EDITOR shows (saved with the project)
    kParamReverbTab,                                   // 135 which reverb the REVERB EDITOR shows
    kParamPreset,                                      // 136 preset number (hidden)
    // ---- read-only values the processor reports
    kOutInPeakL = 200,                                 // INPUT meter, (dBFS + 60) / 60
    kOutInPeakR,
    kOutOutPeakL,                                      // OUTPUT meter
    kOutOutPeakR,
    kOutTrigger,                                       // trigger echo input open
};

inline constexpr int kNumParams = kParamPreset + 1;   // 137
inline constexpr int kSnapshotParams = kParamWet + 1; // presets, A/B and UNDO cover every sound control (0..131)
inline constexpr int kMaxPresets = 256;
inline constexpr double kMeterFloorDb = -60.0;

inline constexpr std::uint32_t delayId(int d, DelayParam p) { return static_cast<std::uint32_t>(kParamDelay0 + d * kDelayStride + p); }
inline constexpr std::uint32_t reverbId(int r, ReverbParam p) { return static_cast<std::uint32_t>(kParamReverb0 + r * kReverbStride + p); }
inline constexpr std::uint32_t matrixId(int d, int c) { return static_cast<std::uint32_t>(kParamMatrix0 + d * kSends + c); }
inline constexpr std::uint32_t stripId(int s, StripParam p) { return static_cast<std::uint32_t>(kParamStrip0 + s * kStripStride + p); }

// ------------------------------------------------------------------------------------------------ value laws
inline double cl01(double n) { return std::clamp(n, 0.0, 1.0); }
inline double logMap(double n, double lo, double hi) { return lo * std::pow(hi / lo, cl01(n)); }
inline double logNorm(double v, double lo, double hi) { return cl01(std::log(std::clamp(v, lo, hi) / lo) / std::log(hi / lo)); }
inline double linMap(double n, double lo, double hi) { return lo + (hi - lo) * cl01(n); }
inline double linNorm(double v, double lo, double hi) { return cl01((v - lo) / (hi - lo)); }
inline int listIndex(double n, int count) { return static_cast<int>(std::lround(cl01(n) * (count - 1))); }
inline double listNorm(int i, int count) { return count > 1 ? static_cast<double>(std::clamp(i, 0, count - 1)) / (count - 1) : 0.0; }

inline constexpr double kRtMin = 0.1, kRtMax = 20.0;     // the faceplate's printed 0.1 .. 20 s
inline constexpr double kSizeMin = 0.5, kSizeMax = 2.0;  // SIZE 50 .. 200 %
inline constexpr double kSendMinDb = -48.0, kSendMaxDb = 6.0;

// routing matrix knob: fully left = OFF, then -48 .. +6 dB
inline double sendDbFromNorm(double n) { return n <= 0.0005 ? -200.0 : linMap(n, kSendMinDb, kSendMaxDb); }
inline double sendGainFromNorm(double n) { return n <= 0.0005 ? 0.0 : std::pow(10.0, sendDbFromNorm(n) / 20.0); }
inline double normFromSendDb(double db) { return db <= -100.0 ? 0.0 : std::max(0.001, linNorm(db, kSendMinDb, kSendMaxDb)); }

// strip fader: the printed marks +12 +6 0 -6 -12 -24 -36 -48 sit evenly from the top of the travel down; under -48
// the fader fades to silence at the bottom. normalized = fader position (0 = bottom).
inline constexpr std::array<double, 8> kFaderMarksDb{12.0, 6.0, 0.0, -6.0, -12.0, -24.0, -36.0, -48.0};
inline constexpr double kFaderMarkTop = 1.0, kFaderMarkBottom = 0.07; // positions of +12 and -48
inline double faderMarkPos(int k) { return kFaderMarkTop - (kFaderMarkTop - kFaderMarkBottom) * k / 7.0; }
inline double faderDbFromNorm(double n) {
    n = cl01(n);
    if (n < kFaderMarkBottom) return n <= 0.0 ? -200.0 : -48.0 + 20.0 * std::log10(n / kFaderMarkBottom);
    for (int k = 0; k < 7; ++k) {
        const double a = faderMarkPos(k), b = faderMarkPos(k + 1);
        if (n >= b) return kFaderMarksDb[static_cast<std::size_t>(k + 1)] + (n - b) / (a - b) * (kFaderMarksDb[static_cast<std::size_t>(k)] - kFaderMarksDb[static_cast<std::size_t>(k + 1)]);
    }
    return -48.0;
}
inline double faderGainFromNorm(double n) {
    n = cl01(n);
    if (n <= 0.0) return 0.0;
    if (n < kFaderMarkBottom) return std::pow(10.0, -48.0 / 20.0) * (n / kFaderMarkBottom); // linear fade to silence
    return std::pow(10.0, faderDbFromNorm(n) / 20.0);
}
inline double normFromFaderDb(double db) {
    if (db <= -48.0) return kFaderMarkBottom;
    for (int k = 0; k < 7; ++k) {
        const double hi = kFaderMarksDb[static_cast<std::size_t>(k)], lo = kFaderMarksDb[static_cast<std::size_t>(k + 1)];
        if (db >= lo) return faderMarkPos(k + 1) + (std::min(db, hi) - lo) / (hi - lo) * (faderMarkPos(k) - faderMarkPos(k + 1));
    }
    return kFaderMarkBottom;
}

inline double timeMsFromNorm(double n) { return logMap(n, kMinDelayMs, kMaxDelayMs); }
inline double normFromTimeMs(double ms) { return logNorm(ms, kMinDelayMs, kMaxDelayMs); }
inline double modRateFromNorm(double n) { return logMap(n, 0.1, 10.0); }
inline double normFromModRate(double hz) { return logNorm(hz, 0.1, 10.0); }
inline double rtFromNorm(double n) { return logMap(n, kRtMin, kRtMax); }
inline double normFromRt(double s) { return logNorm(s, kRtMin, kRtMax); }
inline double hpFromNorm(double n) { return logMap(n, 20.0, 1000.0); }
inline double normFromHp(double hz) { return logNorm(hz, 20.0, 1000.0); }
inline double lpFromNorm(double n) { return logMap(n, 1000.0, 20000.0); }
inline double normFromLp(double hz) { return logNorm(hz, 1000.0, 20000.0); }
inline double gainDbFromNorm(double n) { return linMap(n, -24.0, 24.0); }
inline double normFromGainDb(double db) { return linNorm(db, -24.0, 24.0); }
inline double meterNorm(double db) { return cl01((db - kMeterFloorDb) / -kMeterFloorDb); }
inline double meterDb(double n) { return kMeterFloorDb * (1.0 - cl01(n)); }
inline double presetFromNorm(double n) { return std::round(cl01(n) * (kMaxPresets - 1)); }
inline double normFromPreset(int i) { return static_cast<double>(std::clamp(i, 0, kMaxPresets - 1)) / (kMaxPresets - 1); }

// ------------------------------------------------------------------------------------------------ defaults
// The faceplate's own settings (Steve's mockup) are the factory default ("Init Preset").
struct DelayDefaults {
    double t1, t2;
    bool sync;
    int div1, div2;
    double fbPct, offMs, depthPct, rateHz;
};
inline constexpr std::array<DelayDefaults, kDelays> kDelayDefaults{{
    {375.0, 680.0, false, 11, 13, 38.0, 0.0, 24.0, 0.45},  // DUAL ECHO (as painted)
    {250.0, 500.0, false, 8, 11, 45.0, 0.0, 10.0, 0.50},   // TRIGGER ECHO
    {110.0, 110.0, false, 5, 5, 12.0, 0.0, 30.0, 0.80},    // SLAPBACK (TIME 1 only)
    {18.0, 18.0, false, 0, 0, 10.0, 0.0, 45.0, 0.60},      // ENSEMBLE (TIME 1 = 5-40 ms voice delay)
}};
struct ReverbDefaults {
    double predelayMs, rt, rtLow, rtHigh, sizePct;
};
inline constexpr std::array<ReverbDefaults, kReverbs> kReverbDefaults{{
    {40.0, 2.4, 1.2, 3.6, 100.0}, // PLATE (as painted)
    {10.0, 0.8, 0.9, 0.5, 100.0}, // ROOM
    {25.0, 2.8, 3.4, 1.8, 100.0}, // HALL
    {60.0, 6.8, 7.5, 4.5, 100.0}, // HUGE (6.8 s as painted on its last knob)
}};
// routing matrix as painted: [delay][PLATE, ROOM, HALL, HUGE, OUTPUT] in dB
inline constexpr std::array<std::array<double, kSends>, kDelays> kMatrixDefaultsDb{{
    {{1.2, -6.3, -12.0, -18.0, -3.0}},
    {{-8.0, 2.5, -9.8, -16.0, -6.0}},
    {{-18.0, -8.5, 4.0, -10.0, -8.0}},
    {{-24.0, -12.0, -6.0, 3.5, -10.0}},
}};
inline constexpr std::array<double, kStrips> kHpDefaults{120.0, 200.0, 150.0, 100.0, 80.0, 80.0, 60.0, 40.0};
inline constexpr std::array<double, kStrips> kLpDefaults{10000.0, 12000.0, 10000.0, 8000.0, 12000.0, 10000.0, 8000.0, 16000.0};

inline std::array<double, kNumParams> defaultParams() {
    std::array<double, kNumParams> p{};
    for (int d = 0; d < kDelays; ++d) {
        const DelayDefaults& f = kDelayDefaults[static_cast<std::size_t>(d)];
        p[delayId(d, kDTime1)] = normFromTimeMs(f.t1);
        p[delayId(d, kDTime2)] = normFromTimeMs(f.t2);
        p[delayId(d, kDSync)] = f.sync ? 1.0 : 0.0;
        p[delayId(d, kDDiv1)] = listNorm(f.div1, kNumDivisions);
        p[delayId(d, kDDiv2)] = listNorm(f.div2, kNumDivisions);
        p[delayId(d, kDFeedback)] = f.fbPct / 100.0;
        p[delayId(d, kDOffset)] = linNorm(f.offMs, -50.0, 50.0);
        p[delayId(d, kDModDepth)] = f.depthPct / 100.0;
        p[delayId(d, kDModRate)] = normFromModRate(f.rateHz);
    }
    p[kParamTrigEnable] = 1.0;
    p[kParamTrigAuto] = 1.0;
    p[kParamTrigManual] = 0.0;
    p[kParamVso] = listNorm(kVso15, 3);
    p[kParamEnsWidth] = 0.52;
    for (int r = 0; r < kReverbs; ++r) {
        const ReverbDefaults& f = kReverbDefaults[static_cast<std::size_t>(r)];
        p[reverbId(r, kRPredelay)] = linNorm(f.predelayMs, 0.0, kMaxPredelayMs);
        p[reverbId(r, kRRt)] = normFromRt(f.rt);
        p[reverbId(r, kRRtLow)] = normFromRt(f.rtLow);
        p[reverbId(r, kRRtHigh)] = normFromRt(f.rtHigh);
        p[reverbId(r, kRSize)] = linNorm(f.sizePct / 100.0, kSizeMin, kSizeMax);
    }
    for (int d = 0; d < kDelays; ++d)
        for (int c = 0; c < kSends; ++c) p[matrixId(d, c)] = normFromSendDb(kMatrixDefaultsDb[static_cast<std::size_t>(d)][static_cast<std::size_t>(c)]);
    for (int s = 0; s < kStrips; ++s) {
        p[stripId(s, kSFader)] = normFromFaderDb(0.0);
        p[stripId(s, kSHp)] = normFromHp(kHpDefaults[static_cast<std::size_t>(s)]);
        p[stripId(s, kSLp)] = normFromLp(kLpDefaults[static_cast<std::size_t>(s)]);
        p[stripId(s, kSEn)] = 1.0;
        p[stripId(s, kSSolo)] = 0.0;
        p[stripId(s, kSMute)] = 0.0;
    }
    p[kParamInput] = normFromGainDb(0.0);
    p[kParamOutput] = normFromGainDb(0.0);
    p[kParamWet] = 0.0; // Steve: every dial starts at 0 (Init = the untouched sound; turn WET up to hear the faceplate's delays + reverbs)
    p[kParamLockMix] = 0.0;
    p[kParamBypass] = 0.0;
    p[kParamDelayTab] = 0.0;
    p[kParamReverbTab] = 0.0;
    p[kParamPreset] = 0.0;
    return p;
}

inline Settings settingsFromNorm(const double* p, double tempoBpm) {
    Settings s;
    for (int d = 0; d < kDelays; ++d) {
        DelaySettings& x = s.delay[static_cast<std::size_t>(d)];
        x.time1Ms = timeMsFromNorm(p[delayId(d, kDTime1)]);
        x.time2Ms = timeMsFromNorm(p[delayId(d, kDTime2)]);
        x.sync = p[delayId(d, kDSync)] > 0.5;
        x.div1 = listIndex(p[delayId(d, kDDiv1)], kNumDivisions);
        x.div2 = listIndex(p[delayId(d, kDDiv2)], kNumDivisions);
        x.feedback = cl01(p[delayId(d, kDFeedback)]);
        x.offsetMs = linMap(p[delayId(d, kDOffset)], -50.0, 50.0);
        x.modDepth = cl01(p[delayId(d, kDModDepth)]);
        x.modRateHz = modRateFromNorm(p[delayId(d, kDModRate)]);
    }
    s.trigEnable = p[kParamTrigEnable] > 0.5;
    s.trigAuto = p[kParamTrigAuto] > 0.5;
    s.trigManual = p[kParamTrigManual] > 0.5;
    s.vso = listIndex(p[kParamVso], 3);
    s.ensembleWidth = cl01(p[kParamEnsWidth]);
    for (int r = 0; r < kReverbs; ++r) {
        ReverbSettings& x = s.reverb[static_cast<std::size_t>(r)];
        x.predelayMs = linMap(p[reverbId(r, kRPredelay)], 0.0, kMaxPredelayMs);
        x.rt = rtFromNorm(p[reverbId(r, kRRt)]);
        x.rtLow = rtFromNorm(p[reverbId(r, kRRtLow)]);
        x.rtHigh = rtFromNorm(p[reverbId(r, kRRtHigh)]);
        x.size = linMap(p[reverbId(r, kRSize)], kSizeMin, kSizeMax);
    }
    for (int d = 0; d < kDelays; ++d)
        for (int c = 0; c < kSends; ++c) s.send[static_cast<std::size_t>(d)][static_cast<std::size_t>(c)] = sendGainFromNorm(p[matrixId(d, c)]);
    for (int k = 0; k < kStrips; ++k) {
        StripSettings& x = s.strip[static_cast<std::size_t>(k)];
        x.gain = faderGainFromNorm(p[stripId(k, kSFader)]);
        x.hpHz = hpFromNorm(p[stripId(k, kSHp)]);
        x.lpHz = lpFromNorm(p[stripId(k, kSLp)]);
        x.enabled = p[stripId(k, kSEn)] > 0.5;
        x.solo = p[stripId(k, kSSolo)] > 0.5;
        x.mute = p[stripId(k, kSMute)] > 0.5;
    }
    s.inputDb = gainDbFromNorm(p[kParamInput]);
    s.outputDb = gainDbFromNorm(p[kParamOutput]);
    s.wet = cl01(p[kParamWet]);
    s.bypass = p[kParamBypass] > 0.5;
    s.tempoBpm = tempoBpm;
    return s;
}

// ------------------------------------------------------------------------------------------------ factory presets
// Hybrid Elite Mafia material: banjo, slide guitar, fiddle, harmonica, vocals, 808 and trap hats.
inline constexpr std::array<const char*, 10> kFactoryNames{
    "Init Preset", "Dub Throw", "Country Slap", "Banjo Space", "Vocal Plate", "Fiddle Hall", "Wide Ensemble", "Harmonica Room", "808 Tail Echo", "Huge Ambient Wash"};
inline constexpr int kNumFactory = static_cast<int>(kFactoryNames.size());

using Snapshot = std::array<double, kSnapshotParams>;

inline Snapshot factorySnapshot(int i) {
    std::array<double, kNumParams> p = defaultParams();
    const auto sendOnly = [&](int d, std::array<double, kSends> db) {
        for (int c = 0; c < kSends; ++c) p[matrixId(d, c)] = normFromSendDb(db[static_cast<std::size_t>(c)]);
    };
    const auto en = [&](std::initializer_list<int> on) {
        for (int s = 0; s < kStrips; ++s) p[stripId(s, kSEn)] = 0.0;
        for (int s : on) p[stripId(s, kSEn)] = 1.0;
    };
    constexpr double off = -200.0;
    switch (std::clamp(i, 0, kNumFactory - 1)) {
    case 1: // Dub Throw: trigger echo on MANUAL, long synced repeats into the hall
        en({kTriggerEcho, kDelays + kHall});
        p[kParamTrigAuto] = 0.0;
        p[delayId(kTriggerEcho, kDSync)] = 1.0;
        p[delayId(kTriggerEcho, kDDiv1)] = listNorm(10, kNumDivisions); // 1/8D
        p[delayId(kTriggerEcho, kDDiv2)] = listNorm(11, kNumDivisions); // 1/4
        p[delayId(kTriggerEcho, kDFeedback)] = 0.62;
        sendOnly(kTriggerEcho, {off, off, -10.0, off, 0.0});
        p[kParamWet] = 0.45;
        break;
    case 2: // Country Slap: 15 IPS slapback, a little room
        en({kSlapback, kDelays + kRoom});
        p[delayId(kSlapback, kDTime1)] = normFromTimeMs(95.0);
        p[delayId(kSlapback, kDFeedback)] = 0.08;
        sendOnly(kSlapback, {off, -14.0, off, off, -2.0});
        p[kParamWet] = 0.35;
        break;
    case 3: // Banjo Space: dual echo 1/8 + 1/4D synced, plate and hall, highs kept
        en({kDualEcho, kDelays + kPlate, kDelays + kHall});
        p[delayId(kDualEcho, kDSync)] = 1.0;
        p[delayId(kDualEcho, kDDiv1)] = listNorm(8, kNumDivisions);
        p[delayId(kDualEcho, kDDiv2)] = listNorm(13, kNumDivisions);
        p[delayId(kDualEcho, kDFeedback)] = 0.30;
        sendOnly(kDualEcho, {-8.0, off, -12.0, off, -6.0});
        p[stripId(kDualEcho, kSHp)] = normFromHp(250.0);
        p[kParamWet] = 0.3;
        break;
    case 4: // Vocal Plate: clean dry male lead: bright plate, short predelay, slap under it
        en({kSlapback, kDelays + kPlate});
        p[reverbId(kPlate, kRPredelay)] = linNorm(60.0, 0.0, kMaxPredelayMs);
        p[reverbId(kPlate, kRRt)] = normFromRt(1.8);
        p[reverbId(kPlate, kRRtLow)] = normFromRt(0.9);
        p[reverbId(kPlate, kRRtHigh)] = normFromRt(1.6);
        p[delayId(kSlapback, kDTime1)] = normFromTimeMs(120.0);
        sendOnly(kSlapback, {-3.0, off, off, off, -12.0});
        p[stripId(kDelays + kPlate, kSHp)] = normFromHp(200.0);
        p[kParamWet] = 0.25;
        break;
    case 5: // Fiddle Hall: hall on a short slap feed
        en({kSlapback, kDelays + kHall});
        p[delayId(kSlapback, kDTime1)] = normFromTimeMs(30.0);
        p[delayId(kSlapback, kDFeedback)] = 0.0;
        sendOnly(kSlapback, {off, off, 0.0, off, off});
        p[reverbId(kHall, kRRt)] = normFromRt(3.2);
        p[kParamWet] = 0.3;
        break;
    case 6: // Wide Ensemble: chorus-like width for slide guitar / harmonica
        en({kEnsemble});
        p[delayId(kEnsemble, kDTime1)] = normFromTimeMs(14.0);
        p[delayId(kEnsemble, kDModDepth)] = 0.55;
        p[delayId(kEnsemble, kDModRate)] = normFromModRate(0.7);
        p[kParamEnsWidth] = 1.0;
        sendOnly(kEnsemble, {off, off, off, off, 0.0});
        p[kParamWet] = 0.4;
        break;
    case 7: // Harmonica Room: small room, darker
        en({kSlapback, kDelays + kRoom});
        p[delayId(kSlapback, kDTime1)] = normFromTimeMs(12.0);
        p[delayId(kSlapback, kDFeedback)] = 0.0;
        sendOnly(kSlapback, {off, 0.0, off, off, off});
        p[stripId(kDelays + kRoom, kSLp)] = normFromLp(6000.0);
        p[kParamWet] = 0.3;
        break;
    case 8: // 808 Tail Echo: synced 1/4 echo, low end cut out of the repeats so the sub stays clean
        en({kDualEcho});
        p[delayId(kDualEcho, kDSync)] = 1.0;
        p[delayId(kDualEcho, kDDiv1)] = listNorm(11, kNumDivisions);
        p[delayId(kDualEcho, kDDiv2)] = listNorm(11, kNumDivisions);
        p[delayId(kDualEcho, kDFeedback)] = 0.25;
        sendOnly(kDualEcho, {off, off, off, off, -4.0});
        p[stripId(kDualEcho, kSHp)] = normFromHp(400.0);
        p[kParamWet] = 0.25;
        break;
    case 9: // Huge Ambient Wash: everything into the huge space
        p[reverbId(kHuge, kRRt)] = normFromRt(12.0);
        p[reverbId(kHuge, kRSize)] = linNorm(1.6, kSizeMin, kSizeMax);
        p[kParamWet] = 0.6;
        break;
    default: break; // Init Preset = the faceplate as painted
    }
    Snapshot s{};
    for (int k = 0; k < kSnapshotParams; ++k) s[static_cast<std::size_t>(k)] = p[static_cast<std::size_t>(k)];
    return s;
}

} // namespace hem::dmatrix
