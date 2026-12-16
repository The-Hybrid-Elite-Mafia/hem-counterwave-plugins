// HEM S.I.P.A - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SipaParams.h"

namespace hem::sipa {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every amount at 0, MONO BASS / side filters off, PHASE NORMAL, STEREO mode. WIDTH 100 % (= the
    // stereo as it is) is the working number.
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kPanLaw] = lin("Pan Law", "dB", -6.0, 6.0, 0.0, 1);
    p[kCenterFocus] = lin("Center Focus", "%", 0.0, 100.0, 0.0, 0);
    p[kDepth] = lin("Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kMonoBass] = lin("Mono Bass", "Hz", 0.0, 300.0, 0.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kPhaseMode] = list("Phase Mode", {"NORMAL", "INVERT L", "INVERT R", "SWAP L/R"}, kNormal);
    p[kPhaseRotate] = lin("Phase Rotate", "deg", -180.0, 180.0, 0.0, 0);
    p[kStereoMode] = list("Stereo Mode", {"STEREO", "MID / SIDE", "SIDE ONLY", "MONO"}, kStereo);
    p[kMsBalance] = lin("Mid/Side Balance", "", -100.0, 100.0, 0.0, 0);
    p[kHarmonicWidth] = lin("Harmonic Width", "", 0.0, 100.0, 0.0, 0);
    p[kAir] = lin("Air Enhance", "", 0.0, 100.0, 0.0, 0);
    p[kHpfSide] = logp("HPF Side", "Hz", kHpfOff, 1000.0, kHpfOff, 0);
    p[kLpfSide] = logp("LPF Side", "Hz", 1000.0, kLpfOff, kLpfOff, 0);
    p[kDynWidth] = lin("Dynamic Width", "", 0.0, 100.0, 0.0, 0);
    p[kOutTrim] = lin("Output Trim", "dB", -24.0, 24.0, 0.0, 1);
    p[kMonoCheck] = toggle("Mono Check", false);
    p[kBypass] = toggle("Bypass", false);
    p[kFieldView] = list("Field View", {"VECTOR", "POLAR", "CORRELATION"}, kVector);
    p[kScopeView] = list("Scope View", {"LEFT", "BOTH", "RIGHT"}, kBoth);
    p[kFieldView].display = p[kScopeView].display = true;
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Bigger Mix", {{kWidth, 125.0}, {kMonoBass, 120.0}, {kHarmonicWidth, 25.0}, {kAir, 20.0}, {kPanLaw, -1.5}}},
        {"Cleaner Low End", {{kMonoBass, 150.0}, {kHpfSide, 120.0}}},
        {"Wider Hooks", {{kWidth, 150.0}, {kMonoBass, 120.0}, {kDepth, 30.0}, {kCenterFocus, 40.0}, {kPanLaw, -2.0}}},
        {"Realer Room", {{kDepth, 50.0}, {kDynWidth, 30.0}, {kWidth, 110.0}}},
        {"Vocal Centre Lock", {{kCenterFocus, 70.0}, {kWidth, 120.0}}},
        {"Even Width", {{kDynWidth, 70.0}, {kMonoBass, 100.0}}},
        {"Air & Shine", {{kAir, 50.0}, {kHarmonicWidth, 30.0}, {kLpfSide, 18000.0}}},
        {"Fix Phase Rotate 90", {{kPhaseRotate, 90.0}}},
        {"Mid / Side Monitor", {{kStereoMode, kMidSide}}},
        {"Custom", {}},
    };
}

} // namespace hem::sipa
