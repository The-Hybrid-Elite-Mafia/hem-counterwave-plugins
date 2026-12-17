// HEM VoicePress - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VoicePressParams.h"

namespace hem::voicepress {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: GATE at the bottom = OFF, COMPRESSION 0 = off; OUTPUT CEILING -1 dBFS is the working safety number
    // (a normal track never reaches it). The three stages are switched IN as on the plate's signal path.
    p[kGate] = lin("Gate", "dB", kGateOff, 0.0, kGateOff, 1);
    p[kGate].offText = "OFF";
    p[kComp] = lin("Compression", "dB", -30.0, 0.0, 0.0, 1);
    p[kCeiling] = lin("Output Ceiling", "dB", -12.0, 0.0, -1.0, 1);
    p[kLink] = toggle("Comp + Ceiling Link", false);
    p[kGateOn] = toggle("Gate In", true);
    p[kCompOn] = toggle("Compress In", true);
    p[kLimitOn] = toggle("Limit In", true);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Control", {{kGate, -32.0}, {kComp, -12.0}, {kCeiling, -1.0}}},
        {"Rap Lead", {{kGate, -36.0}, {kComp, -18.0}, {kCeiling, -1.0}, {kLink, 1.0}}},
        {"Soft Ballad", {{kGate, -45.0}, {kComp, -8.0}, {kCeiling, -2.0}}},
        {"Podcast Voice", {{kGate, -40.0}, {kComp, -16.0}, {kCeiling, -3.0}, {kLink, 1.0}}},
        {"Doubles Tight", {{kGate, -28.0}, {kComp, -20.0}, {kCeiling, -6.0}}},
        {"Ad-lib Punch", {{kGate, -30.0}, {kComp, -14.0}, {kCeiling, -1.0}, {kLink, 1.0}}},
        {"Gate Only", {{kGate, -35.0}, {kCompOn, 0.0}, {kLimitOn, 0.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::voicepress
