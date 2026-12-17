// HEM ImpactCrown - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactCrownParams.h"

namespace hem::impactcrown {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every amount, INPUT, DRIVE and OUTPUT ATTENUATION at 0; working values: NOTE G1, SENSITIVITY MED,
    // OUTPUT PEAK ceiling -1.0 dBFS, the band ENABLEs on (so turning an amount up is heard at once)
    p[kInput] = lin("Input Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kSens] = list("Sensitivity", {"LOW", "MED", "HIGH"}, kSensMed);
    p[kLowOn] = toggle("Low Enable", true);
    p[kLow] = lin("Low", "", 0.0, 100.0, 0.0, 0);
    p[kNote] = list("Low Note", {"D1", "D#1", "E1", "F1", "F#1", "G1", "G#1", "A1", "A#1", "B1", "C2", "C#2", "D2", "D#2"}, kDefaultNote);
    p[kBodyOn] = toggle("Body Enable", true);
    p[kBody] = lin("Body", "", 0.0, 100.0, 0.0, 0);
    p[kEnhOn] = toggle("Enhance Enable", true);
    p[kEnhance] = lin("Enhance", "", 0.0, 100.0, 0.0, 0);
    p[kHighOn] = toggle("High Enable", true);
    p[kHigh] = lin("High", "", 0.0, 100.0, 0.0, 0);
    p[kFocus] = lin("Focus", "", 0.0, 100.0, 0.0, 0);
    p[kPunch] = lin("Dynamic Punch", "", 0.0, 100.0, 0.0, 0);
    p[kImage] = lin("Stereo Image", "", 0.0, 100.0, 0.0, 0);
    p[kDrive] = lin("Drive Gain", "dB", 0.0, 24.0, 0.0, 1);
    p[kFinal] = list("Final Stage", {"CLIP", "LIMIT"}, kLimit);
    p[kCeiling] = lin("Output Peak", "dB", -20.0, 6.0, -1.0, 1);
    p[kOutAtt] = lin("Output Attenuation", "dB", -24.0, 0.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Crown Master", {{kLow, 30.0}, {kBody, 15.0}, {kEnhance, 30.0}, {kHigh, 25.0}, {kPunch, 25.0}, {kImage, 15.0}, {kDrive, 4.0}}},
        {"808 Weight", {{kLow, 60.0}, {kNote, 5.0}, {kPunch, 35.0}, {kDrive, 3.0}}},
        {"Banjo Sparkle", {{kEnhance, 45.0}, {kHigh, 30.0}, {kFocus, 20.0}, {kDrive, 2.0}}},
        {"Vocal Forward", {{kFocus, 40.0}, {kEnhance, 25.0}, {kBody, 10.0}, {kDrive, 2.0}}},
        {"Wide Hook", {{kImage, 50.0}, {kHigh, 20.0}, {kDrive, 2.0}}},
        {"Loud + Clipped", {{kDrive, 8.0}, {kFinal, kClip}, {kCeiling, -0.5}, {kPunch, 30.0}}},
        {"Trap Knock", {{kLow, 45.0}, {kNote, 7.0}, {kPunch, 55.0}, {kHigh, 20.0}, {kDrive, 5.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::impactcrown
