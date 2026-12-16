// HEM Parametric EQ - parameter table and factory presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ParamEqParams.h"

namespace hem::peq {

using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kMode] = list("EQ Mode", {"DIGITAL", "ANALOG", "LINEAR PHASE", "MINIMUM PHASE"}, 0);
    p[kAnalyzer] = list("Analyzer", {"PRE EQ", "POST EQ", "BOTH", "OFF"}, 1);
    p[kView] = list("View", {"EQ CURVE", "REAL-TIME", "SPECTRUM", "BOTH"}, 3);
    p[kScale] = list("Scale", {"LINEAR", "LOG"}, 1);
    p[kAnalyzer].display = p[kView].display = p[kScale].display = true;
    for (int b = 0; b < 6; ++b) {
        const auto& d = kBands[static_cast<std::size_t>(b)];
        const std::string n = "Band " + std::to_string(b + 1) + " ";
        p[bandFreq(b)] = logp(n + "Freq", "Hz", d.fMin, d.fMax, d.fDef, 0);
        p[bandGain(b)] = lin(n + "Gain", "dB", -24.0, 24.0, 0.0, 1);
        p[bandQ(b)] = logp(n + "Q", "", 0.1, 10.0, d.qDef, 2);
    }
    p[kHpFreq] = logp("High Pass Freq", "Hz", 20.0, 1000.0, 30.0, 0);
    p[kHpSlope] = list("High Pass Slope", {"6 dB", "12 dB", "24 dB", "OFF"}, 3);
    p[kLpFreq] = logp("Low Pass Freq", "Hz", 1000.0, 20000.0, 18000.0, 0);
    p[kLpSlope] = list("Low Pass Slope", {"6 dB", "12 dB", "24 dB", "OFF"}, 3);
    p[kInGain] = lin("Input Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kOutGain] = lin("Output Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kMix] = lin("Dry/Wet", "%", 0.0, 100.0, 100.0, 0);
    return p;
}

std::vector<Preset> presets() {
    const auto band = [](int b, double f, double g, double q) {
        return std::vector<std::pair<int, double>>{{bandFreq(b), f}, {bandGain(b), g}, {bandQ(b), q}};
    };
    const auto join = [](std::initializer_list<std::vector<std::pair<int, double>>> parts) {
        std::vector<std::pair<int, double>> v;
        for (const auto& x : parts) v.insert(v.end(), x.begin(), x.end());
        return v;
    };
    return {
        {"Init", {}},
        // clean dry close-mic lead: clear the mud, a touch of presence and air, HP under the voice
        {"Vocal Clarity", join({band(1, 250, -3.0, 1.2), band(3, 3200, 2.5, 1.0), band(5, 12000, 3.0, 0.7),
                                {{kHpFreq, 90}, {kHpSlope, 2}}})},
        {"Drum Punch", join({band(0, 60, 3.0, 0.7), band(2, 400, -3.5, 1.4), band(3, 4500, 3.0, 1.2)})},
        // deep steady 808: low shelf weight, cut the boxy 200 Hz, gentle top roll-off, sub-sonic HP
        {"808 Control", join({band(0, 50, 4.0, 0.8), band(1, 200, -4.0, 1.5), {{kHpFreq, 25}, {kHpSlope, 1}, {kLpFreq, 8000}, {kLpSlope, 1}}})},
        {"Mix Glue", join({band(0, 80, 1.5, 0.7), band(2, 350, -1.5, 0.8), band(4, 8000, 1.5, 0.7)})},
        {"Mastering EQ", join({band(0, 40, 1.0, 0.7), band(2, 300, -1.0, 0.7), band(5, 14000, 1.5, 0.7),
                               {{kHpFreq, 22}, {kHpSlope, 2}, {kMode, kLinearPhase}}})},
        // banjo / slide guitar: tame the 1 kHz honk, add pick sparkle
        {"Banjo & Slide", join({band(1, 180, -2.0, 1.0), band(2, 1100, -2.5, 2.0), band(4, 7000, 2.5, 0.7),
                                {{kHpFreq, 110}, {kHpSlope, 1}}})},
        {"Custom", {}}, // back to your own settings from before you tried a preset
    };
}

} // namespace hem::peq
