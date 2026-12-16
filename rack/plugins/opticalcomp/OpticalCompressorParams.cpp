// HEM Optical Compressor - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "OpticalCompressorParams.h"

namespace hem::opticalcomp {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // THRESHOLD 0 dB + HARD knee = nothing is touched on load (zero rule); 4:1 is the working ratio once it is turned down
    p[kThreshold] = lin("Threshold", "dB", -40.0, 0.0, 0.0, 1);
    p[kRatio] = list("Ratio", {"1.5:1", "2:1", "4:1", "8:1", "12:1"}, 2);
    p[kAttack] = logp("Attack", "ms", 1.0, 300.0, 10.0, 1);
    p[kRelease] = logp("Release", "ms", 10.0, 3000.0, 300.0, 0);
    p[kKnee] = list("Knee", {"SOFT", "MED", "HARD"}, kHard);
    p[kMakeup] = lin("Makeup", "dB", -12.0, 24.0, 0.0, 1);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kMode] = list("Mode", {"CLEAN", "SMOOTH", "VINTAGE"}, kClean);
    p[kSidechain] = list("Sidechain", {"INT", "HPF", "EXT"}, kScInt);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Smooth Vocal", {{kThreshold, -22.0}, {kRatio, 2}, {kAttack, 10.0}, {kRelease, 400.0}, {kKnee, kSoft}, {kMakeup, 6.0}, {kMode, kSmooth}, {kSidechain, kScHpf}}},
        {"Vocal Leveler", {{kThreshold, -26.0}, {kRatio, 1}, {kAttack, 15.0}, {kRelease, 800.0}, {kKnee, kSoft}, {kMakeup, 6.0}, {kMode, kSmooth}}},
        {"Fiddle / Banjo Sustain", {{kThreshold, -24.0}, {kRatio, 2}, {kAttack, 20.0}, {kRelease, 500.0}, {kKnee, kMed}, {kMakeup, 5.0}}},
        {"808 Body", {{kThreshold, -18.0}, {kRatio, 2}, {kAttack, 30.0}, {kRelease, 600.0}, {kKnee, kMed}, {kMakeup, 3.0}}},
        {"Bass Even", {{kThreshold, -20.0}, {kRatio, 3}, {kAttack, 8.0}, {kRelease, 300.0}, {kKnee, kMed}, {kMakeup, 5.0}}},
        {"Vintage Glue", {{kThreshold, -16.0}, {kRatio, 1}, {kAttack, 30.0}, {kRelease, 1000.0}, {kKnee, kSoft}, {kMakeup, 2.0}, {kMode, kVintage}, {kSidechain, kScHpf}}},
        {"Parallel Opto", {{kThreshold, -36.0}, {kRatio, 4}, {kAttack, 5.0}, {kRelease, 300.0}, {kMakeup, 14.0}, {kMix, 40.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::opticalcomp
