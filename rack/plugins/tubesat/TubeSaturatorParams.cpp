// HEM Analog Tube Saturator - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TubeSaturatorParams.h"

namespace hem::tubesat {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: INPUT / DRIVE / SATURATION / TONE / OUTPUT at 0, MIX 100, filters at their open ends = untouched sound
    p[kInput] = lin("Input", "dB", -24.0, 24.0, 0.0, 1);
    p[kDrive] = lin("Drive", "", 0.0, 10.0, 0.0, 1);
    p[kSaturation] = lin("Saturation", "%", 0.0, 100.0, 0.0, 0);
    p[kTone] = lin("Tone", "dB", -12.0, 12.0, 0.0, 1);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kPower] = toggle("Power", true);
    p[kBypass] = toggle("Bypass", false);
    p[kTubeType] = list("Tube Type", {"12AX7", "12AU7", "ECC83"}, k12AX7);
    p[kMode] = list("Mode", {"OD", "DIST", "FUZZ"}, kOd);
    p[kHpf] = logp("HPF", "Hz", kHpfOff, 1000.0, kHpfOff, 0);
    p[kLpf] = logp("LPF", "Hz", 1000.0, kLpfOff, kLpfOff, 0);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Warm Vocal Glow", {{kDrive, 2.5}, {kSaturation, 30.0}, {kTone, 1.5}, {kMix, 60.0}, {kTubeType, k12AU7}, {kHpf, 80.0}}},
        {"808 Harmonics", {{kDrive, 5.0}, {kSaturation, 60.0}, {kMix, 70.0}, {kTubeType, k12AX7}, {kLpf, 8000.0}}},
        {"Fodera Bass Grit", {{kDrive, 4.0}, {kSaturation, 40.0}, {kTone, -1.5}, {kMix, 55.0}, {kTubeType, kECC83}}},
        {"Banjo Bite", {{kDrive, 3.0}, {kSaturation, 20.0}, {kTone, 2.5}, {kMix, 50.0}, {kHpf, 120.0}}},
        {"Slide Guitar Drive", {{kDrive, 6.0}, {kSaturation, 35.0}, {kTone, 1.0}, {kMode, kDist}, {kHpf, 90.0}, {kLpf, 9000.0}}},
        {"Harmonica Bullet Mic", {{kDrive, 7.0}, {kSaturation, 50.0}, {kMode, kDist}, {kHpf, 300.0}, {kLpf, 4000.0}}},
        {"Drum Bus Warmth", {{kDrive, 2.0}, {kSaturation, 25.0}, {kMix, 40.0}, {kTubeType, k12AU7}}},
        {"Fuzz Riff", {{kDrive, 6.0}, {kSaturation, 70.0}, {kTone, -2.0}, {kMode, kFuzz}, {kHpf, 60.0}, {kLpf, 7000.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::tubesat
