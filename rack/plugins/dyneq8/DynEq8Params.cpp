// HEM Dynamic EQ 8 - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq8Params.h"

#include <algorithm>

namespace hem::dyneq8 {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: faders, GAINs, KNEE at 0 and every THRESH at 0 dBFS = nothing changes on load. FREQ, Q, RATIO 2:1,
    // ATTACK 5 ms and RELEASE 100 ms are working numbers.
    p[kInput] = lin("Input", "dB", -24.0, 12.0, 0.0, 1);
    p[kOutput] = lin("Output", "dB", -24.0, 12.0, 0.0, 1);
    p[kActive] = toggle("Active", true);
    p[kBypass] = toggle("Bypass", false);
    p[kMode] = list("Mode", {"DOWNWARD", "UPWARD"}, kDownward);
    p[kDetect] = list("Detect", {"PEAK", "RMS", "EXT KEY"}, 0);
    p[kAttack] = logp("Attack", "ms", 0.1, 100.0, 5.0, 1);
    p[kRelease] = logp("Release", "ms", 10.0, 2000.0, 100.0, 0);
    p[kKnee] = lin("Knee", "dB", 0.0, 12.0, 0.0, 1);
    for (int b = 0; b < 8; ++b) {
        const std::string n = "B" + std::to_string(b + 1) + " ";
        p[bandOn(b)] = toggle(n + "On", true);
        p[bandFreq(b)] = logp(n + "Freq", "Hz", 20.0, 20000.0, kFreqDef[static_cast<std::size_t>(b)], 0);
        p[bandGain(b)] = lin(n + "Gain", "dB", -18.0, 18.0, 0.0, 1);
        p[bandQ(b)] = logp(n + "Q", "", 0.1, 10.0, 1.0, 2);
        p[bandThr(b)] = lin(n + "Thresh", "dB", -60.0, 0.0, 0.0, 1);
        p[bandRatio(b)] = logp(n + "Ratio", ":1", 1.0, 20.0, 2.0, 1);
    }
    return p;
}

std::vector<Preset> presets() {
    // a band that a preset does not use is switched off
    const auto only = [](std::initializer_list<int> keep, std::vector<std::pair<int, double>> v) {
        for (int b = 0; b < 8; ++b)
            if (std::find(keep.begin(), keep.end(), b) == keep.end()) v.push_back({bandOn(b), 0.0});
        return v;
    };
    return {
        {"Init", {}},
        {"Lead Vocal Control", only({2, 5, 6}, {{kAttack, 3.0}, {kRelease, 120.0}, {kKnee, 6.0},
            {bandFreq(2), 280.0}, {bandQ(2), 1.2}, {bandThr(2), -28.0}, {bandRatio(2), 2.5},
            {bandFreq(5), 3200.0}, {bandQ(5), 2.0}, {bandThr(5), -30.0}, {bandRatio(5), 3.0},
            {bandFreq(6), 7000.0}, {bandQ(6), 2.5}, {bandThr(6), -34.0}, {bandRatio(6), 4.0}})},
        {"808 + Kick Balance", only({0, 1, 2}, {{kAttack, 8.0}, {kRelease, 180.0}, {kDetect, 1},
            {bandFreq(0), 45.0}, {bandQ(0), 1.0}, {bandThr(0), -16.0}, {bandRatio(0), 2.5},
            {bandFreq(1), 90.0}, {bandQ(1), 1.4}, {bandThr(1), -18.0}, {bandRatio(1), 3.0},
            {bandFreq(2), 220.0}, {bandQ(2), 1.4}, {bandThr(2), -26.0}, {bandRatio(2), 2.0}})},
        {"Acoustic Slide Tamer", only({3, 5}, {{kAttack, 2.0}, {kRelease, 90.0},
            {bandFreq(3), 700.0}, {bandQ(3), 1.8}, {bandThr(3), -28.0}, {bandRatio(3), 3.0},
            {bandFreq(5), 3000.0}, {bandQ(5), 2.5}, {bandThr(5), -32.0}, {bandRatio(5), 3.0}})},
        {"Bagpipe Drone Smoother", only({4, 5}, {{kAttack, 10.0}, {kRelease, 300.0}, {kDetect, 1}, {kKnee, 8.0},
            {bandFreq(4), 1000.0}, {bandQ(4), 3.0}, {bandThr(4), -26.0}, {bandRatio(4), 2.5},
            {bandFreq(5), 2400.0}, {bandQ(5), 3.0}, {bandThr(5), -28.0}, {bandRatio(5), 3.0}})},
        {"Hi-Hat De-Harsh", only({6, 7}, {{kAttack, 0.5}, {kRelease, 50.0},
            {bandFreq(6), 6500.0}, {bandQ(6), 2.0}, {bandThr(6), -34.0}, {bandRatio(6), 4.0},
            {bandFreq(7), 12000.0}, {bandQ(7), 1.0}, {bandThr(7), -38.0}, {bandRatio(7), 3.0}})},
        {"Mix Bus Gentle", only({1, 3, 6}, {{kAttack, 15.0}, {kRelease, 250.0}, {kDetect, 1}, {kKnee, 10.0},
            {bandFreq(1), 100.0}, {bandQ(1), 0.8}, {bandThr(1), -18.0}, {bandRatio(1), 1.5},
            {bandFreq(3), 500.0}, {bandQ(3), 0.8}, {bandThr(3), -24.0}, {bandRatio(3), 1.5},
            {bandFreq(6), 6000.0}, {bandQ(6), 0.8}, {bandThr(6), -30.0}, {bandRatio(6), 1.5}})},
        {"Key Ducked Vocal Pocket", only({4, 5}, {{kDetect, 2}, {kAttack, 5.0}, {kRelease, 150.0},
            {bandFreq(4), 1500.0}, {bandQ(4), 1.0}, {bandThr(4), -30.0}, {bandRatio(4), 3.0},
            {bandFreq(5), 3000.0}, {bandQ(5), 1.0}, {bandThr(5), -30.0}, {bandRatio(5), 3.0}})},
        {"Custom", {}},
    };
}

} // namespace hem::dyneq8
