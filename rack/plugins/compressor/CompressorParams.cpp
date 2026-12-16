// HEM Compressor - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "CompressorParams.h"

namespace hem::compressor {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kThreshold] = lin("Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kRatio] = list("Ratio", {"1:1", "2:1", "4:1", "8:1", "12:1", "20:1", "inf:1"}, 2);
    p[kAttack] = logp("Attack", "ms", 0.1, 100.0, 10.0, 1);
    p[kRelease] = logp("Release", "ms", 10.0, 2000.0, 100.0, 0);
    p[kKnee] = lin("Knee", "dB", 0.0, 12.0, 0.0, 1);
    p[kMakeup] = lin("Makeup", "dB", 0.0, 24.0, 0.0, 1);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kMode] = list("Mode", {"CLEAN", "PUNCH", "VINTAGE"}, kClean);
    p[kSidechain] = list("Sidechain", {"OFF", "HPF", "EXT"}, kScOff);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Level", {{kThreshold, -22.0}, {kRatio, 2}, {kAttack, 8.0}, {kRelease, 120.0}, {kKnee, 6.0}, {kMakeup, 5.0}, {kSidechain, kScHpf}}},
        {"Vocal Aggressive", {{kThreshold, -28.0}, {kRatio, 3}, {kAttack, 3.0}, {kRelease, 80.0}, {kKnee, 3.0}, {kMakeup, 9.0}, {kMode, kPunch}}},
        {"808 Control", {{kThreshold, -16.0}, {kRatio, 2}, {kAttack, 20.0}, {kRelease, 200.0}, {kKnee, 6.0}, {kMakeup, 3.0}}},
        {"Hi-Hat Tamer", {{kThreshold, -20.0}, {kRatio, 3}, {kAttack, 0.3}, {kRelease, 40.0}, {kMakeup, 2.0}}},
        {"Drum Bus Punch", {{kThreshold, -18.0}, {kRatio, 2}, {kAttack, 15.0}, {kRelease, 90.0}, {kMakeup, 4.0}, {kMix, 70.0}, {kMode, kPunch}}},
        {"Banjo / Guitar Pluck Even", {{kThreshold, -24.0}, {kRatio, 2}, {kAttack, 5.0}, {kRelease, 150.0}, {kKnee, 6.0}, {kMakeup, 4.0}, {kMode, kVintage}}},
        {"Parallel Smash", {{kThreshold, -40.0}, {kRatio, 5}, {kAttack, 1.0}, {kRelease, 60.0}, {kMakeup, 18.0}, {kMix, 35.0}}},
        {"Brickwall Catch", {{kThreshold, -6.0}, {kRatio, 6}, {kAttack, 0.1}, {kRelease, 50.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::compressor
