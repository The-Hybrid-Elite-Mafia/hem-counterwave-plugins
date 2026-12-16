// HEM VoiceCircuit Vocal Channel - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VcChannelParams.h"

#include <cmath>

namespace hem::vcch {
using namespace hem::rack;

double fxRateValue(int type, double pct) {
    const double r = pct / 100.0;
    switch (type) {
    case kChorus: return 0.1 * std::pow(50.0, r); // 0.1 .. 5 Hz
    case kDelay: return 85.0 * r;                  // feedback 0 .. 85 %
    default: return 120.0 * r;                     // pre-delay 0 .. 120 ms
    }
}
double fxTimeValue(int type, double pct) {
    const double t = pct / 100.0;
    switch (type) {
    case kChorus: return 7.0 + 18.0 * t;           // 7 .. 25 ms
    case kDelay: return 40.0 * std::pow(25.0, t);  // 40 .. 1000 ms
    default: return 0.3 * std::pow(20.0, t);       // 0.3 .. 6 s
    }
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every level / gain / amount 0, GATE off (-80), COMP THRESHOLD 0 dBFS, DE-ESS THRESHOLD 0 dBFS and RANGE
    // 0, PITCH / FORMANT 0, SCALE OFF, WIDTH 100 % (as recorded), FX MIX 0 = the voice passes unchanged. Frequencies,
    // times, RATIO 2:1, the section MIXes (100 % so DRIVE / AMOUNT act the moment they come up) and REFERENCE 440 Hz are
    // the working numbers.
    p[kInput] = lin("Input", "dB", -24.0, 24.0, 0.0, 1);
    p[kGateThr] = lin("Gate Threshold", "dB", kGateOff, 0.0, kGateOff, 1);
    p[kGateAttack] = logp("Gate Attack", "ms", 0.1, 50.0, 1.0, 1);
    p[kGateRelease] = logp("Gate Release", "ms", 10.0, 1000.0, 150.0, 0);
    p[kCompThr] = lin("Comp Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kCompRatio] = logp("Comp Ratio", ":1", 1.1, 12.0, 2.0, 1);
    p[kCompGain] = lin("Comp Gain", "dB", 0.0, 24.0, 0.0, 1);
    p[kDsFreq] = logp("De-Ess Frequency", "Hz", 3000.0, 12000.0, 7000.0, 0);
    p[kDsThr] = lin("De-Ess Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kDsRange] = lin("De-Ess Range", "dB", 0.0, 20.0, 0.0, 1);
    p[kEqLow] = lin("EQ Low", "dB", -12.0, 12.0, 0.0, 1);
    p[kEqHigh] = lin("EQ High", "dB", -12.0, 12.0, 0.0, 1);
    p[kSatDrive] = lin("Saturation Drive", "%", 0.0, 100.0, 0.0, 0);
    p[kSatTone] = lin("Saturation Tone", "", -100.0, 100.0, 0.0, 0);
    p[kSatMix] = lin("Saturation Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kAirAmount] = lin("Air Amount", "%", 0.0, 100.0, 0.0, 0);
    p[kAirFreq] = logp("Air Freq", "Hz", 5000.0, 20000.0, 12000.0, 0);
    p[kAirMix] = lin("Air Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kPitch] = lin("Pitch", "st", -12.0, 12.0, 0.0, 2);
    p[kFormant] = lin("Formant", "st", -12.0, 12.0, 0.0, 2);
    p[kPfMix] = lin("Pitch Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kLink] = toggle("Link", false);
    p[kKey] = list("Key", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0);
    p[kScale] = list("Scale", {"OFF", "CHROMATIC", "MAJOR", "MINOR", "MAJ PENT", "MIN PENT", "BLUES"}, kScaleOff);
    p[kRange] = list("Range", {"LOW VOICE", "MID VOICE", "HIGH VOICE"}, kMidVoice);
    std::vector<std::string> refs;
    for (int hz = 430; hz <= 450; ++hz) refs.push_back(std::to_string(hz) + " Hz");
    p[kReference] = list("Reference", refs, 10); // A4 = 440 Hz
    p[kBody] = lin("Body", "dB", -12.0, 12.0, 0.0, 1);
    p[kPresence] = lin("Presence", "dB", -12.0, 12.0, 0.0, 1);
    p[kClarity] = lin("Clarity", "%", 0.0, 100.0, 0.0, 0);
    p[kDepth] = lin("Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kFxType] = list("FX Type", {"CHORUS", "DELAY", "REVERB"}, kReverb);
    p[kFxRate] = lin("FX Rate", "%", 0.0, 100.0, 30.0, 0);
    p[kFxTime] = lin("FX Time", "%", 0.0, 100.0, 40.0, 0);
    p[kFxMix] = lin("FX Mix", "%", 0.0, 100.0, 0.0, 0);
    p[kOutput] = lin("Output", "dB", -24.0, 24.0, 0.0, 1);
    p[kActive] = toggle("Active", true);
    p[kBypass] = toggle("Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Clean Dry Close-Mic Lead", {{kGateThr, -60.0}, {kCompThr, -18.0}, {kCompRatio, 3.0}, {kCompGain, 5.0}, {kDsThr, -34.0},
                                      {kDsRange, 8.0}, {kEqLow, -2.0}, {kClarity, 35.0}, {kPresence, 2.0}, {kAirAmount, 20.0}}},
        {"Rap Lead Punch", {{kGateThr, -50.0}, {kCompThr, -24.0}, {kCompRatio, 5.0}, {kCompGain, 8.0}, {kDsThr, -30.0}, {kDsRange, 10.0},
                            {kBody, 2.0}, {kPresence, 3.0}, {kClarity, 45.0}, {kSatDrive, 25.0}, {kSatMix, 60.0}}},
        {"Country Warm Lead", {{kCompThr, -16.0}, {kCompRatio, 2.5}, {kCompGain, 4.0}, {kDsThr, -32.0}, {kDsRange, 6.0}, {kBody, 2.5},
                               {kEqHigh, 1.5}, {kSatDrive, 30.0}, {kSatTone, -20.0}, {kFxType, kReverb}, {kFxTime, 35.0}, {kFxMix, 14.0}}},
        {"Hard Tune Major", {{kScale, kMajor}, {kCompThr, -18.0}, {kCompGain, 4.0}, {kPresence, 2.0}}},
        {"Hard Tune Minor", {{kScale, kMinor}, {kKey, 9.0}, {kCompThr, -18.0}, {kCompGain, 4.0}, {kPresence, 2.0}}},
        {"Deep Voice", {{kPitch, -5.0}, {kFormant, -3.0}, {kBody, 2.0}}},
        {"Chipmunk", {{kPitch, 7.0}, {kLink, 1.0}}},
        {"Airy Pop Shine", {{kAirAmount, 60.0}, {kAirFreq, 11000.0}, {kPresence, 2.5}, {kDsThr, -36.0}, {kDsRange, 9.0},
                            {kFxType, kChorus}, {kFxMix, 18.0}, {kWidth, 130.0}}},
        {"Slap Delay", {{kFxType, kDelay}, {kFxTime, 39.0}, {kFxRate, 15.0}, {kFxMix, 30.0}}},
        {"Big Hall Ballad", {{kCompThr, -14.0}, {kCompGain, 3.0}, {kFxType, kReverb}, {kFxTime, 75.0}, {kFxRate, 35.0}, {kFxMix, 30.0},
                             {kDepth, 25.0}, {kWidth, 140.0}}},
        {"Radio Grit", {{kEqLow, -8.0}, {kEqHigh, -6.0}, {kPresence, 6.0}, {kSatDrive, 60.0}, {kSatTone, 40.0}, {kOutput, -2.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::vcch
