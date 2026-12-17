// HEM StrikeClamp - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StrikeClampParams.h"

namespace hem::strikeclamp {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: INPUT 0, OUTPUT 0, TRIM 0, noise off. ATTACK / RELEASE sit mid-way (4) because the FET dials have no
    // zero; RATIO 4 (the gentlest), MIX 100 % (an insert). COMPRESSION is ON as on the plate: with INPUT 0 nothing
    // under 0 dBFS is touched.
    p[kInput] = lin("Input", "dB", -24.0, 24.0, 0.0, 1);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kMeter] = list("Meter", {"IN", "GR", "OUT"}, kMeterGr);
    p[kMeter].display = true;
    p[kAttack] = lin("Attack", "", 1.0, 7.0, 4.0, 1);
    p[kRatio] = list("Ratio", {"4", "8", "12", "20", "MAX"}, kR4);
    p[kRelease] = lin("Release", "", 1.0, 7.0, 4.0, 1);
    p[kModel] = list("Model", {"MODE A", "MODE B"}, kModeA);
    p[kCompression] = toggle("Compression", true);
    p[kAutoMakeup] = toggle("Auto Makeup", false);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kTrim] = lin("Post-Mix Trim", "dB", -18.0, 18.0, 0.0, 1);
    p[kNoise] = list("Analog Noise", {"OFF", "50 Hz", "60 Hz"}, kNoiseOff);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Punch", {{kInput, 16.0}, {kOutput, -10.0}, {kAttack, 6.0}, {kRelease, 6.0}, {kRatio, kR4}}},
        {"Vocal Grab", {{kInput, 18.0}, {kOutput, -12.0}, {kAttack, 5.0}, {kRelease, 5.0}, {kRatio, kR8}}},
        {"Drum Smash", {{kInput, 20.0}, {kOutput, -14.0}, {kAttack, 7.0}, {kRelease, 7.0}, {kRatio, kRMax}, {kMix, 40.0}}},
        {"808 Clamp", {{kInput, 14.0}, {kOutput, -9.0}, {kAttack, 3.0}, {kRelease, 3.0}, {kRatio, kR12}}},
        {"Banjo Snap", {{kInput, 14.0}, {kOutput, -8.0}, {kAttack, 2.0}, {kRelease, 6.0}, {kRatio, kR4}, {kModel, kModeB}}},
        {"Peak Catch", {{kInput, 10.0}, {kOutput, -6.0}, {kAttack, 7.0}, {kRelease, 5.0}, {kRatio, kR20}, {kModel, kModeB}}},
        {"Auto Even", {{kInput, 16.0}, {kAttack, 5.0}, {kRelease, 5.0}, {kAutoMakeup, 1.0}, {kTrim, -3.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::strikeclamp
