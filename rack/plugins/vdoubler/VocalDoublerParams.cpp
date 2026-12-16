// HEM Vocal Doubler - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VocalDoublerParams.h"

namespace hem::vdoubler {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: MIX 0 (dry), VOICE levels 0 dB, DEPTH / DETUNE / FORMANT / BLEND 0. PAN -60 / +60, OFFSET 20 ms,
    // WIDTH 100 % and RATE 0.5 Hz are the working numbers a double needs the moment MIX comes up.
    p[kVoice1] = lin("Voice 1", "dB", -12.0, 12.0, 0.0, 1);
    p[kVoice2] = lin("Voice 2", "dB", -12.0, 12.0, 0.0, 1);
    p[kSolo1] = toggle("Voice 1 Solo", false);
    p[kMute1] = toggle("Voice 1 Mute", false);
    p[kSolo2] = toggle("Voice 2 Solo", false);
    p[kMute2] = toggle("Voice 2 Mute", false);
    p[kPan1] = lin("Pan 1", "", -100.0, 100.0, -60.0, 0);
    p[kPan2] = lin("Pan 2", "", -100.0, 100.0, 60.0, 0);
    p[kOffset] = lin("Offset", "ms", 0.0, 50.0, 20.0, 1);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 0.0, 0);
    p[kSpread] = toggle("Spread", false);
    p[kPhase] = toggle("Phase Invert", false);
    p[kMode] = list("Mode", {"NATURAL", "WIDE", "OCTAVE", "HARMONY"}, kNatural);
    p[kRate] = logp("Mod Rate", "Hz", 0.1, 10.0, 0.5, 2);
    p[kDepth] = lin("Mod Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kDetune] = lin("Detune", "ct", 0.0, 50.0, 0.0, 1);
    p[kFormant] = lin("Formant", "st", -12.0, 12.0, 0.0, 1);
    p[kBlend] = lin("Formant Blend", "%", 0.0, 100.0, 0.0, 0);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Natural Double", {{kMix, 45.0}, {kOffset, 18.0}, {kDetune, 9.0}, {kDepth, 25.0}, {kRate, 0.6}}},
        {"Tight Studio Double", {{kMix, 40.0}, {kOffset, 10.0}, {kDetune, 6.0}, {kDepth, 15.0}, {kPan1, -45.0}, {kPan2, 45.0}}},
        {"Wide Chorus Vocal", {{kMode, kWide}, {kMix, 50.0}, {kOffset, 22.0}, {kDetune, 14.0}, {kDepth, 45.0}, {kRate, 0.9}, {kWidth, 150.0}, {kSpread, 1.0}}},
        {"Octave Stack", {{kMode, kOctave}, {kMix, 35.0}, {kOffset, 8.0}, {kVoice1, -3.0}, {kVoice2, -9.0}, {kFormant, 0.0}}},
        {"Harmony Pad", {{kMode, kHarmony}, {kMix, 35.0}, {kOffset, 15.0}, {kDetune, 5.0}, {kDepth, 20.0}, {kVoice2, -3.0}}},
        {"Hook Thickener", {{kMix, 60.0}, {kOffset, 25.0}, {kDetune, 12.0}, {kDepth, 30.0}, {kRate, 0.4}, {kWidth, 130.0}}},
        {"Deeper Double", {{kMix, 40.0}, {kOffset, 16.0}, {kDetune, 7.0}, {kFormant, -2.5}, {kBlend, 70.0}}},
        {"Fiddle Section", {{kMix, 55.0}, {kOffset, 30.0}, {kDetune, 16.0}, {kDepth, 40.0}, {kRate, 1.2}, {kSpread, 1.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::vdoubler
