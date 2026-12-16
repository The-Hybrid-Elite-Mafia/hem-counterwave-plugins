// HEM BandCouncil - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandCouncilParams.h"

namespace hem::bandc {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: every THRESHOLD 0 dBFS (nothing is touched), every GAIN 0 dB, OUTPUT 0 dB. Working numbers: the
    // frequencies, Q, times, the crossovers and RANGE 12 dB (the most each band may pull down once it is set to work).
    const char* names[kBandsN] = {"Free 1", "Band 2", "Band 3", "Band 4", "Band 5", "Free 6"};
    const double att[kBandsN] = {12, 8, 15, 20, 10, 8}, rel[kBandsN] = {180, 120, 160, 220, 200, 200};
    for (int b = 0; b < kBandsN; ++b) {
        const std::string n = std::string(names[b]) + " ";
        p[bandParam(b, kFreq)] = b == 0 ? logp(n + "Freq", "Hz", 20.0, 1000.0, 48.0, 0) : logp(n + "Freq", "Hz", 1000.0, 20000.0, 16000.0, 0);
        p[bandParam(b, kQ)] = logp(n + "Q", "", 0.1, 10.0, b == 0 ? 0.7 : 0.9, 2);
        p[bandParam(b, kThr)] = lin(n + "Threshold", "dB", -60.0, 0.0, 0.0, 1);
        p[bandParam(b, kGain)] = lin(n + "Gain", "dB", -18.0, 18.0, 0.0, 1);
        p[bandParam(b, kRange)] = lin(n + "Range", "dB", 0.0, 24.0, 12.0, 1);
        p[bandParam(b, kAttack)] = logp(n + "Attack", "ms", 0.1, 500.0, att[b], 1);
        p[bandParam(b, kRelease)] = logp(n + "Release", "ms", 10.0, 2000.0, rel[b], 0);
        p[bandParam(b, kBandBypass)] = toggle(n + "Bypass", false);
        p[bandParam(b, kSolo)] = toggle(n + "Solo", false);
        p[bandParam(b, kSc)] = list(n + "Side-chain", {"INT", "EXT"}, kScInt);
        p[bandParam(b, kListen)] = toggle(n + "Listen", false);
        p[bandParam(b, kDetector)] = list(n + "Detector", {"FULL RANGE", "BAND ONLY"}, kBandOnly);
        if (b != 0 && b != kBandsN - 1) { p[bandParam(b, kFreq)].hidden = true; p[bandParam(b, kQ)].hidden = true; }
    }
    p[kLowX] = logp("Low Crossover", "Hz", 20.0, 1000.0, 200.0, 0);
    p[kMidX] = logp("Mid Crossover", "Hz", 100.0, 5000.0, 500.0, 0);
    p[kHighX] = logp("High Crossover", "Hz", 1000.0, 20000.0, 2000.0, 0);
    p[kXQ] = logp("Crossover Q", "", 0.1, 5.0, 0.7071, 2);
    p[kMThr] = lin("Master Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kMGain] = lin("Master Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kMRange] = lin("Master Range", "dB", 0.0, 24.0, 12.0, 1);
    p[kMAttack] = logp("Master Attack", "ms", 0.1, 500.0, 10.0, 1);
    p[kMRelease] = logp("Master Release", "ms", 10.0, 2000.0, 200.0, 0);
    p[kMRelMode] = list("Master Release Mode", {"AUTO", "MANUAL"}, kManualRel);
    p[kMBehavior] = list("Master Behavior", {"SMOOTH", "FAST"}, kSmooth);
    p[kMKnee] = list("Master Knee", {"SOFT", "HARD"}, kSoftKnee);
    p[kOutput] = lin("Output", "dB", -18.0, 18.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    const auto B = [](int b, int x) { return bandParam(b, x); };
    return {
        {"Init", {}},
        {"Studio Clean", {{B(0, kThr), -28.0}, {B(0, kGain), 4.0}, {B(1, kThr), -30.0}, {B(1, kGain), 2.5}, {B(1, kRange), 10.0},
                          {B(2, kThr), -24.0}, {B(2, kGain), -1.5}, {B(2, kRange), 8.0}, {B(3, kThr), -26.0}, {B(3, kGain), 3.0},
                          {B(3, kRange), 10.0}, {B(4, kThr), -32.0}, {B(4, kGain), -2.0}, {B(4, kRange), 8.0}, {B(5, kThr), -34.0},
                          {B(5, kGain), -3.0}, {kMThr, -18.0}, {kOutput, 0.0}}},
        {"808 Control", {{B(0, kThr), -24.0}, {B(0, kFreq), 55.0}, {B(0, kRange), 8.0}, {B(1, kThr), -22.0}, {B(1, kRange), 6.0}, {kLowX, 150.0}}},
        {"Vocal De-Mud", {{B(2, kThr), -30.0}, {B(2, kRange), 6.0}, {kLowX, 180.0}, {kMidX, 600.0}, {B(4, kThr), -36.0}, {B(4, kRange), 5.0}}},
        {"Banjo & Fiddle Tamer", {{B(3, kThr), -28.0}, {B(3, kRange), 6.0}, {B(4, kThr), -30.0}, {B(4, kRange), 6.0}, {kHighX, 3500.0}}},
        {"Hi-Hat Smoother", {{B(5, kThr), -34.0}, {B(5, kFreq), 9000.0}, {B(5, kQ), 1.5}, {B(5, kRange), 6.0}, {B(4, kThr), -32.0}}},
        {"Mix Bus Glue", {{kMThr, -16.0}, {kMRange, 4.0}, {kMAttack, 30.0}, {kMRelMode, kAutoRel}, {kMGain, 1.5}}},
        {"Master Tight", {{B(1, kThr), -20.0}, {B(2, kThr), -20.0}, {B(3, kThr), -20.0}, {B(4, kThr), -20.0}, {kMThr, -10.0},
                          {kMBehavior, kFast}, {kMKnee, kHardKnee}, {kMRange, 6.0}}},
        {"Low End Lift", {{B(0, kGain), 3.0}, {B(0, kThr), -20.0}, {B(1, kGain), 1.5}}},
        {"Air Lift", {{B(5, kGain), 3.0}, {B(5, kThr), -30.0}, {B(4, kGain), 1.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::bandc
