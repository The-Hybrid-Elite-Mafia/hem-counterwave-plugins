// HEM BandMotion - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandMotionParams.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace hem::bandmotion {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every GAIN 0 dB, RANGE 0 dB (no movement), THRESHOLD 0 dBFS, HP / LP off, MIX 100 % (an insert),
    // OUTPUT 0 dB: the sound passes unchanged. Working numbers: the band frequencies, Q 1.2, attack 10 ms, release 120 ms.
    constexpr std::array<double, kBands> f = {60.0, 200.0, 600.0, 2500.0, 6000.0, 12000.0};
    constexpr std::array<int, kBands> t = {kLowShelf, kBell, kBell, kBell, kBell, kHighShelf};
    for (int b = 0; b < kBands; ++b) {
        const std::string n = "Band " + std::to_string(b + 1) + " ";
        p[static_cast<std::size_t>(bp(b, kEnable))] = toggle(n + "Enable", true);
        p[static_cast<std::size_t>(bp(b, kChan))] = list(n + "Channel", {"STEREO", "MID", "SIDE"}, kStereo);
        p[static_cast<std::size_t>(bp(b, kType))] = list(n + "Type", {"BELL", "LOW SHELF", "HIGH SHELF"}, t[static_cast<std::size_t>(b)]);
        p[static_cast<std::size_t>(bp(b, kFreq))] = logp(n + "Frequency", "Hz", 20.0, 20000.0, f[static_cast<std::size_t>(b)], 0);
        p[static_cast<std::size_t>(bp(b, kQ))] = logp(n + "Q", "", 0.1, 10.0, 1.2, 2);
        p[static_cast<std::size_t>(bp(b, kGain))] = lin(n + "Gain", "dB", -18.0, 18.0, 0.0, 1);
        p[static_cast<std::size_t>(bp(b, kRange))] = lin(n + "Range", "dB", -24.0, 0.0, 0.0, 1);
        p[static_cast<std::size_t>(bp(b, kThr))] = lin(n + "Threshold", "dB", -60.0, 0.0, 0.0, 1);
        p[static_cast<std::size_t>(bp(b, kAttack))] = logp(n + "Attack", "ms", 0.1, 500.0, 10.0, 1);
        p[static_cast<std::size_t>(bp(b, kRelease))] = logp(n + "Release", "ms", 1.0, 2000.0, 120.0, 0);
    }
    p[kHpOn] = toggle("HP Enable", false);
    p[kHpFreq] = logp("HP Frequency", "Hz", 20.0, 1000.0, 30.0, 0);
    p[kHpSlope] = list("HP Slope", {"6", "12", "18", "24"}, 1);
    p[kHpChan] = list("HP Channel", {"STEREO", "MID", "SIDE"}, kStereo);
    p[kHpSolo] = toggle("HP Solo", false);
    p[kLpOn] = toggle("LP Enable", false);
    p[kLpFreq] = logp("LP Frequency", "Hz", 1000.0, 20000.0, 18000.0, 0);
    p[kLpSlope] = list("LP Slope", {"6", "12", "18", "24"}, 1);
    p[kLpChan] = list("LP Channel", {"STEREO", "MID", "SIDE"}, kStereo);
    p[kLpSolo] = toggle("LP Solo", false);
    p[kScSource] = list("Sidechain Source", {"INTERNAL", "EXTERNAL"}, kInternal);
    p[kDetector] = list("Detector", {"BAND ONLY", "FULL RANGE"}, kBandOnly);
    p[kScSolo] = toggle("SC Solo", false);
    p[kRelMode] = list("Release Mode", {"AUTO", "MANUAL"}, kRelManual);
    p[kLinkAll] = toggle("Link All Bands", false);
    p[kLinkAll].display = true;
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    p[kSelBand] = list("Selected Band", {"HP", "1", "2", "3", "4", "5", "6", "LP"}, 3);
    p[kAnFill] = list("Analyzer Fill", {"FILLED", "BAR"}, kFilled);
    p[kAnDet] = list("Analyzer Detector", {"PEAK", "RMS"}, kAnPeak);
    p[kAnTilt] = list("Analyzer Tilt", {"PINK", "WHITE", "BANDS"}, kPink);
    p[kAnAvg] = list("Analyzer Average", {"AVERAGE", "MOVING AVG", "MAX HOLD"}, kMovingAvg);
    p[kAnChan] = list("Analyzer Channel", {"L", "R", "MID", "SIDES"}, kAnMid);
    p[kAnSrc] = list("Analyzer Source", {"PRE", "POST", "SC", "OFF"}, kPre);
    for (int i = kSelBand; i < kNumParams; ++i) p[static_cast<std::size_t>(i)].display = true;
    return p;
}

std::vector<Preset> presets() {
    const auto B = [](int b, int k) { return bp(b - 1, k); };
    return {
        {"Init", {}},
        {"Studio Clean", {{B(3, kGain), -2.0}, {B(3, kFreq), 2500.0}, {B(3, kRange), -6.0}, {B(3, kThr), -24.0}}},
        {"Vocal De-Mud & De-Harsh", {{B(2, kFreq), 300.0}, {B(2, kRange), -6.0}, {B(2, kThr), -30.0}, {B(4, kFreq), 3200.0}, {B(4, kQ), 2.5},
                                     {B(4, kRange), -6.0}, {B(4, kThr), -32.0}, {kHpOn, 1.0}, {kHpFreq, 80.0}}},
        {"808 Under Control", {{B(1, kFreq), 55.0}, {B(1, kRange), -6.0}, {B(1, kThr), -18.0}, {B(1, kAttack), 20.0}, {B(1, kRelease), 200.0}}},
        {"Banjo Pick Tamer", {{B(4, kFreq), 2800.0}, {B(4, kQ), 3.0}, {B(4, kRange), -8.0}, {B(4, kThr), -30.0}, {B(4, kAttack), 1.0},
                              {B(4, kRelease), 60.0}}},
        {"Fiddle Squeal Fix", {{B(5, kFreq), 4500.0}, {B(5, kQ), 4.0}, {B(5, kRange), -9.0}, {B(5, kThr), -34.0}}},
        {"Hi-Hat Smoother", {{B(6, kFreq), 9000.0}, {B(6, kType), kBell}, {B(6, kQ), 1.0}, {B(6, kRange), -6.0}, {B(6, kThr), -30.0}}},
        {"Mix Bus Wide Air", {{B(6, kChan), kSide}, {B(6, kGain), 2.0}, {B(1, kChan), kMid}, {kLpOn, 0.0}}},
        {"Mono Lows", {{kHpOn, 1.0}, {kHpChan, kSide}, {kHpFreq, 150.0}, {kHpSlope, 3}}},
        {"Kick Ducks Bass", {{B(1, kFreq), 70.0}, {B(1, kRange), -9.0}, {B(1, kThr), -30.0}, {kScSource, kExternal}, {kDetector, kFullRange}}},
        {"Custom", {}},
    };
}

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> out;
    if (p < 0 || p >= kBands * kPerBand || v[static_cast<std::size_t>(kLinkAll)] < 0.5) return out;
    const int k = p % kPerBand, band = p / kPerBand;
    if (k != kGain && k != kRange && k != kThr && k != kAttack && k != kRelease) return out;
    const auto ps = params();
    const double now = v[static_cast<std::size_t>(p)];
    const bool ratio = k == kAttack || k == kRelease;
    if (ratio && old <= 0.0) return out;
    for (int b = 0; b < kBands; ++b) {
        if (b == band) continue;
        const int i = bp(b, k);
        const auto& pr = ps[static_cast<std::size_t>(i)];
        const double x = v[static_cast<std::size_t>(i)];
        const double n = std::clamp(ratio ? x * now / old : x + (now - old), pr.min, pr.max);
        if (std::fabs(n - x) > 1e-9) out.emplace_back(i, n);
    }
    return out;
}

} // namespace hem::bandmotion
