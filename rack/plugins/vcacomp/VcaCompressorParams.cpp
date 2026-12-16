// HEM VCA Compressor - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VcaCompressorParams.h"

namespace hem::vcacomp {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // THRESHOLD 0 dB = nothing is touched on load (zero rule); RATIO 4:1 is the working number once it is turned down
    p[kThreshold] = lin("Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kRatio] = list("Ratio", {"1:1", "1.5:1", "2:1", "4:1", "6:1", "10:1", "20:1"}, 3);
    p[kAttack] = logp("Attack", "ms", 0.1, 30.0, 10.0, 1);
    p[kRelease] = logp("Release", "ms", 10.0, 500.0, 100.0, 0);
    p[kKnee] = lin("Knee", "dB", 0.0, 12.0, 0.0, 1);
    p[kMakeup] = lin("Makeup", "dB", -12.0, 24.0, 0.0, 1);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kMode] = list("Mode", {"CLEAN", "PUNCH", "VINTAGE"}, kClean);
    p[kSidechain] = list("Sidechain", {"INT", "HPF", "EXT"}, kScInt);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Drum Bus Glue", {{kThreshold, -18.0}, {kRatio, 2}, {kAttack, 10.0}, {kRelease, 100.0}, {kKnee, 3.0}, {kMakeup, 3.0}, {kSidechain, kScHpf}}},
        {"Mix Bus 2 dB", {{kThreshold, -14.0}, {kRatio, 1}, {kAttack, 30.0}, {kRelease, 300.0}, {kKnee, 6.0}, {kMakeup, 2.0}, {kSidechain, kScHpf}}},
        {"Vocal Front", {{kThreshold, -24.0}, {kRatio, 3}, {kAttack, 3.0}, {kRelease, 80.0}, {kKnee, 4.0}, {kMakeup, 7.0}}},
        {"808 Steady", {{kThreshold, -18.0}, {kRatio, 3}, {kAttack, 15.0}, {kRelease, 200.0}, {kMakeup, 4.0}}},
        {"Kick Snap", {{kThreshold, -20.0}, {kRatio, 4}, {kAttack, 8.0}, {kRelease, 60.0}, {kMakeup, 4.0}, {kMode, kPunch}}},
        {"Parallel Crush", {{kThreshold, -40.0}, {kRatio, 6}, {kAttack, 0.3}, {kRelease, 50.0}, {kMakeup, 18.0}, {kMix, 30.0}}},
        {"Vintage Bus", {{kThreshold, -16.0}, {kRatio, 2}, {kAttack, 10.0}, {kRelease, 200.0}, {kMakeup, 3.0}, {kMode, kVintage}, {kSidechain, kScHpf}}},
        {"Duck Under Kick (EXT)", {{kThreshold, -30.0}, {kRatio, 4}, {kAttack, 1.0}, {kRelease, 120.0}, {kSidechain, kScExt}}},
        {"Custom", {}},
    };
}

} // namespace hem::vcacomp
