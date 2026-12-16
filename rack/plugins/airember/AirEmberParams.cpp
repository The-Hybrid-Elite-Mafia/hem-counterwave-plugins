// HEM AirEmber - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AirEmberParams.h"

namespace hem::airember {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: INPUT / OUTPUT 0 dB, EXCITATION 0, NOISE LEVEL 0 and NOISE / HUM off: the sound passes unchanged
    p[kInput] = lin("Input", "dB", -18.0, 18.0, 0.0, 1);
    p[kAmount] = lin("Excitation Mix", "", 0.0, 10.0, 0.0, 1);
    p[kOutput] = lin("Output", "dB", -18.0, 18.0, 0.0, 1);
    p[kVuSource] = list("VU Source", {"INPUT", "EXCITATION", "OUTPUT"}, kVuOutput);
    p[kVuSource].display = true;
    p[kCalibration] = lin("VU Calibration", "dB", -12.0, 12.0, 0.0, 1);
    p[kCalibration].display = true;
    p[kRouting] = list("Routing Mode", {"TONE PASS", "BLEND A", "BLEND B", "EFFECT ONLY"}, kTonePass);
    p[kNoiseLevel] = lin("Noise Level", "", 0.0, 10.0, 0.0, 1);
    p[kNoiseOn] = toggle("Noise", false);
    p[kHum] = list("Hum", {"OFF", "50 Hz", "60 Hz"}, kHumOff);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Smooth", {{kAmount, 4.5}, {kRouting, kBlendA}}},
        {"Vocal Presence", {{kAmount, 6.0}, {kRouting, kTonePass}}},
        {"Air & Sparkle", {{kAmount, 7.0}, {kRouting, kBlendB}, {kOutput, -1.0}}},
        {"Banjo Bite", {{kAmount, 5.0}, {kRouting, kBlendB}}},
        {"Fiddle Glow", {{kAmount, 4.0}, {kRouting, kBlendA}}},
        {"Hi-Hat Shine", {{kAmount, 6.5}, {kRouting, kBlendB}, {kOutput, -1.5}}},
        {"Aux Exciter Return", {{kAmount, 8.0}, {kRouting, kEffectOnly}}},
        {"Vintage Tape Air", {{kAmount, 3.5}, {kRouting, kBlendA}, {kNoiseOn, 1.0}, {kNoiseLevel, 2.0}}},
        {"Old Console Hum", {{kAmount, 3.0}, {kHum, kHum60}, {kNoiseLevel, 2.5}}},
        {"Custom", {}},
    };
}

} // namespace hem::airember
