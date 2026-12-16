// HEM MixBond - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MixBondParams.h"

namespace hem::mixbond {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kThreshold] = lin("Threshold", "dB", -15.0, 15.0, 0.0, 1);
    p[kMakeup] = lin("Makeup", "dB", -5.0, 15.0, 0.0, 1);
    p[kAttack] = list("Attack", {"0.1", "0.3", "1", "3", "10", "30"}, 3);
    p[kRelease] = list("Release", {"0.1", "0.3", "0.6", "1.2", "AUTO"}, 4);
    p[kRatio] = list("Ratio", {"2", "4", "10"}, 1);
    p[kScHpf] = toggle("Sidechain HP", false);
    p[kScHpfFreq] = logp("Sidechain HP Freq", "Hz", 20.0, 500.0, 100.0, 0);
    p[kExtSc] = toggle("External SC", false);
    p[kFadeTime] = logp("Fade Timer", "s", 1.0, 60.0, 10.0, 1);
    p[kFade] = toggle("Fade", false);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kTrim] = lin("Output Trim", "dB", -18.0, 18.0, 0.0, 1);
    p[kAnalog] = toggle("Analog", false);
    p[kCompIn] = toggle("Comp In", true);
    p[kMasterBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Glue", {{kThreshold, -6.2}, {kMakeup, 4.0}, {kAttack, 3}, {kRelease, kRelAuto}, {kRatio, 1}, {kScHpf, 1.0}, {kScHpfFreq, 100.0}, {kMix, 70.0}}},
        {"Mix Bus 2:1 Gentle", {{kThreshold, -4.0}, {kMakeup, 2.0}, {kAttack, 4}, {kRelease, kRelAuto}, {kRatio, 0}, {kScHpf, 1.0}, {kScHpfFreq, 80.0}}},
        {"Trap Drum Bus Smash", {{kThreshold, -12.0}, {kMakeup, 8.0}, {kAttack, 4}, {kRelease, kRel01}, {kRatio, 2}, {kMix, 50.0}}},
        {"808 + Kick Lock", {{kThreshold, -5.0}, {kMakeup, 3.0}, {kAttack, 5}, {kRelease, kRel03}, {kRatio, 1}, {kScHpf, 1.0}, {kScHpfFreq, 60.0}}},
        {"Country Trap Master Glue", {{kThreshold, -3.0}, {kMakeup, 1.5}, {kAttack, 5}, {kRelease, kRelAuto}, {kRatio, 0}, {kScHpf, 1.0}, {kScHpfFreq, 120.0}}},
        {"Acoustic Bus Breathe", {{kThreshold, -4.0}, {kMakeup, 2.0}, {kAttack, 5}, {kRelease, kRel06}, {kRatio, 0}, {kMix, 80.0}}},
        {"Radio Pump", {{kThreshold, -14.0}, {kMakeup, 10.0}, {kAttack, 2}, {kRelease, kRel01}, {kRatio, 2}}},
        {"End-of-Song Fade 20 s", {{kFadeTime, 20.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::mixbond
