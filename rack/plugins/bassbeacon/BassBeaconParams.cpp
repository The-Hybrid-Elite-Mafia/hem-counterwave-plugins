// HEM BassBeacon - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BassBeaconParams.h"

namespace hem::bassbeacon {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: INTENSITY sits at the bottom (OFF = nothing added), OUTPUT 0 dB, DRY BASS IN: the sound passes unchanged.
    // FREQUENCY needs a working number: 80 Hz (the plate's setting).
    p[kFrequency] = logp("Frequency", "Hz", 32.0, 256.0, 80.0, 0);
    p[kIntensity] = lin("Intensity", "dB", kIntensityOff, 24.0, kIntensityOff, 1);
    p[kIntensity].offText = "OFF";
    p[kOutput] = lin("Output Gain", "dB", kOutputOff, 0.0, 0.0, 1);
    p[kOutput].offText = "-INF";
    p[kDryBass] = list("Dry Bass", {"IN", "OUT"}, kDryIn);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Bass Enhancement", {{kFrequency, 80.0}, {kIntensity, 4.0}, {kOutput, -2.0}}},
        {"808 On Phones", {{kFrequency, 60.0}, {kIntensity, 0.0}, {kOutput, -2.0}}},
        {"Fodera Growl", {{kFrequency, 110.0}, {kIntensity, -4.0}, {kOutput, -1.0}}},
        {"Kick Knock", {{kFrequency, 70.0}, {kIntensity, -2.0}, {kOutput, -1.5}}},
        {"Small Speaker Sub", {{kFrequency, 90.0}, {kIntensity, 6.0}, {kOutput, -4.0}}},
        {"Harmonics Only", {{kFrequency, 80.0}, {kIntensity, 6.0}, {kDryBass, kDryOut}, {kOutput, -2.0}}},
        {"Subtle Glue", {{kFrequency, 100.0}, {kIntensity, -10.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::bassbeacon
