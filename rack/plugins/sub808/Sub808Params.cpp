// HEM Sub-Bass & 808 Architect - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Sub808Params.h"

namespace hem::sub808 {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kView] = list("View", {"SUB ANALYZER", "WAVEFORM", "HARMONICS", "FUNDAMENTAL", "LEVELS"}, 0);
    p[kView].display = true;
    p[kDrive] = lin("Sub-Harmonic Drive", "dB", -12.0, 24.0, 0.0, 1);
    p[kPunch] = lin("808 Punch", "%", 0.0, 100.0, 0.0, 0);
    p[kTight] = lin("Sub Tightness", "%", 0.0, 100.0, 0.0, 0);
    p[kTrim] = lin("Output Trim", "dB", -12.0, 12.0, 0.0, 1);
    p[kClip] = list("Clip", {"OFF", "SOFT", "HARD"}, 1);
    p[kCharacter] = list("Character", {"CLEAN 808", "SUB BOOM", "ANALOG WEIGHT", "CHEST PUNCH", "CUSTOM"}, 0);
    p[kMonoLock] = toggle("Mono-Lock 120Hz", false);
    p[kDuckOn] = toggle("Duck On", false);
    p[kDuckAmount] = lin("Duck Amount", "dB", 0.0, 12.0, 0.0, 1);
    p[kDuckAttack] = logp("Duck Attack", "ms", 0.1, 30.0, 5.0, 1);
    p[kDuckRelease] = logp("Duck Release", "ms", 10.0, 1000.0, 120.0, 0);
    p[kDuckFreq] = logp("Detect Freq", "Hz", 30.0, 250.0, 60.0, 0);
    p[kPhaseOn] = toggle("Phase Align On", false);
    p[kInvert] = toggle("Invert", false);
    p[kLinkLR] = toggle("Link L+R", true);
    p[kPhaseAngle] = lin("Phase Angle", "deg", 0.0, 180.0, 0.0, 0);
    p[kTrackOn] = toggle("Tracking On", true);
    p[kTrackMode] = list("Tracking Mode", {"AUTO", "MANUAL"}, 0);
    p[kSensitivity] = lin("Tracking Sensitivity", "%", 0.0, 100.0, 50.0, 0);
    p[kManualNote] = logp("Manual Note", "Hz", 25.0, 250.0, 55.0, 1);
    p[kLowCutOn] = toggle("Low-Cut On", true);
    p[kLowCut] = logp("Low-Cut Freq", "Hz", 20.0, 500.0, 20.0, 0);
    p[kHarm2] = lin("2nd Order Harmonics", "%", 0.0, 100.0, 0.0, 0);
    p[kHarmWeight] = lin("Harmonics Weight", "%", 0.0, 100.0, 0.0, 0);
    p[kMixOn] = toggle("Mix Section On", true);
    p[kMix] = lin("Dry/Wet", "%", 0.0, 100.0, 100.0, 0);
    p[kMonoMaker] = lin("Mono-Maker", "%", 0.0, 100.0, 0.0, 0);
    p[kMonoCutoff] = logp("Mono-Maker Cutoff", "Hz", 60.0, 180.0, 120.0, 0);
    p[kOversampling] = list("Oversampling", {"1x", "2x", "4x", "8x"}, 1);
    p[kQuality] = list("Process Quality", {"ECO", "NORMAL", "HIGH", "ULTRA"}, 1);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Clean 808 Glue", {{kDrive, 3.0}, {kPunch, 25.0}, {kTight, 15.0}, {kMonoLock, 1.0}}},
        {"Trap Sub Boom", {{kCharacter, kSubBoom}, {kDrive, 8.0}, {kPunch, 35.0}, {kMonoLock, 1.0}, {kTrim, -2.0}}},
        {"Phone Speaker 808", {{kDrive, 6.0}, {kHarm2, 70.0}, {kHarmWeight, 45.0}, {kLowCut, 35.0}, {kMonoLock, 1.0}}},
        {"Tight Drill Slide", {{kCharacter, kChestPunch}, {kDrive, 5.0}, {kPunch, 55.0}, {kTight, 60.0}, {kMonoLock, 1.0}}},
        {"Analog Weight Bass", {{kCharacter, kAnalogWeight}, {kDrive, 10.0}, {kHarm2, 25.0}, {kHarmWeight, 20.0}, {kTrim, -3.0}}},
        {"Country Trap Sub", {{kDrive, 4.0}, {kPunch, 30.0}, {kTight, 25.0}, {kHarm2, 35.0}, {kHarmWeight, 25.0}, {kMonoMaker, 100.0}, {kMonoCutoff, 140.0}}},
        {"Kick Duck (side-chain)", {{kDuckOn, 1.0}, {kDuckAmount, 9.0}, {kDuckAttack, 2.0}, {kDuckRelease, 150.0}, {kDuckFreq, 55.0}}},
        {"Mono Safe Club", {{kMonoLock, 1.0}, {kMonoMaker, 100.0}, {kMonoCutoff, 160.0}, {kLowCut, 28.0}, {kClip, kClipHard}}},
        {"Custom", {}},
    };
}

} // namespace hem::sub808
