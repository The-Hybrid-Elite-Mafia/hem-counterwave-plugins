// HEM HitContour - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HitContourParams.h"

namespace hem::hitcontour {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: both AMOUNTs 0 = no shaping, OUTPUT 0; SENSITIVITY 50, the DURATIONs and MIX 100 are working values
    p[kAtkAmount] = lin("Attack Amount", "", -100.0, 100.0, 0.0, 0);
    p[kAtkSens] = lin("Attack Sensitivity", "", 0.0, 100.0, 50.0, 0);
    p[kAtkShape] = list("Attack Shape", {"NEEDLE", "NAIL", "BLUNT"}, kNail);
    p[kAtkDuration] = logp("Attack Duration", "ms", 0.5, 500.0, 25.0, 1);
    p[kSusAmount] = lin("Sustain Amount", "", -100.0, 100.0, 0.0, 0);
    p[kSusSens] = lin("Sustain Sensitivity", "", 0.0, 100.0, 50.0, 0);
    p[kSusShape] = list("Sustain Shape", {"LINEAR", "NONLINEAR", "SOFT LINEAR"}, kLinear);
    p[kSusDuration] = logp("Sustain Duration", "ms", 30.0, 1000.0, 200.0, 0);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kGuard] = list("Guard", {"OFF", "CLIP", "LIMIT"}, kGuardClip);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"808 Punch", {{kAtkAmount, 45.0}, {kAtkDuration, 30.0}, {kSusAmount, 10.0}, {kOutput, -3.0}, {kGuard, kGuardLimit}}},
        {"Hi-Hat Snap", {{kAtkAmount, 60.0}, {kAtkShape, kNeedle}, {kAtkDuration, 5.0}, {kSusAmount, -30.0}, {kSusDuration, 80.0}, {kOutput, -4.0}}},
        {"Banjo Pick", {{kAtkAmount, 35.0}, {kAtkShape, kNeedle}, {kAtkDuration, 8.0}, {kOutput, -3.0}}},
        {"Tighten Room", {{kSusAmount, -60.0}, {kSusShape, kSoftLinear}, {kSusDuration, 300.0}}},
        {"Soften Hits", {{kAtkAmount, -50.0}, {kAtkShape, kBlunt}, {kAtkDuration, 40.0}}},
        {"Fat Sustain", {{kSusAmount, 50.0}, {kSusShape, kNonLinear}, {kSusDuration, 400.0}, {kOutput, -6.0}, {kGuard, kGuardLimit}}},
        {"Parallel Smack", {{kAtkAmount, 80.0}, {kMix, 50.0}, {kOutput, -3.0}, {kGuard, kGuardLimit}}},
        {"Custom", {}},
    };
}

} // namespace hem::hitcontour
