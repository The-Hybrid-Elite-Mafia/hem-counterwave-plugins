// HEM Stereo Phase Lab - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PhaseLabParams.h"

namespace hem::phaselab {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: BALANCE 0, OUTPUT 0 dB, every switch off. WIDTH 100 % (= the stereo as it is) and MONO BASS 120 Hz
    // (the crossover the switch uses) are the working numbers.
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 1);
    p[kMonoBass] = logp("Mono Bass", "Hz", 20.0, 500.0, 120.0, 0);
    p[kBalance] = lin("Balance", "%", -100.0, 100.0, 0.0, 1);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kMonoBassOn] = toggle("Mono Bass Enable", false);
    p[kMono] = toggle("Mono", false);
    p[kInvertL] = toggle("Invert L", false);
    p[kInvertR] = toggle("Invert R", false);
    p[kSwap] = toggle("Swap L/R", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"808 Mono Lock", {{kMonoBassOn, 1.0}, {kMonoBass, 120.0}}},
        {"Wide Hats", {{kWidth, 150.0}, {kMonoBassOn, 1.0}, {kMonoBass, 200.0}}},
        {"Mix Bus Safe Wide", {{kWidth, 115.0}, {kMonoBassOn, 1.0}, {kMonoBass, 100.0}}},
        {"Narrow Backing", {{kWidth, 60.0}}},
        {"Mono Check", {{kMono, 1.0}}},
        {"Fix Flipped Mic", {{kInvertR, 1.0}}},
        {"Swap Sides", {{kSwap, 1.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::phaselab
