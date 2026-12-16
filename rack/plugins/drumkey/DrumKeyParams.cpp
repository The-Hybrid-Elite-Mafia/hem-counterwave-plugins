// HEM DrumKey - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DrumKeyParams.h"

namespace hem::drumkey {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: FORMANT SHIFT 0 cents, PROCESSED TRIM 0 dB, FULL OUTPUT 0 dB: the drum passes unchanged (only delayed).
    // Working numbers from the plate: focus 98 - 988 Hz, THRESHOLD -24 dBFS, SPEED 28 ms, QUALITY.
    p[kFocusLo] = logp("Focus Low", "Hz", 20.0, 2000.0, 98.0, 0);
    p[kFocusHi] = logp("Focus High", "Hz", 100.0, 20000.0, 988.0, 0);
    p[kMonitor] = toggle("Monitor", false);
    p[kThreshold] = lin("Threshold", "dB", -70.0, 0.0, -24.0, 1);
    p[kShift] = lin("Formant Shift", "cents", -1200.0, 1200.0, 0.0, 0);
    p[kSpeed] = lin("Speed", "ms", 15.0, 50.0, 28.0, 0);
    p[kTrim] = lin("Processed Trim", "dB", -6.0, 6.0, 0.0, 1);
    p[kOutput] = lin("Full Output", "dB", -24.0, 12.0, 0.0, 1);
    p[kMode] = list("Mode", {"QUALITY", "LOW LATENCY"}, kQuality);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Studio Clean", {{kShift, 200.0}}},
        {"Kick Down A Tone", {{kFocusLo, 40.0}, {kFocusHi, 200.0}, {kShift, -200.0}, {kThreshold, -30.0}}},
        {"808 Up A Fifth", {{kFocusLo, 30.0}, {kFocusHi, 300.0}, {kShift, 700.0}, {kThreshold, -36.0}, {kTrim, -1.0}}},
        {"Snare Body Up", {{kFocusLo, 150.0}, {kFocusHi, 600.0}, {kShift, 300.0}, {kThreshold, -28.0}}},
        {"Tom Tuner", {{kFocusLo, 70.0}, {kFocusHi, 500.0}, {kShift, -300.0}, {kSpeed, 40.0}}},
        {"Rim & Perc Up An Octave", {{kFocusLo, 300.0}, {kFocusHi, 4000.0}, {kShift, 1200.0}, {kThreshold, -30.0}, {kTrim, -2.0}}},
        {"Low Latency Live", {{kShift, 200.0}, {kMode, kLowLatency}, {kSpeed, 15.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::drumkey
