// HEM EQ 6-Band - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Eq6BandParams.h"

namespace hem::eq6 {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every GAIN at 0 dB and both filters OFF = nothing changes on load. FREQ / Q / slopes are the working
    // numbers each band needs the moment its GAIN moves.
    p[kPower] = toggle("EQ On", true);
    for (int b = 0; b < 6; ++b) {
        const auto& d = kBands[static_cast<std::size_t>(b)];
        const std::string n = "Band " + std::to_string(b + 1) + " ";
        p[bandType(b)] = list(n + "Type", {"BELL", "LOW SHELF", "HIGH SHELF", "NOTCH"}, d.type);
        p[bandFreq(b)] = logp(n + "Freq", "Hz", d.fMin, d.fMax, d.fDef, 0);
        p[bandGain(b)] = lin(n + "Gain", "dB", -kGainRange, kGainRange, 0.0, 1);
        p[bandQ(b)] = logp(n + "Q", "", 0.1, 10.0, d.type == kTBell ? 1.0 : 0.71, 2);
    }
    p[kHpOn] = toggle("HPF On", false);
    p[kHpFreq] = logp("HPF Freq", "Hz", 20.0, 1000.0, 20.0, 0);
    p[kHpSlope] = list("HPF Slope", {"6 dB/Oct", "12 dB/Oct", "18 dB/Oct", "24 dB/Oct"}, 3);
    p[kLpOn] = toggle("LPF On", false);
    p[kLpFreq] = logp("LPF Freq", "Hz", 1000.0, 20000.0, 20000.0, 0);
    p[kLpSlope] = list("LPF Slope", {"6 dB/Oct", "12 dB/Oct", "18 dB/Oct", "24 dB/Oct"}, 3);
    p[kMode] = list("Mode", {"PARAMETRIC", "GRAPHIC", "DYNAMIC", "LINEAR"}, kParametric);
    p[kShelfSlope] = list("Shelf Slope", {"6 dB", "12 dB", "18 dB", "24 dB"}, 1);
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
        {"Clean Lead Vocal", join({band(1, 250, -3.0, 1.2), band(3, 3200, 2.0, 1.0), band(5, 12000, 2.5, 0.7), {{kHpOn, 1}, {kHpFreq, 90}, {kHpSlope, 2}}})},
        {"808 Weight", join({band(0, 50, 3.5, 0.8), band(1, 220, -3.5, 1.4), {{kHpOn, 1}, {kHpFreq, 25}, {kHpSlope, 3}, {kLpOn, 1}, {kLpFreq, 9000}, {kLpSlope, 1}}})},
        {"Banjo Sparkle", join({band(1, 180, -2.0, 1.0), band(2, 1000, -2.5, 2.0), band(4, 6500, 2.5, 0.9), {{kHpOn, 1}, {kHpFreq, 110}, {kHpSlope, 1}}})},
        {"Fiddle Smooth", join({band(2, 900, -2.0, 1.5), band(3, 2800, -2.5, 2.5), band(5, 11000, 1.5, 0.7), {{kHpOn, 1}, {kHpFreq, 150}}})},
        {"Slide Guitar Body", join({band(0, 120, 2.0, 0.7), band(2, 400, -2.0, 1.2), band(4, 4000, 2.0, 1.0)})},
        {"Hi-Hat Air", join({band(4, 3500, -2.0, 2.0), band(5, 12000, 3.0, 0.7), {{kHpOn, 1}, {kHpFreq, 400}, {kHpSlope, 3}}})},
        {"Mix Bus Polish", join({band(0, 60, 1.0, 0.7), band(2, 350, -1.0, 0.8), band(5, 14000, 1.5, 0.7), {{kMode, kLinear}}})},
        {"Telephone", join({band(3, 1500, 4.0, 1.0), {{kHpOn, 1}, {kHpFreq, 400}, {kLpOn, 1}, {kLpFreq, 3500}}})},
        {"Custom", {}},
    };
}

} // namespace hem::eq6
