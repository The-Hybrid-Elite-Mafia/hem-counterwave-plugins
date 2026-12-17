// HEM GlowLevel - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GlowLevelParams.h"

namespace hem::glowlevel {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: GAIN 0 (no makeup), COMPRESSION 0 (off), TRIM 0, noise off; MIX 100 % (an insert) and HI FREQ 100 =
    // FLAT detector are the neutral working positions.
    p[kGain] = lin("Gain", "", 0.0, 100.0, 0.0, 0);
    p[kCompression] = lin("Compression", "", 0.0, 100.0, 0.0, 0);
    p[kMeter] = list("Meter", {"IN", "GR", "OUT"}, kMeterGr);
    p[kMeter].display = true;
    p[kMode] = list("Mode", {"COMPRESS", "LIMITER"}, kCompress);
    p[kAutoMakeup] = toggle("Auto Makeup", false);
    p[kHiFreq] = lin("Hi Freq Emphasis", "", 0.0, 100.0, 100.0, 0);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kTrim] = lin("Post-Mix Trim", "dB", -18.0, 18.0, 0.0, 1);
    p[kNoise] = list("Analog Noise", {"OFF", "50 Hz", "60 Hz"}, kNoiseOff);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Smooth", {{kGain, 16.0}, {kCompression, 40.0}, {kHiFreq, 80.0}}},
        {"Bass Leveler", {{kGain, 16.0}, {kCompression, 45.0}, {kHiFreq, 100.0}}},
        {"Banjo Even", {{kGain, 18.0}, {kCompression, 35.0}, {kHiFreq, 60.0}, {kMix, 80.0}}},
        {"Fiddle Glue", {{kGain, 15.0}, {kCompression, 30.0}, {kMix, 70.0}}},
        {"Hard Limit", {{kMode, kLimiter}, {kCompression, 50.0}, {kGain, 30.0}, {kTrim, -3.0}}},
        {"Auto Ride", {{kCompression, 45.0}, {kAutoMakeup, 1.0}}},
        {"Vintage Hum", {{kGain, 16.0}, {kCompression, 35.0}, {kNoise, kHum60}}},
        {"Custom", {}},
    };
}

} // namespace hem::glowlevel
