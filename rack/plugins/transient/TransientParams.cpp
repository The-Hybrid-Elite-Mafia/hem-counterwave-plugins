// HEM Transient Shaper - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TransientParams.h"

namespace hem::trans {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kAttack] = lin("Attack", "dB", -40.0, 40.0, 0.0, 1);
    p[kSustain] = lin("Sustain", "dB", -40.0, 40.0, 0.0, 1);
    p[kSensitivity] = lin("Sensitivity", "%", 0.0, 100.0, 50.0, 0);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kMode] = list("Mode", {"TRANSIENT", "SUSTAIN", "BOTH"}, 2);
    p[kDetection] = list("Detection", {"INT", "EXT"}, 0);
    p[kHpf] = toggle("Detector HPF", false);
    p[kHpfFreq] = logp("HPF Freq", "Hz", 20.0, 400.0, 80.0, 0);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Kick Punch", {{kAttack, 8.0}, {kSustain, -4.0}, {kSensitivity, 60.0}}},
        {"Tight Drums (room off)", {{kAttack, 3.0}, {kSustain, -12.0}, {kSensitivity, 55.0}}},
        {"808 Click Through", {{kAttack, 10.0}, {kSustain, 0.0}, {kMode, kTransient}, {kHpf, 1.0}, {kHpfFreq, 120.0}}},
        {"Banjo Pick Attack", {{kAttack, 6.0}, {kSustain, -3.0}, {kSensitivity, 70.0}, {kHpf, 1.0}, {kHpfFreq, 200.0}}},
        {"Slide Guitar Bloom", {{kAttack, -4.0}, {kSustain, 8.0}, {kSensitivity, 45.0}, {kWidth, 120.0}}},
        {"Hi-Hat Crisp", {{kAttack, 7.0}, {kSustain, -6.0}, {kSensitivity, 80.0}, {kHpf, 1.0}, {kHpfFreq, 400.0}}},
        {"Soften Harsh Plucks", {{kAttack, -8.0}, {kSensitivity, 65.0}, {kMode, kTransient}}},
        {"Parallel Smack", {{kAttack, 14.0}, {kSustain, -6.0}, {kMix, 50.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::trans
