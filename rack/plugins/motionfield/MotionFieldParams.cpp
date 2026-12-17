// HEM MotionField - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MotionFieldParams.h"

namespace hem::motionfield {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: WET / DRY 0 (all dry), every amount / depth / send / feedback / offset / damp 0, input faders and OUTPUT
    // 0 dB, ASSIGN NONE, slider 0. Working numbers: delay 1/4 or 375 ms, filters open (HP 20 Hz, LP 20 kHz), mod rate
    // 0.5 Hz, reverb decay 2.5 s and width 100 % (natural stereo), morph range 0-100 %, sensitivity 50, attack 50 ms,
    // release 200 ms. The three ENABLE switches are ON as on the plate (nothing is heard until WET / DRY moves).
    p[kChOn] = toggle("Chorus Enable", true);
    p[kChIn] = lin("Chorus Input Gain", "dB", -24.0, 12.0, 0.0, 1);
    p[kChType] = list("Chorus Type", {"TYPE 1", "TYPE 2"}, kType1);
    p[kChIntensity] = lin("Chorus Intensity", "", 0.0, 100.0, 0.0, 0);
    p[kChWidth] = lin("Chorus Width", "", 0.0, 100.0, 0.0, 0);
    p[kChToDelay] = lin("Chorus To Delay", "", 0.0, 100.0, 0.0, 0);
    p[kDlOn] = toggle("Delay Enable", true);
    p[kDlIn] = lin("Delay Input Gain", "dB", -24.0, 12.0, 0.0, 1);
    p[kDlPing] = toggle("Ping Pong", false);
    p[kDlSync] = toggle("Delay Sync", true);
    p[kDlNote] = list("Delay Time (Sync)", {"1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/1"}, 5);
    p[kDlMs] = logp("Delay Time (ms)", "ms", 1.0, 2000.0, 375.0, 0);
    p[kDlFeedback] = lin("Delay Feedback", "", 0.0, 100.0, 0.0, 0);
    p[kDlHp] = logp("Delay HP", "Hz", 20.0, 2000.0, 20.0, 0);
    p[kDlLp] = logp("Delay LP", "Hz", 2000.0, 20000.0, 20000.0, 0);
    p[kDlModDepth] = lin("Delay Mod Depth", "", 0.0, 100.0, 0.0, 0);
    p[kDlModRate] = logp("Delay Mod Rate", "Hz", 0.1, 10.0, 0.5, 2);
    p[kDlLrOffset] = lin("Delay L/R Offset", "", -100.0, 100.0, 0.0, 0);
    p[kDlModOffset] = lin("Delay Mod Offset", "deg", -180.0, 180.0, 0.0, 0);
    p[kDlToReverb] = lin("Delay To Reverb", "", 0.0, 100.0, 0.0, 0);
    p[kRvOn] = toggle("Reverb Enable", true);
    p[kRvIn] = lin("Reverb Input Gain", "dB", -24.0, 12.0, 0.0, 1);
    p[kRvType] = list("Space Type", {"HUGE", "PLATE"}, kPlate);
    p[kRvDecay] = logp("Reverb Decay", "s", 0.1, 20.0, 2.5, 1);
    p[kRvHp] = logp("Reverb HP", "Hz", 20.0, 2000.0, 20.0, 0);
    p[kRvLp] = logp("Reverb LP", "Hz", 1000.0, 20000.0, 20000.0, 0);
    p[kRvPredelay] = lin("Reverb Predelay", "ms", 0.0, 2000.0, 0.0, 0);
    p[kRvDamp] = lin("Reverb Damp", "", 0.0, 100.0, 0.0, 0);
    p[kRvWidth] = lin("Reverb Width", "%", 0.0, 100.0, 100.0, 0);
    p[kMorphAuto] = toggle("Morph Auto", false);
    p[kAssign] = list("Morph Assign", {"NONE", "Chorus Input", "Chorus Intensity", "Chorus Width", "Chorus To Delay", "Delay Input",
                                       "Delay Feedback", "Delay HP", "Delay LP", "Delay Mod Depth", "Delay Mod Rate", "Delay To Reverb",
                                       "Reverb Input", "Reverb Decay", "Reverb LP", "Reverb Predelay", "Reverb Damp", "Wet / Dry"}, 0);
    p[kRangeMin] = lin("Morph Range Min", "%", 0.0, 100.0, 0.0, 0);
    p[kRangeMax] = lin("Morph Range Max", "%", 0.0, 100.0, 100.0, 0);
    p[kDirection] = list("Morph Direction", {"NORMAL", "INVERT"}, 0);
    p[kMorph] = lin("Morph", "", 0.0, 100.0, 0.0, 0);
    p[kSens] = lin("Morph Sensitivity", "", 0.0, 100.0, 50.0, 0);
    p[kMAttack] = logp("Morph Attack", "ms", 1.0, 1000.0, 50.0, 0);
    p[kMRelease] = logp("Morph Release", "ms", 1.0, 3000.0, 200.0, 0);
    p[kWetDry] = lin("Wet / Dry", "%", 0.0, 100.0, 0.0, 0);
    p[kOutput] = lin("Output", "dB", -12.0, 12.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Ambient Space", {{kChIntensity, 50.0}, {kChWidth, 70.0}, {kChToDelay, 50.0}, {kDlFeedback, 45.0}, {kDlHp, 200.0}, {kDlLp, 8000.0},
                           {kDlModDepth, 30.0}, {kDlLrOffset, 25.0}, {kDlModOffset, 60.0}, {kDlToReverb, 60.0}, {kRvHp, 250.0},
                           {kRvLp, 10000.0}, {kRvPredelay, 20.0}, {kRvDamp, 40.0}, {kRvWidth, 80.0}, {kRvDecay, 3.5},
                           {kAssign, 6}, {kMorph, 55.0}, {kWetDry, 40.0}, {kOutput, -2.0}}},
        {"Vocal Throw", {{kChOn, 0.0}, {kDlNote, 3}, {kDlFeedback, 35.0}, {kDlHp, 300.0}, {kDlLp, 6000.0}, {kDlPing, 1.0}, {kDlToReverb, 40.0},
                         {kRvIn, -12.0}, {kRvDecay, 2.0}, {kRvHp, 300.0}, {kWetDry, 30.0}, {kOutput, -2.0}}},
        {"Banjo Shimmer", {{kChType, kType2}, {kChIntensity, 40.0}, {kChWidth, 90.0}, {kChToDelay, 30.0}, {kDlNote, 2}, {kDlFeedback, 25.0},
                           {kDlLp, 9000.0}, {kRvType, kPlate}, {kRvDecay, 1.8}, {kRvIn, -6.0}, {kWetDry, 35.0}, {kOutput, -2.0}}},
        {"Fiddle Hall", {{kChOn, 0.0}, {kDlOn, 0.0}, {kRvType, kHuge}, {kRvDecay, 4.5}, {kRvPredelay, 40.0}, {kRvDamp, 30.0}, {kRvHp, 150.0},
                         {kWetDry, 30.0}, {kOutput, -2.0}}},
        {"Swell Rider", {{kChIntensity, 30.0}, {kChWidth, 60.0}, {kDlFeedback, 50.0}, {kDlToReverb, 50.0}, {kRvDecay, 6.0}, {kMorphAuto, 1.0},
                         {kAssign, 17}, {kDirection, 1}, {kRangeMin, 10.0}, {kRangeMax, 60.0}, {kSens, 60.0}, {kMAttack, 30.0},
                         {kMRelease, 800.0}, {kOutput, -3.0}}},
        {"Wide Chorus", {{kDlOn, 0.0}, {kRvOn, 0.0}, {kChType, kType2}, {kChIntensity, 60.0}, {kChWidth, 100.0}, {kWetDry, 50.0}}},
        {"Dub Echo", {{kChOn, 0.0}, {kDlPing, 1.0}, {kDlNote, 6}, {kDlFeedback, 70.0}, {kDlHp, 300.0}, {kDlLp, 3500.0}, {kDlModDepth, 20.0},
                      {kDlToReverb, 30.0}, {kRvDecay, 3.0}, {kRvIn, -18.0}, {kWetDry, 35.0}, {kOutput, -3.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::motionfield
