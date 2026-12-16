// HEM Dynamic EQ 6-Band - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq6Params.h"

#include <algorithm>

namespace hem::dyneq6 {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: INPUT / OUTPUT / every GAIN at 0 dB and THRESHOLD at 0 dBFS = nothing changes on load. FREQ, Q,
    // RATIO 2:1, ATTACK 1 ms and RELEASE 100 ms are the plate's working numbers.
    p[kInput] = lin("Input", "dB", -24.0, 24.0, 0.0, 1);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kDyn] = toggle("Dynamics On", true);
    p[kEq] = toggle("EQ On", true);
    p[kBypass] = toggle("Bypass", false);
    p[kMode] = list("Band Shape", {"BELL", "SHELF", "NOTCH"}, kBell);
    for (int b = 0; b < 6; ++b) {
        const std::string n = "Band " + std::to_string(b + 1) + " ";
        p[bandOn(b)] = toggle(n + "On", true);
        p[bandSolo(b)] = toggle(n + "Solo", false);
        p[bandUp(b)] = toggle(n + "Upward", false);
        p[bandFreq(b)] = logp(n + "Freq", "Hz", 20.0, 20000.0, kFreqDef[static_cast<std::size_t>(b)], 0);
        p[bandGain(b)] = lin(n + "Gain", "dB", -18.0, 18.0, 0.0, 1);
        p[bandQ(b)] = logp(n + "Q", "", 0.1, 10.0, 1.0, 2);
    }
    p[kThreshold] = lin("Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kRatio] = logp("Ratio", ":1", 1.0, 8.0, 2.0, 1);
    p[kAttack] = logp("Attack", "ms", 0.1, 100.0, 1.0, 1);
    p[kRelease] = logp("Release", "ms", 10.0, 2000.0, 100.0, 0);
    return p;
}

std::vector<Preset> presets() {
    // a preset arms only the bands it uses (every other band off, so the threshold does not touch them)
    const auto only = [](std::initializer_list<int> keep, std::vector<std::pair<int, double>> v) {
        for (int b = 0; b < 6; ++b)
            if (std::find(keep.begin(), keep.end(), b) == keep.end()) v.push_back({bandOn(b), 0.0});
        return v;
    };
    return {
        {"Init", {}},
        // harsh 3-4 kHz on a bright lead vocal: cut only while it pokes out
        {"Vocal Harshness Tamer", only({3}, {{kThreshold, -30.0}, {kRatio, 3.0}, {kAttack, 2.0}, {kRelease, 120.0}, {bandFreq(3), 3500.0}, {bandQ(3), 2.5}})},
        {"Vocal Mud Control", only({1}, {{kThreshold, -28.0}, {kRatio, 2.5}, {kAttack, 5.0}, {kRelease, 150.0}, {bandFreq(1), 300.0}, {bandQ(1), 1.4}})},
        {"808 Boom Leveler", only({0}, {{kThreshold, -18.0}, {kRatio, 3.0}, {kAttack, 10.0}, {kRelease, 200.0}, {kMode, kShelf}, {bandFreq(0), 60.0}, {bandQ(0), 0.7}})},
        {"Banjo Pick Smoother", only({4}, {{kThreshold, -32.0}, {kRatio, 3.0}, {kAttack, 0.5}, {kRelease, 80.0}, {bandFreq(4), 5500.0}, {bandQ(4), 1.8}})},
        {"Fiddle Squeal Guard", only({3, 4}, {{kThreshold, -30.0}, {kRatio, 4.0}, {kAttack, 1.0}, {kRelease, 90.0}, {bandFreq(3), 2800.0}, {bandQ(3), 3.0}, {bandFreq(4), 5200.0}, {bandQ(4), 3.0}})},
        {"Hi-Hat Fizz Tamer", only({5}, {{kThreshold, -36.0}, {kRatio, 3.0}, {kAttack, 0.5}, {kRelease, 60.0}, {kMode, kShelf}, {bandFreq(5), 9000.0}})},
        {"Harmonica Honk Notch", only({2}, {{kThreshold, -30.0}, {kRatio, 5.0}, {kMode, kNotch}, {bandFreq(2), 1200.0}, {bandQ(2), 2.0}})},
        {"Upward Presence Lift", only({3}, {{kThreshold, -32.0}, {kRatio, 1.5}, {kAttack, 10.0}, {kRelease, 250.0}, {bandUp(3), 1.0}, {bandFreq(3), 3000.0}, {bandQ(3), 0.8}})},
        {"Custom", {}},
    };
}

} // namespace hem::dyneq6
