// HEM Reverb - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ReverbParams.h"

namespace hem::reverb {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: MIX / PRE-DELAY / EARLY / MODULATION / OUTPUT at 0, cuts and DAMPING open = nothing changes on load.
    // SIZE 2, DECAY 2 s, DIFFUSION 70 % and WIDTH 100 % are the working numbers the room needs once MIX comes up.
    p[kPreDelay] = lin("Pre-Delay", "ms", 0.0, 200.0, 0.0, 0);
    p[kSize] = logp("Size", "", 0.5, 10.0, 2.0, 2);
    p[kDecay] = logp("Decay", "s", 0.2, 10.0, 2.0, 2);
    p[kDamping] = logp("Damping", "Hz", 1000.0, 20000.0, 20000.0, 0);
    p[kDiffusion] = lin("Diffusion", "%", 0.0, 100.0, 70.0, 0);
    p[kEarly] = lin("Early Reflections", "%", 0.0, 100.0, 0.0, 0);
    p[kModulation] = lin("Modulation", "Hz", 0.0, 2.0, 0.0, 2);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 0.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kAlgorithm] = list("Algorithm", {"HALL", "PLATE", "ROOM", "CHAMBER", "SPRING"}, kHall);
    p[kLowCut] = logp("Low Cut", "Hz", kLowCutOff, 1000.0, kLowCutOff, 0);
    p[kHighCut] = logp("High Cut", "Hz", 4000.0, kHighCutOff, kHighCutOff, 0);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kFreeze] = toggle("Freeze", false);
    p[kBypass] = toggle("Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Plate", {{kAlgorithm, kPlate}, {kPreDelay, 25.0}, {kSize, 1.6}, {kDecay, 1.6}, {kDamping, 9000.0}, {kDiffusion, 80.0}, {kEarly, 20.0}, {kMix, 18.0}, {kLowCut, 200.0}, {kHighCut, 12000.0}}},
        {"Vocal Hall", {{kAlgorithm, kHall}, {kPreDelay, 40.0}, {kSize, 3.0}, {kDecay, 2.4}, {kDamping, 7000.0}, {kDiffusion, 75.0}, {kEarly, 30.0}, {kModulation, 0.4}, {kMix, 16.0}, {kLowCut, 180.0}, {kHighCut, 11000.0}}},
        {"Banjo Room", {{kAlgorithm, kRoom}, {kPreDelay, 8.0}, {kSize, 1.0}, {kDecay, 0.8}, {kDamping, 8000.0}, {kEarly, 55.0}, {kMix, 18.0}, {kLowCut, 150.0}}},
        {"Fiddle Chamber", {{kAlgorithm, kChamber}, {kPreDelay, 18.0}, {kSize, 2.2}, {kDecay, 1.8}, {kDamping, 8500.0}, {kEarly, 40.0}, {kModulation, 0.3}, {kMix, 20.0}, {kLowCut, 160.0}}},
        {"Slide Guitar Spring", {{kAlgorithm, kSpring}, {kSize, 2.0}, {kDecay, 2.0}, {kDamping, 5000.0}, {kMix, 22.0}, {kLowCut, 120.0}, {kHighCut, 9000.0}}},
        {"Harmonica Small Room", {{kAlgorithm, kRoom}, {kPreDelay, 5.0}, {kSize, 0.7}, {kDecay, 0.6}, {kDamping, 6000.0}, {kEarly, 60.0}, {kMix, 15.0}, {kLowCut, 250.0}}},
        {"Hi-Hat Short Plate", {{kAlgorithm, kPlate}, {kSize, 0.8}, {kDecay, 0.7}, {kDamping, 12000.0}, {kMix, 12.0}, {kLowCut, 600.0}}},
        {"Big Hall Throw", {{kAlgorithm, kHall}, {kPreDelay, 80.0}, {kSize, 7.0}, {kDecay, 5.5}, {kDamping, 6000.0}, {kDiffusion, 85.0}, {kModulation, 0.6}, {kMix, 30.0}, {kLowCut, 250.0}, {kWidth, 140.0}}},
        {"Ambient Freeze Pad", {{kAlgorithm, kHall}, {kSize, 8.0}, {kDecay, 9.0}, {kDamping, 5000.0}, {kDiffusion, 90.0}, {kModulation, 0.8}, {kMix, 40.0}, {kLowCut, 150.0}, {kWidth, 160.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::reverb
