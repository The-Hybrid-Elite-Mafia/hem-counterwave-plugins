// HEM EmberStrip - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EmberStripParams.h"

namespace hem::emberstrip {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: SENSITIVITY / DRIVE / every EQ gain / EXPAND / COMPRESS / OUTPUT at 0, HP off: the strip passes the
    // sound unchanged. Working numbers: MID FREQ 1.2 kHz, the VU's CALIBRATION -18 dBFS = 0 VU.
    p[kPolarity] = toggle("Polarity", false);
    p[kHp] = list("High Pass", {"OFF", "60", "110"}, kHpOff);
    p[kSensitivity] = lin("Sensitivity", "dB", -12.0, 12.0, 0.0, 1);
    p[kDrive] = lin("Drive", "", 0.0, 100.0, 0.0, 0);
    p[kBass] = lin("Bass Shelf", "dB", -12.0, 12.0, 0.0, 1);
    p[kBassShape] = list("Bass Shape", {"SHELF", "BELL"}, kShelf);
    p[kMidFreq] = logp("Mid Freq", "Hz", 100.0, 5000.0, 1200.0, 0);
    p[kMidGain] = lin("Mid Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kHigh] = lin("High Shelf", "dB", -12.0, 12.0, 0.0, 1);
    p[kHighShape] = list("High Shape", {"SHELF", "BELL"}, kShelf);
    p[kExpand] = lin("Expand", "", 0.0, 100.0, 0.0, 0);
    p[kExpMode] = list("Expand Mode", {"GATE", "EXPAND"}, kExpandMode);
    p[kCompress] = lin("Compress", "", 0.0, 100.0, 0.0, 0);
    p[kAggressive] = toggle("Aggressive", false);
    p[kOrder] = list("Signal Path", {"EQ > DYNAMICS", "DYNAMICS > EQ"}, kEqFirst);
    p[kCalibration] = lin("VU Calibration", "dBFS", -24.0, -6.0, -18.0, 1);
    p[kOutput] = lin("Output", "dB", -48.0, 12.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Warmth", {{kHp, kHp110}, {kDrive, 35.0}, {kBass, -2.0}, {kMidFreq, 2500.0}, {kMidGain, 2.0}, {kHigh, 3.0}, {kCompress, 45.0}}},
        {"Banjo Bite", {{kHp, kHp110}, {kDrive, 25.0}, {kMidFreq, 900.0}, {kMidGain, -2.5}, {kHigh, 2.0}, {kCompress, 35.0}, {kAggressive, 1.0}}},
        {"808 Glow", {{kDrive, 55.0}, {kSensitivity, 3.0}, {kBass, 2.0}, {kBassShape, kBell}, {kCompress, 30.0}, {kOutput, -3.0}}},
        {"Fiddle Smooth", {{kHp, kHp60}, {kDrive, 20.0}, {kMidFreq, 3500.0}, {kMidGain, -3.0}, {kHigh, 1.5}, {kCompress, 30.0}}},
        {"Drum Room Gate", {{kExpand, 60.0}, {kExpMode, kGate}, {kDrive, 30.0}, {kCompress, 40.0}, {kAggressive, 1.0}}},
        {"Hi-Hat Tame", {{kHp, kHp110}, {kHigh, -3.0}, {kHighShape, kBell}, {kExpand, 40.0}}},
        {"Hot Tape Strip", {{kSensitivity, 6.0}, {kDrive, 70.0}, {kOrder, kDynFirst}, {kCompress, 50.0}, {kOutput, -6.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::emberstrip
