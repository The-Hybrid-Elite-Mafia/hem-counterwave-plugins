// HEM SilkContour - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SilkContourParams.h"

namespace hem::silkcontour {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every BOOST / ATTEN / DIP knob 0 and both TRIMs 0 = flat; the frequency switches keep the plate's
    // working positions (they do nothing until a knob is turned). EQ IN as on the plate (flat anyway).
    p[kLowFreq] = list("Low Freq", {"20 Hz", "30 Hz", "60 Hz", "100 Hz"}, 2);
    p[kLowBoost] = lin("Low Boost", "", 0.0, 10.0, 0.0, 1);
    p[kLowAtten] = lin("Low Atten", "", 0.0, 10.0, 0.0, 1);
    p[kHighBoost] = lin("High Boost", "", 0.0, 10.0, 0.0, 1);
    p[kHighFreq] = list("High Freq", {"3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz"}, 5);
    p[kBandwidth] = list("Bandwidth", {"SHARP", "MEDIUM", "WIDE"}, kMedium);
    p[kHighAtten] = lin("High Atten", "", 0.0, 10.0, 0.0, 1);
    p[kAttenFreq] = list("Atten Freq", {"5 kHz", "10 kHz", "20 kHz"}, 1);
    p[kBbIn] = toggle("Broadband EQ In", true);
    p[kBbNoise] = list("Broadband Noise Filter", {"OFF", "50 Hz", "60 Hz"}, kNoiseOff);
    p[kBbTrim] = lin("Broadband Output Trim", "dB", -18.0, 18.0, 0.0, 1);
    p[kBbBypass] = toggle("Broadband Bypass", false);
    p[kLmBoost] = lin("Low-Mid Boost", "", 0.0, 10.0, 0.0, 1);
    p[kLmFreq] = list("Low-Mid Freq", {"200 Hz", "300 Hz", "500 Hz", "700 Hz", "1000 Hz"}, 2);
    p[kMidDip] = lin("Mid Dip", "", 0.0, 10.0, 0.0, 1);
    p[kMidFreq] = list("Mid Dip Freq", {"200", "300", "500", "700", "1000", "1500", "2000", "3000", "4000", "5000", "7000"}, 4);
    p[kHmBoost] = lin("High-Mid Boost", "", 0.0, 10.0, 0.0, 1);
    p[kHmFreq] = list("High-Mid Freq", {"1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz"}, 2);
    p[kMrIn] = toggle("Midrange EQ In", true);
    p[kMrNoise] = list("Midrange Noise Filter", {"OFF", "50 Hz", "60 Hz"}, kNoiseOff);
    p[kMrTrim] = lin("Midrange Output Trim", "dB", -18.0, 18.0, 0.0, 1);
    p[kMrBypass] = toggle("Midrange Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Silk", {{kLowFreq, 2}, {kLowBoost, 2.0}, {kHighBoost, 4.0}, {kHighFreq, 5}, {kHighAtten, 1.0}, {kLmBoost, 1.0},
                        {kMidDip, 2.0}, {kMidFreq, 3}, {kHmBoost, 2.0}, {kHmFreq, 2}, {kBbTrim, -3.0}}},
        {"808 Low Trick", {{kLowFreq, 1}, {kLowBoost, 6.0}, {kLowAtten, 4.0}, {kBbTrim, -4.0}}},
        {"Banjo Air", {{kHighBoost, 5.0}, {kHighFreq, 6}, {kBandwidth, kWide}, {kMidDip, 3.0}, {kMidFreq, 1}, {kBbTrim, -3.0}}},
        {"Fiddle Sweet", {{kHighBoost, 3.0}, {kHighFreq, 4}, {kHighAtten, 2.0}, {kAttenFreq, 1}, {kMidDip, 3.0}, {kMidFreq, 7}, {kHmBoost, 1.0}}},
        {"Slide Body", {{kLmBoost, 4.0}, {kLmFreq, 1}, {kMidDip, 2.0}, {kMidFreq, 6}, {kHmBoost, 3.0}, {kHmFreq, 3}, {kMrTrim, -3.0}}},
        {"Bass Warm", {{kLowFreq, 2}, {kLowBoost, 4.0}, {kHighAtten, 3.0}, {kAttenFreq, 0}, {kLmBoost, 2.0}, {kLmFreq, 0}, {kBbTrim, -4.0}}},
        {"Mix Polish", {{kLowFreq, 0}, {kLowBoost, 2.0}, {kLowAtten, 1.0}, {kHighBoost, 2.0}, {kHighFreq, 6}, {kBandwidth, kWide}, {kBbTrim, -2.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::silkcontour
