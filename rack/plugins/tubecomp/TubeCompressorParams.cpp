// HEM Tube Compressor - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TubeCompressorParams.h"

namespace hem::tubecomp {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // THRESHOLD 0 dB, DRIVE 0, KNEE HARD = nothing is touched on load (zero rule); RATIO 4:1 is the working number
    p[kThreshold] = lin("Threshold", "dB", -50.0, 0.0, 0.0, 1);
    p[kRatio] = logp("Ratio", ":1", 1.5, 20.0, 4.0, 1);
    p[kAttack] = logp("Attack", "ms", 0.1, 100.0, 10.0, 1);
    p[kRelease] = logp("Release", "ms", 30.0, 2500.0, 200.0, 0);
    p[kKnee] = lin("Knee", "%", 0.0, 100.0, 100.0, 0);          // 0 = SOFT (12 dB knee) .. 100 = HARD
    p[kDrive] = lin("Drive", "", 0.0, 10.0, 0.0, 1);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kPower] = toggle("Power", true);
    p[kBypass] = toggle("Bypass", false);
    p[kCharacter] = list("Character", {"TUBE", "OPTO", "FET"}, kTube);
    p[kOversample] = toggle("Oversample", false);
    p[kAutoGain] = toggle("Auto Gain", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Warm Vocal", {{kThreshold, -24.0}, {kRatio, 3.0}, {kAttack, 8.0}, {kRelease, 250.0}, {kKnee, 40.0}, {kDrive, 2.5}, {kAutoGain, 1.0}}},
        {"Tube Glue Bus", {{kThreshold, -18.0}, {kRatio, 2.0}, {kAttack, 20.0}, {kRelease, 400.0}, {kKnee, 20.0}, {kDrive, 1.5}, {kOversample, 1.0}, {kAutoGain, 1.0}}},
        {"808 Fat Tube", {{kThreshold, -20.0}, {kRatio, 4.0}, {kAttack, 25.0}, {kRelease, 300.0}, {kKnee, 50.0}, {kDrive, 4.0}, {kOversample, 1.0}, {kAutoGain, 1.0}}},
        {"Opto Smooth", {{kThreshold, -22.0}, {kRatio, 3.0}, {kAttack, 10.0}, {kRelease, 600.0}, {kKnee, 30.0}, {kDrive, 1.0}, {kCharacter, kOpto}, {kAutoGain, 1.0}}},
        {"FET Bite", {{kThreshold, -26.0}, {kRatio, 8.0}, {kAttack, 0.3}, {kRelease, 80.0}, {kDrive, 3.0}, {kCharacter, kFet}, {kAutoGain, 1.0}}},
        {"Banjo Snap", {{kThreshold, -22.0}, {kRatio, 4.0}, {kAttack, 15.0}, {kRelease, 120.0}, {kKnee, 60.0}, {kDrive, 1.5}, {kCharacter, kFet}, {kAutoGain, 1.0}}},
        {"Parallel Tube Smash", {{kThreshold, -38.0}, {kRatio, 12.0}, {kAttack, 1.0}, {kRelease, 100.0}, {kDrive, 6.0}, {kMix, 35.0}, {kOversample, 1.0}, {kAutoGain, 1.0}}},
        {"Drive Only (no squeeze)", {{kDrive, 5.0}, {kOversample, 1.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::tubecomp
