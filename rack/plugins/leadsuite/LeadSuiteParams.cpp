// HEM LeadSuite - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LeadSuiteParams.h"

namespace hem::lead {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: INPUT / OUTPUT / every EQ GAIN 0 dB, GATE off (-80), COMP THRESHOLD 0 dBFS (nothing compressed),
    // DE-ESSER AMOUNT 0, DRIVE 0 = the voice passes unchanged. Frequencies, Q, times and RATIO 2:1 are the working
    // numbers each section needs the moment it is turned up.
    p[kInput] = lin("Input", "dB", -24.0, 24.0, 0.0, 1);
    p[kGateThr] = lin("Gate Threshold", "dB", kGateOff, 0.0, kGateOff, 1);
    p[kGateAttack] = logp("Gate Attack", "ms", 0.1, 50.0, 1.0, 1);
    p[kGateHold] = lin("Gate Hold", "ms", 0.0, 200.0, 50.0, 0);
    p[kGateRelease] = logp("Gate Release", "ms", 10.0, 1000.0, 150.0, 0);
    p[kCompThr] = lin("Comp Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kCompRatio] = logp("Comp Ratio", ":1", 1.1, 12.0, 2.0, 1);
    p[kCompAttack] = logp("Comp Attack", "ms", 0.1, 30.0, 5.0, 1);
    p[kCompRelease] = logp("Comp Release", "ms", 10.0, 300.0, 100.0, 0);
    p[kCompKnee] = list("Comp Knee", {"SOFT", "HARD"}, kSoft);
    const char* names[kBands] = {"LF", "LMF", "MF", "HMF", "HF"};
    const double lo[kBands] = {30, 100, 300, 1000, 3000}, hi[kBands] = {300, 1000, 3000, 8000, 16000};
    const double def[kBands] = {100, 300, 1000, 3000, 10000};
    for (int b = 0; b < kBands; ++b) {
        const std::string n = names[b];
        p[bandOn(b)] = toggle(n + " On", true);
        p[bandFreq(b)] = logp(n + " Freq", "Hz", lo[b], hi[b], def[b], 0);
        p[bandGain(b)] = lin(n + " Gain", "dB", -15.0, 15.0, 0.0, 1);
        p[bandQ(b)] = logp(n + " Q", "", 0.3, 6.0, 0.7, 2);
    }
    p[kDsFreq] = logp("De-Ess Freq", "Hz", 6000.0, 12000.0, 7500.0, 0);
    p[kDsAmount] = lin("De-Ess Amount", "%", 0.0, 100.0, 0.0, 0);
    p[kSatDrive] = lin("Saturation Drive", "%", 0.0, 100.0, 0.0, 0);
    p[kSatMode] = list("Saturation Mode", {"TAPE", "TUBE", "ANALOG", "SOLID"}, kTape);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kBypass] = toggle("Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Rap Lead Upfront", {{kGateThr, -50.0}, {kCompThr, -22.0}, {kCompRatio, 4.0}, {kCompAttack, 3.0}, {kCompRelease, 80.0},
                              {bandGain(0), -2.0}, {bandFreq(1), 300.0}, {bandGain(1), -2.5}, {bandFreq(3), 3500.0}, {bandGain(3), 2.5},
                              {bandGain(4), 2.0}, {kDsAmount, 45.0}, {kSatDrive, 20.0}, {kSatMode, kAnalog}, {kOutput, 9.0}}},
        {"Country Lead Warm", {{kGateThr, -55.0}, {kCompThr, -18.0}, {kCompRatio, 3.0}, {kCompAttack, 8.0}, {kCompRelease, 120.0},
                               {bandGain(0), 1.5}, {bandFreq(2), 800.0}, {bandGain(2), -1.5}, {bandGain(4), 1.5}, {kDsAmount, 30.0},
                               {kSatDrive, 25.0}, {kSatMode, kTube}, {kOutput, 5.0}}},
        {"Clean Dry Close-Mic", {{kGateThr, -60.0}, {kCompThr, -16.0}, {kCompRatio, 2.5}, {bandFreq(0), 80.0}, {bandGain(0), -3.0},
                                 {bandFreq(1), 250.0}, {bandGain(1), -2.0}, {bandGain(3), 1.5}, {kDsAmount, 35.0}, {kOutput, 6.0}}},
        {"Hard Knee Control", {{kCompThr, -24.0}, {kCompRatio, 8.0}, {kCompAttack, 1.0}, {kCompRelease, 60.0}, {kCompKnee, kHard},
                               {kOutput, 10.0}}},
        {"Tape Glue", {{kCompThr, -14.0}, {kCompRatio, 2.0}, {kCompAttack, 15.0}, {kSatDrive, 45.0}, {kSatMode, kTape}, {kOutput, 3.0}}},
        {"Bright Air", {{bandGain(4), 4.0}, {bandFreq(4), 12000.0}, {bandGain(3), 1.5}, {kDsAmount, 55.0}}},
        {"Mud Cut", {{bandFreq(1), 280.0}, {bandGain(1), -4.0}, {bandQ(1), 1.4}, {bandFreq(0), 60.0}, {bandGain(0), -4.0}, {kOutput, 1.0}}},
        {"Gritty Solid State", {{kCompThr, -20.0}, {kCompRatio, 4.0}, {kSatDrive, 55.0}, {kSatMode, kSolid}, {kOutput, 6.0}}},
        {"Noise Gate Tight", {{kGateThr, -40.0}, {kGateAttack, 0.5}, {kGateHold, 20.0}, {kGateRelease, 60.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::lead
