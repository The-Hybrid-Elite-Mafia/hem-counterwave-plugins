// HEM MasterCouncil - parameter table, presets, linked faders.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterCouncilParams.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace hem::mastercouncil {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    static const char* modName[kNumMods] = {"Input", "Tone", "Dynamics", "Filter", "Output"};
    for (int m = 0; m < kNumMods; ++m) {
        const std::string n = modName[m];
        p[static_cast<std::size_t>(hdr(m, kPower))] = toggle(n + " Power", true);
        p[static_cast<std::size_t>(hdr(m, kEnable))] = toggle(n + " Enable", true);
        p[static_cast<std::size_t>(hdr(m, kProcMode))] = list(n + " Mode", {"STEREO", "DUAL", "M/S"}, kStereo);
        p[static_cast<std::size_t>(hdr(m, kLink))] = toggle(n + " Link", true);
    }
    p[kTap] = list("Meter Tap", {"PLUGIN", "INPUT", "TONE", "DYNAMICS", "FILTER", "OUTPUT"}, 0);
    p[kTap].display = true;
    // zero rule: gains / balance / makeup / AMOUNT 0, polarity / swap / phase / tape EQ neutral, HP and LP open;
    // working values: band freqs, RATIO 4:1, RELEASE 3, MIX 100 %, WIDTH 100 %, sidechain freq / Q
    p[kInGain] = lin("Input Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kTapeEq] = list("Tape EQ", {"FLAT", "NAB > IEC", "IEC > NAB"}, kTapeFlat);
    p[kTapeSpeed] = list("Tape Speed", {"7.5 IPS", "15 IPS"}, 1);
    p[kPolarity] = list("L/R Polarity", {"NONE", "L", "R", "BOTH"}, kPolNone);
    p[kSwap] = toggle("Swap L-R", false);
    p[kBalance] = lin("Balance", "", -100.0, 100.0, 0.0, 0);
    p[kPhase] = list("Phase", {"STEREO", "L +90", "R +90"}, kPhStereo);
    static const char* bn[4] = {"Low", "Low-Mid", "High-Mid", "High"};
    static const double fMin[4] = {20.0, 50.0, 500.0, 1500.0}, fMax[4] = {500.0, 2000.0, 10000.0, 20000.0};
    static const double fDef[4] = {80.0, 250.0, 2000.0, 12000.0};
    static const int sDef[4] = {kShLowShelf, kShWide, kShMedium, kShHighShelf};
    for (int b = 0; b < 4; ++b) {
        const std::string n = bn[b];
        p[static_cast<std::size_t>(bandParam(b, kBFreq))] = logp(n + " Freq", "Hz", fMin[b], fMax[b], fDef[b], 0);
        p[static_cast<std::size_t>(bandParam(b, kBGain))] = lin(n + " Gain", "dB", -18.0, 18.0, 0.0, 1);
        p[static_cast<std::size_t>(bandParam(b, kBShape))] = list(n + " Shape", {"Low Shelf", "Wide", "Medium", "Narrow", "High Shelf"}, sDef[b]);
        p[static_cast<std::size_t>(bandParam(b, kBOn))] = toggle(n + " Enable", true);
        p[static_cast<std::size_t>(bandParam(b, kBSolo))] = toggle(n + " Solo", false);
    }
    p[kDynCharacter] = list("Character", {"A", "B", "LIMIT"}, kCharA);
    p[kDynRelease] = list("Release", {"1", "2", "3", "4", "5", "6"}, 2);
    p[kDynRatio] = logp("Ratio", ":1", 1.0, 20.0, 4.0, 1);
    p[kDynAmount] = lin("Amount", "", 0.0, 100.0, 0.0, 0);
    p[kDynMakeup] = lin("Makeup", "dB", -24.0, 24.0, 0.0, 1);
    p[kDynMix] = lin("Dyn Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kScType] = list("Sidechain Filter", {"HP", "BELL", "LP"}, kScHp);
    p[kScListen] = toggle("Sidechain Listen", false);
    p[kScFreq] = logp("Sidechain Freq", "Hz", 20.0, 20000.0, 20.0, 0);
    p[kScGain] = lin("Sidechain Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kScQ] = logp("Sidechain Q", "", 0.1, 10.0, 0.7, 2);
    p[kHighPass] = logp("High Pass", "Hz", 10.0, 300.0, 10.0, 0);
    p[kHighPass].offText = "OFF";
    p[kPresFreq] = logp("Presence Freq", "Hz", 500.0, 10000.0, 3000.0, 0);
    p[kPresGain] = lin("Presence Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kLowPass] = logp("Low Pass", "Hz", 5000.0, kLpOff, kLpOff, 0);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kMonitor] = list("Monitor", {"L", "STEREO", "R", "M", "MONO", "S"}, kMonStereo);
    p[kOutL] = lin("Output L", "dB", -24.0, 12.0, 0.0, 1);
    p[kOutR] = lin("Output R", "dB", -24.0, 12.0, 0.0, 1);
    p[kMeterType] = list("Meter Type", {"PPM", "VU", "CORRELATION"}, kPpm);
    p[kMeterType].display = true;
    p[kInstance] = list("Instance", {"Master 1", "Master 2", "Master 3", "Master 4", "Stem 1", "Stem 2", "Stem 3", "Stem 4"}, 0);
    p[kInstance].display = true;
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Studio Clean", {{bandParam(0, kBGain), 1.5}, {bandParam(3, kBGain), 1.5}, {kDynAmount, 25.0}, {kDynRatio, 2.0}, {kDynMakeup, 1.5},
                          {kHighPass, 25.0}}},
        {"Country Trap Master", {{bandParam(0, kBGain), 2.0}, {bandParam(0, kBFreq), 55.0}, {bandParam(2, kBGain), -1.5}, {bandParam(3, kBGain), 2.5},
                                 {kDynAmount, 35.0}, {kDynRatio, 3.0}, {kDynMakeup, 2.0}, {kScFreq, 120.0}, {kPresGain, 1.0}, {kWidth, 115.0},
                                 {kOutL, -1.0}, {kOutR, -1.0}}},
        {"Glue Bus (B)", {{kDynCharacter, kCharB}, {kDynAmount, 40.0}, {kDynRatio, 2.0}, {kDynMakeup, 2.0}, {kDynMix, 70.0}}},
        {"Peak Catcher", {{kDynCharacter, kCharLimit}, {kDynAmount, 20.0}, {kDynRelease, 1.0}, {kOutL, -1.0}, {kOutR, -1.0}}},
        {"Mono Bass Width", {{hdr(kModFilter, kProcMode), kMidSide}, {hdr(kModFilter, kLink), 1.0}, {kHighPass, 30.0}, {kWidth, 130.0}}},
        {"Vintage Tape Feel", {{kTapeEq, kNabToIec}, {kTapeSpeed, 0.0}, {kLowPass, 16000.0}, {bandParam(1, kBGain), 1.0}}},
        {"Mid Focus (M/S)", {{hdr(kModTone, kProcMode), kMidSide}, {hdr(kModTone, kLink), 0.0}, {bandParam(2, kBGain), 2.0}}},
        {"Custom", {}},
    };
}

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> out;
    const auto at = [&](int i) { return v[static_cast<std::size_t>(i)]; };
    if (at(hdr(kModOut, kLink)) < 0.5 || (p != kOutL && p != kOutR)) return out;
    const int other = p == kOutL ? kOutR : kOutL;
    const double n = std::clamp(at(other) + (at(p) - old), -24.0, 12.0);
    if (std::fabs(n - at(other)) > 1e-9) out.emplace_back(other, n);
    return out;
}

} // namespace hem::mastercouncil
