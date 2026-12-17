// HEM PeakCitadel - parameter table, presets, THRESHOLD / CEILING LINK.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PeakCitadelParams.h"

#include <algorithm>
#include <string>

namespace hem::peakcitadel {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: THRESHOLD 0 dB (no drive), band GAINs 0, SHAREs 0 (= no band preference), ISOLATION 0, dither off.
    // Working numbers: CEILING -1 dBFS, releases 100 / 150 ms, crossovers 80 / 320 / 1.6k / 6.5k, 24-bit.
    p[kMode] = list("Mode", {"BASIC", "ADVANCED", "MULTIBAND"}, kMultiband);
    p[kThreshold] = lin("Threshold", "dB", -60.0, 12.0, 0.0, 1);
    p[kCeiling] = lin("Output Ceiling", "dBFS", -48.0, 0.0, -1.0, 1);
    p[kLink] = toggle("Threshold / Ceiling Link", false);
    for (int b = 0; b < kBands; ++b) {
        const std::string n = "Band " + std::to_string(b + 1) + " ";
        p[static_cast<std::size_t>(bp(b, kBGain))] = lin(n + "Gain", "dB", -18.0, 18.0, 0.0, 1);
        p[static_cast<std::size_t>(bp(b, kBShare))] = lin(n + "Share", "", 0.0, 100.0, 0.0, 0);
        p[static_cast<std::size_t>(bp(b, kBLink))] = toggle(n + "Release Link", true);
        p[static_cast<std::size_t>(bp(b, kBRelease))] = logp(n + "Release", "ms", 0.1, 2000.0, 100.0, 1);
    }
    p[kXover1] = logp("Crossover 1", "Hz", 20.0, 500.0, 80.0, 0);
    p[kXover2] = logp("Crossover 2", "Hz", 50.0, 2000.0, 320.0, 0);
    p[kXover3] = logp("Crossover 3", "Hz", 500.0, 5000.0, 1600.0, 0);
    p[kXover4] = logp("Crossover 4", "Hz", 2000.0, 20000.0, 6500.0, 0);
    p[kIsolation] = lin("Isolation", "%", 0.0, 100.0, 0.0, 0);
    p[kMasterRelease] = logp("Master Release", "ms", 0.1, 2000.0, 150.0, 1);
    p[kRelBehavior] = list("Release Behavior", {"MANUAL", "AUTO", "AUTO 2"}, kAuto);
    p[kProfile] = list("Profile", {"TRANSPARENT", "PUNCH", "AGGRESSIVE"}, kPunch);
    p[kDomain] = list("Domain", {"DIGITAL", "ANALOG", "TRUE PEAK"}, kDigital);
    p[kDither] = list("Dither", {"NONE", "TYPE A", "TYPE B"}, kDitherNone);
    p[kQuantize] = list("Quantize", {"16-bit", "20-bit", "24-bit"}, kQ24);
    p[kShaping] = list("Noise Shaping", {"NONE", "LIGHT", "MEDIUM", "STRONG"}, kShapeNone);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    auto band = [](std::vector<std::pair<int, double>> v, std::initializer_list<double> share) {
        int b = 0;
        for (double s : share) v.emplace_back(bp(b++, kBShare), s);
        return v;
    };
    return {
        {"Init", {}},
        {"Clean Limit", band({{kThreshold, -6.0}, {kIsolation, 50.0}}, {70, 50, 60, 40, 65})},
        {"Loud Master", band({{kThreshold, -10.0}, {kIsolation, 60.0}, {kProfile, kAggressive}, {kDomain, kTruePeak}}, {60, 50, 50, 50, 60})},
        {"Streaming -1 TP", {{kMode, kBasic}, {kThreshold, -4.0}, {kDomain, kTruePeak}, {kProfile, kTransparent}}},
        {"808 Safe Lows", band({{kThreshold, -8.0}, {kIsolation, 80.0}, {bp(0, kBGain), -1.0}}, {20, 40, 70, 80, 70})},
        {"Vocal Up Front", band({{kThreshold, -6.0}, {kIsolation, 50.0}, {bp(2, kBGain), 1.0}}, {70, 60, 20, 60, 70})},
        {"Analog Glue", {{kMode, kAdvanced}, {kThreshold, -5.0}, {kDomain, kAnalog}, {kRelBehavior, kAuto2}}},
        {"CD 16-bit", {{kMode, kBasic}, {kThreshold, -6.0}, {kCeiling, -0.3}, {kDomain, kTruePeak}, {kDither, kTypeA}, {kQuantize, kQ16},
                       {kShaping, kMedium}}},
        {"Custom", {}},
    };
}

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> m;
    if (v.size() < static_cast<std::size_t>(kNumParams) || v[kLink] < 0.5) return m;
    const double d = v[static_cast<std::size_t>(p)] - old;
    if (p == kThreshold) m.emplace_back(kCeiling, std::clamp(v[kCeiling] + d, -48.0, 0.0));
    else if (p == kCeiling) m.emplace_back(kThreshold, std::clamp(v[kThreshold] + d, -60.0, 12.0));
    return m;
}

} // namespace hem::peakcitadel
