// HEM Tube Preamp - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TubePreampParams.h"

namespace hem::tubepre {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: GAIN, the three tone knobs, OUTPUT, DRIVE and PRESENCE at 0, CLEAN, filters open = the preamp is
    // transparent on load. The tone FREQ knobs and the tube type are working settings.
    p[kGain] = lin("Gain", "dB", -20.0, 40.0, 0.0, 1);
    p[kBass] = lin("Bass", "dB", -12.0, 12.0, 0.0, 1);
    p[kBassFreq] = logp("Bass Freq", "Hz", 30.0, 400.0, 100.0, 0);
    p[kMid] = lin("Mid", "dB", -12.0, 12.0, 0.0, 1);
    p[kMidFreq] = logp("Mid Freq", "Hz", 250.0, 8000.0, 1000.0, 0);
    p[kTreble] = lin("Treble", "dB", -12.0, 12.0, 0.0, 1);
    p[kTrebleFreq] = logp("Treble Freq", "Hz", 4000.0, 16000.0, 8000.0, 0);
    p[kOutput] = lin("Output", "dB", -12.0, 24.0, 0.0, 1);
    p[kTube] = list("Tube Stage", {"12AX7", "12AU7", "6L6"}, k12AX7);
    p[kDrive] = lin("Drive", "", 0.0, 10.0, 0.0, 1);
    p[kCharacter] = list("Character", {"CLEAN", "WARM", "VINTAGE"}, kClean);
    p[kPresence] = lin("Presence", "", 0.0, 10.0, 0.0, 1);
    p[kHpf] = logp("HPF", "Hz", kHpfOff, 160.0, kHpfOff, 0);
    p[kLpf] = logp("LPF", "Hz", 5000.0, kLpfOff, kLpfOff, 0);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Warm Vocal Pre", {{kDrive, 2.5}, {kCharacter, kWarm}, {kBass, -1.5}, {kBassFreq, 120.0}, {kPresence, 3.0}, {kHpf, 80.0}}},
        {"Vintage Vocal Glow", {{kTube, k12AU7}, {kDrive, 4.0}, {kCharacter, kVintage}, {kMid, 1.5}, {kMidFreq, 2500.0}, {kHpf, 90.0}, {kLpf, 14000.0}, {kOutput, 1.0}}},
        {"808 Tube Weight", {{kTube, k6L6}, {kDrive, 3.5}, {kCharacter, kWarm}, {kBass, 3.0}, {kBassFreq, 60.0}, {kMid, -2.0}, {kMidFreq, 400.0}, {kLpf, 9000.0}, {kOutput, 1.0}}},
        {"Banjo Bite", {{kDrive, 3.0}, {kMid, 2.0}, {kMidFreq, 1800.0}, {kTreble, 1.5}, {kHpf, 100.0}}},
        {"Fiddle Silk", {{kTube, k12AU7}, {kDrive, 2.0}, {kCharacter, kWarm}, {kMid, -2.0}, {kMidFreq, 3000.0}, {kTreble, -1.5}, {kTrebleFreq, 10000.0}, {kHpf, 120.0}}},
        {"Harmonica Bullet Mic", {{kGain, 6.0}, {kDrive, 7.0}, {kCharacter, kVintage}, {kMid, 4.0}, {kMidFreq, 1500.0}, {kHpf, 160.0}, {kLpf, 5000.0}, {kOutput, -2.0}}},
        {"Slide Guitar Amp", {{kTube, k6L6}, {kGain, 4.0}, {kDrive, 6.0}, {kBass, 2.0}, {kTreble, 2.0}, {kPresence, 4.0}, {kOutput, -1.0}}},
        {"Mix Bus Warmth", {{kTube, k12AU7}, {kDrive, 1.5}, {kCharacter, kWarm}}},
        {"Custom", {}},
    };
}

} // namespace hem::tubepre
