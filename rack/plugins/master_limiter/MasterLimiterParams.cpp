// HEM Master Limiter - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterLimiterParams.h"

namespace hem::mlim {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kThreshold] = lin("Threshold", "dB", -40.0, 0.0, 0.0, 1);
    p[kCeiling] = lin("Ceiling", "dB", -6.0, 0.0, -1.0, 1);
    p[kRelease] = logp("Release", "ms", 25.0, 2000.0, 200.0, 0);
    p[kLookahead] = logp("Lookahead", "ms", 0.1, 10.0, 5.0, 1);
    p[kCharacter] = list("Character", {"CLEAN", "PUNCH", "MODERN", "ANALOG", "AGGRESSIVE"}, 0);
    p[kInGain] = lin("Input Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kOutGain] = lin("Output Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kTruePeak] = toggle("True Peak", true);
    p[kIsp] = toggle("ISP Meters", true);
    p[kDither] = toggle("Dither", false);
    p[kBitDepth] = list("Bit Depth", {"16", "20", "24"}, 2);
    p[kMode] = list("Limiter Mode", {"BRICKWALL", "TRANSPARENT", "LOUD"}, 0);
    p[kOversampling] = list("Oversampling", {"1x", "2x", "4x", "8x"}, 2);
    p[kReleaseMode] = list("Release Mode", {"AUTO", "FAST", "SLOW"}, 0);
    p[kLink] = list("Link", {"L/R", "MID", "SIDE"}, 0);
    p[kIsp].display = true;
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Streaming -1 dBTP", {{kThreshold, -4.0}, {kCeiling, -1.0}, {kMode, kTransparent}}},
        {"Loud Trap Master", {{kThreshold, -8.0}, {kCeiling, -0.3}, {kMode, kLoud}, {kCharacter, kModern}, {kRelease, 120.0}}},
        {"808 Safe", {{kThreshold, -5.0}, {kCeiling, -0.5}, {kRelease, 400.0}, {kLookahead, 8.0}, {kReleaseMode, kSlow}}},
        {"Punchy Drums", {{kThreshold, -6.0}, {kCeiling, -0.5}, {kCharacter, kPunch}, {kRelease, 60.0}, {kReleaseMode, kFast}}},
        {"CD Master 16-bit", {{kThreshold, -6.0}, {kCeiling, -0.3}, {kDither, 1.0}, {kBitDepth, 0.0}}},
        {"Warm Analog", {{kThreshold, -5.0}, {kCeiling, -0.8}, {kCharacter, kAnalog}, {kLink, kMid}}},
    };
}

} // namespace hem::mlim
