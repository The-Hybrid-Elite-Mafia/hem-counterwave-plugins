// HEM V.P.R.A - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VpraParams.h"

namespace hem::vpra {
using namespace hem::rack;

void focusFreqs(int focus, const double custom[5], double out[5]) {
    static constexpr double vocal[5] = {220.0, 400.0, 4000.0, 8000.0, 14000.0};
    static constexpr double music[5] = {120.0, 300.0, 2500.0, 6000.0, 12000.0};
    for (int k = 0; k < 5; ++k) out[k] = focus == kMusic ? music[k] : focus == kCustom ? custom[k] : vocal[k];
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every tone knob and AMOUNT / DRIVE / CENTER at 0, LOW CUT off, DE-RESONATE OFF. Frequencies, Q,
    // WIDTH 100 % and the saturation MIX 100 % are the working numbers.
    p[kResMode] = list("Resonance Mode", {"NARROW", "DYNAMIC", "BROAD"}, kNarrow);
    p[kResFreq] = logp("Resonance Freq", "Hz", 100.0, 10000.0, 2500.0, 0);
    p[kResQ] = logp("Resonance Q", "", 0.5, 10.0, 3.0, 2);
    p[kResAmount] = lin("Resonance Amount", "%", 0.0, 100.0, 0.0, 0);
    p[kLowCut] = logp("Low Cut", "Hz", kLowCutOff, 300.0, kLowCutOff, 0);
    p[kBody] = lin("Body", "dB", -12.0, 12.0, 0.0, 1);
    p[kMud] = lin("Mud Control", "%", 0.0, 100.0, 0.0, 0);
    p[kPresence] = lin("Presence", "dB", -12.0, 12.0, 0.0, 1);
    p[kBrightness] = lin("Brightness", "dB", -12.0, 12.0, 0.0, 1);
    p[kAir] = lin("Air", "dB", -12.0, 12.0, 0.0, 1);
    p[kDeresMode] = list("De-Resonate Mode", {"OFF", "INTELLIGENT", "AGGRESSIVE"}, kDeresOff);
    p[kDeresFreq] = logp("De-Resonate Freq", "Hz", 200.0, 8000.0, 2000.0, 0);
    p[kDeresQ] = logp("De-Resonate Q", "", 2.0, 20.0, 8.0, 1);
    p[kDeresAmount] = lin("De-Resonate Amount", "%", 0.0, 100.0, 0.0, 0);
    p[kSatMode] = list("Saturation Mode", {"CLEAN", "WARM", "RICH"}, kClean);
    p[kSatDrive] = lin("Saturation Drive", "%", 0.0, 100.0, 0.0, 0);
    p[kSatMix] = lin("Saturation Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kFocus] = list("EQ Focus", {"VOCAL", "MUSIC", "CUSTOM"}, kVocal);
    p[kImageMode] = list("Stereo Image", {"MONO", "NATURAL", "WIDE"}, kNaturalImg);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kCenter] = lin("Center", "%", 0.0, 100.0, 0.0, 0);
    p[kProcMode] = list("Processing Mode", {"NATURAL", "MODERN", "AGGRESSIVE"}, kNaturalProc);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kBypass] = toggle("Bypass", false);
    p[kAnalyzerView] = list("Analyzer View", {"LIVE", "AVG", "PEAK"}, kLive);
    p[kMapView] = list("Resonance Map", {"BODY", "PRESENCE", "AIR"}, kMapPresence);
    p[kAnalyzerView].display = p[kMapView].display = true;
    p[kBodyF] = logp("Custom Body Freq", "Hz", 80.0, 600.0, 220.0, 0);
    p[kMudF] = logp("Custom Mud Freq", "Hz", 150.0, 1000.0, 400.0, 0);
    p[kPresF] = logp("Custom Presence Freq", "Hz", 1000.0, 8000.0, 4000.0, 0);
    p[kBrightF] = logp("Custom Brightness Freq", "Hz", 3000.0, 12000.0, 8000.0, 0);
    p[kAirF] = logp("Custom Air Freq", "Hz", 8000.0, 20000.0, 14000.0, 0);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Clean Dry Close-Mic Lead", {{kLowCut, 90.0}, {kMud, 40.0}, {kPresence, 2.5}, {kAir, 2.0}, {kDeresMode, kIntelligent}, {kDeresAmount, 50.0},
                                      {kDeresFreq, 2500.0}}},
        {"Rap Lead Upfront", {{kLowCut, 100.0}, {kBody, 1.5}, {kMud, 50.0}, {kPresence, 4.0}, {kBrightness, 2.0}, {kSatMode, kWarm}, {kSatDrive, 25.0},
                              {kProcMode, kModern}, {kOutput, -1.0}}},
        {"Country Warmth", {{kLowCut, 80.0}, {kBody, 2.5}, {kMud, 25.0}, {kPresence, 1.5}, {kSatMode, kWarm}, {kSatDrive, 30.0}, {kOutput, -1.5}}},
        {"Harsh Note Tamer", {{kResMode, kDynamicRes}, {kResFreq, 3200.0}, {kResQ, 4.0}, {kResAmount, 60.0}, {kDeresMode, kIntelligent},
                              {kDeresAmount, 60.0}, {kDeresFreq, 3000.0}}},
        {"Boxy Room Fix", {{kMud, 70.0}, {kDeresMode, kAggressive}, {kDeresFreq, 700.0}, {kDeresAmount, 60.0}, {kLowCut, 100.0}}},
        {"Air & Shine", {{kAir, 5.0}, {kBrightness, 2.0}, {kResMode, kNarrow}, {kResFreq, 6500.0}, {kResAmount, 30.0}}},
        {"Rich Saturated Lead", {{kSatMode, kRich}, {kSatDrive, 50.0}, {kSatMix, 70.0}, {kPresence, 2.0}, {kOutput, -1.0}}},
        {"Wide Double Bus", {{kImageMode, kWideImg}, {kWidth, 140.0}, {kCenter, 30.0}, {kAir, 2.0}}},
        {"Music Bed Clarity", {{kFocus, kMusic}, {kMud, 40.0}, {kPresence, 2.0}, {kAir, 2.0}}},
        {"Aggressive Modern", {{kProcMode, kAggressiveProc}, {kPresence, 3.0}, {kBrightness, 2.0}, {kMud, 40.0}, {kSatMode, kRich}, {kSatDrive, 30.0},
                               {kOutput, -2.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::vpra
