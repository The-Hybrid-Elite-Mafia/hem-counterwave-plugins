// HEM ImpactGuide - parameter table, presets, focus weighting.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactGuideParams.h"
#include "dsp/Biquad.h"

namespace hem::impactguide {
using namespace hem::rack;

double focusDb(double f, double fc, double gainDb, int shape) {
    if (gainDb == 0.0) return 0.0;
    using namespace hem::dsp;
    const Proto p = shape == kLowShelf ? proto::lowShelf(gainDb, 0.7071) : shape == kHighShelf ? proto::highShelf(gainDb, 0.7071) : proto::peak(gainDb, 0.8);
    return 10.0 * std::log10(p.mag2(f / fc));
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: THRESHOLD 0 = NO PROCESSING, FOCUS GAIN 0, TILT 0, OUTPUT 0; working values: FOCUS 2.5 kHz, SPEED 50
    // (50 ms), KNEE MED, WET 100 %
    p[kThreshold] = lin("Threshold", "dB", -36.0, 0.0, 0.0, 1);
    p[kFocusFreq] = logp("Focus Frequency", "Hz", 20.0, 20000.0, 2500.0, 0);
    p[kFocusGain] = lin("Focus Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kFocusShape] = list("Focus Shape", {"BELL", "LOW SHELF", "HIGH SHELF"}, kBell);
    p[kTilt] = lin("Tilt", "", -100.0, 100.0, 0.0, 0);
    p[kSpeed] = lin("Speed", "", 0.0, 100.0, 50.0, 0);
    p[kKnee] = list("Knee", {"HARD", "MED", "SOFT"}, kMed);
    p[kMix] = lin("Wet / Dry", "%", 0.0, 100.0, 100.0, 0);
    p[kOutput] = lin("Output Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kAutoGain] = toggle("Auto Gain", false);
    p[kMode] = list("Mode", {"QUALITY", "LOW LATENCY"}, kQuality);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Tame Harsh Vocal", {{kThreshold, -12.0}, {kFocusFreq, 3500.0}, {kFocusGain, 6.0}, {kSpeed, 70.0}}},
        {"Banjo Ring Control", {{kThreshold, -9.0}, {kFocusFreq, 2000.0}, {kFocusGain, 4.0}, {kKnee, kSoft}}},
        {"Fiddle Squeal", {{kThreshold, -10.0}, {kFocusFreq, 4500.0}, {kFocusGain, 6.0}, {kSpeed, 80.0}}},
        {"Smooth Master", {{kThreshold, -6.0}, {kKnee, kSoft}, {kSpeed, 40.0}, {kMix, 70.0}, {kAutoGain, 1.0}}},
        {"Boomy Low Mids", {{kThreshold, -10.0}, {kFocusFreq, 300.0}, {kFocusGain, 8.0}, {kFocusShape, kBell}, {kSpeed, 30.0}}},
        {"De-Harsh Highs", {{kThreshold, -12.0}, {kFocusFreq, 6000.0}, {kFocusGain, 8.0}, {kFocusShape, kHighShelf}, {kTilt, -30.0}}},
        {"Live Low Latency", {{kThreshold, -9.0}, {kMode, kLowLatency}, {kSpeed, 75.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::impactguide
