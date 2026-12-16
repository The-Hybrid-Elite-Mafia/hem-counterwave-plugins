// HEM Tape Saturator - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TapeParams.h"

namespace hem::tape {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kDrive] = lin("Drive", "%", 0.0, 100.0, 50.0, 0);
    p[kBias] = lin("Bias", "", -12.0, 12.0, 0.0, 1);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kTapeType] = list("Tape Type", {"A 456", "GP9", "QTR"}, kGP9);
    p[kSpeed] = list("Speed", {"7.5 IPS", "15 IPS"}, kIps15);
    p[kFormula] = list("Tape Formula", {"CLEAN", "WARM", "THICK"}, kWarm);
    p[kHfRolloff] = logp("HF Rolloff", "Hz", 2000.0, 20000.0, 16000.0, 0);
    p[kWow] = lin("Wow & Flutter", "%", 0.0, 100.0, 0.0, 0);
    p[kTapeIn] = toggle("Tape", true);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Mix Bus Glue (GP9 15)", {{kDrive, 45.0}, {kTapeType, kGP9}, {kSpeed, kIps15}, {kFormula, kClean}, {kHfRolloff, 18000.0}}},
        {"Warm Vocal Tape", {{kDrive, 55.0}, {kBias, 2.0}, {kTapeType, kA456}, {kSpeed, kIps15}, {kFormula, kWarm}, {kHfRolloff, 14000.0}, {kMix, 80.0}}},
        {"808 Thick Tape", {{kDrive, 70.0}, {kTapeType, kA456}, {kSpeed, kIps75}, {kFormula, kThick}, {kHfRolloff, 12000.0}, {kOutput, -2.0}}},
        {"Drum Bus Smash", {{kDrive, 85.0}, {kBias, -4.0}, {kTapeType, kA456}, {kSpeed, kIps15}, {kFormula, kThick}, {kMix, 60.0}, {kOutput, -3.0}}},
        {"Banjo + Fiddle Sheen", {{kDrive, 40.0}, {kBias, -2.0}, {kTapeType, kGP9}, {kSpeed, kIps15}, {kFormula, kClean}, {kHfRolloff, 20000.0}}},
        {"Lo-Fi Cassette Wobble", {{kDrive, 65.0}, {kBias, 6.0}, {kTapeType, kQTR}, {kSpeed, kIps75}, {kFormula, kWarm}, {kHfRolloff, 6000.0}, {kWow, 60.0}}},
        {"Old Country Reel", {{kDrive, 55.0}, {kBias, 3.0}, {kTapeType, kQTR}, {kSpeed, kIps75}, {kFormula, kWarm}, {kHfRolloff, 9000.0}, {kWow, 20.0}}},
        {"Master Tape Polish", {{kDrive, 35.0}, {kTapeType, kGP9}, {kSpeed, kIps15}, {kFormula, kClean}, {kHfRolloff, 20000.0}, {kMix, 50.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::tape
