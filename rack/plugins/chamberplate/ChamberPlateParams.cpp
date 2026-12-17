// HEM ChamberPlate - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChamberPlateParams.h"

#include <algorithm>
#include <cmath>

namespace hem::chamberplate {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: faders 0 dB, filters open (TOP CUT 20k, BASS CUT 20 = off), gains 0, FEEDBACK / DRIVE / MODULATION /
    // NOISE / CROSSTALK / PREDELAY 0, both WET / DRY 0 (dry: the plugin passes the sound unchanged until you turn them up).
    // Working numbers: tape times 120 / 220 ms, bell 1.2 kHz, TIME MULTIPLIER 1.0, balance 50 / 50, DAMPER 5.
    p[kChInL] = lin("Chamber Input L", "dB", -24.0, 12.0, 0.0, 1);
    p[kChInR] = lin("Chamber Input R", "dB", -24.0, 12.0, 0.0, 1);
    p[kTopCut] = logp("Input Top Cut", "Hz", 500.0, 20000.0, 20000.0, 0);
    p[kBassCut] = logp("Input Bass Cut", "Hz", 20.0, 300.0, 20.0, 0);
    p[kBassCut].offText = "OFF";
    p[kBellFreq] = logp("Input Bell Freq", "Hz", 200.0, 5000.0, 1200.0, 0);
    p[kBellGain] = lin("Input Bell Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kTapeL] = logp("Tape Delay Left", "ms", 20.0, 500.0, 120.0, 0);
    p[kTapeR] = logp("Tape Delay Right", "ms", 20.0, 500.0, 220.0, 0);
    p[kTapeLink] = toggle("Tape Link", false);
    p[kTapeSync] = toggle("Tape Sync", false);
    p[kFeedback] = lin("Tape Feedback", "", 0.0, 10.0, 0.0, 1);
    p[kTapeDrive] = lin("Tape Drive", "", 0.0, 10.0, 0.0, 1);
    p[kModulation] = lin("Tape Modulation", "", 0.0, 10.0, 0.0, 1);
    p[kFbTopCut] = logp("Feedback Top Cut", "Hz", 1000.0, 20000.0, 20000.0, 0);
    p[kFbBassCut] = logp("Feedback Bass Cut", "Hz", 20.0, 300.0, 20.0, 0);
    p[kFbBassCut].offText = "OFF";
    p[kFbMidGain] = lin("Feedback Mid Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kRoom] = list("Room", {"ROOM A", "ROOM B", "ROOM C"}, kRoomA);
    p[kSpeaker] = list("Speaker Type", {"TYPE A", "TYPE B", "TYPE C"}, kSpkA);
    p[kFacing] = list("Facing", {"FRONT", "BACK", "WALL"}, kFront);
    p[kMicType] = list("Mic Type", {"TYPE A", "TYPE B", "TYPE C"}, kMicA);
    p[kMicPos] = list("Mic Position", {"NEAR", "CENTER", "FAR"}, kCenter);
    p[kTimeMult] = logp("Time Multiplier", "x", 0.5, 4.0, 1.0, 2);
    p[kTapeOn] = toggle("Tape On", true);
    p[kChamberOn] = toggle("Chamber On", true);
    p[kBalance] = lin("Chamber / Tape", "% tape", 0.0, 100.0, 50.0, 0);
    p[kChWetDry] = lin("Chamber Wet / Dry", "% wet", 0.0, 100.0, 0.0, 0);
    p[kChOutput] = lin("Chamber Output", "dB", -12.0, 18.0, 0.0, 1);
    p[kPlInL] = lin("Plate Input L", "dB", -24.0, 12.0, 0.0, 1);
    p[kPlInR] = lin("Plate Input R", "dB", -24.0, 12.0, 0.0, 1);
    p[kPlInLink] = toggle("Plate Input Link", false);
    p[kPlInLink].display = true;
    p[kCharacter] = list("Plate Character", {"A", "B", "C", "D"}, kCharA);
    p[kPlOutL] = lin("Plate Output L", "dB", -24.0, 12.0, 0.0, 1);
    p[kPlOutR] = lin("Plate Output R", "dB", -24.0, 12.0, 0.0, 1);
    p[kPlOutLink] = toggle("Plate Output Link", false);
    p[kPlOutLink].display = true;
    p[kDamper] = lin("Damper", "", 0.0, 10.0, 5.0, 1);
    p[kPlBassCut] = lin("Plate Bass Cut", "", 0.0, 3.0, 0.0, 1);
    p[kPlBassCut].offText = "OFF";
    p[kPlDrive] = lin("Plate Drive", "", 0.0, 10.0, 0.0, 1);
    p[kNoise] = lin("Analog Noise", "", 0.0, 10.0, 0.0, 1);
    p[kNoise].offText = "OFF";
    p[kTreble] = lin("Treble", "dB", -6.0, 6.0, 0.0, 1);
    p[kPredelay] = lin("Predelay", "ms", 0.0, 200.0, 0.0, 0);
    p[kPlWetDry] = lin("Plate Wet / Dry", "% wet", 0.0, 100.0, 0.0, 0);
    p[kCrosstalk] = lin("Crosstalk", "", 0.0, 10.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Ambient Space", {{kChWetDry, 30.0}, {kBalance, 30.0}, {kRoom, kRoomB}, {kTimeMult, 1.5}, {kFeedback, 4.0}, {kModulation, 5.0},
                           {kPlWetDry, 40.0}, {kPredelay, 20.0}, {kTopCut, 12000.0}, {kBassCut, 80.0}}},
        {"Studio Echo Chamber", {{kChWetDry, 25.0}, {kTapeOn, 0.0}, {kRoom, kRoomB}, {kMicPos, kCenter}, {kBassCut, 120.0}}},
        {"Tape Into Chamber (STEED)", {{kChWetDry, 30.0}, {kBalance, 40.0}, {kFeedback, 3.5}, {kTapeDrive, 3.0}, {kTapeL, 110.0},
                                       {kTapeR, 110.0}, {kFbTopCut, 6000.0}, {kFbBassCut, 120.0}}},
        {"Vocal Plate", {{kPlWetDry, 25.0}, {kCharacter, kCharA}, {kDamper, 5.0}, {kPredelay, 40.0}, {kPlBassCut, 1.5}}},
        {"Dark Long Plate", {{kPlWetDry, 30.0}, {kCharacter, kCharC}, {kDamper, 3.0}, {kTreble, -3.0}}},
        {"Banjo Slap Room", {{kChWetDry, 20.0}, {kBalance, 70.0}, {kTapeL, 90.0}, {kTapeR, 140.0}, {kRoom, kRoomA}, {kTimeMult, 0.7}}},
        {"Fiddle Hall", {{kPlWetDry, 30.0}, {kCharacter, kCharD}, {kDamper, 4.0}, {kPredelay, 30.0}, {kCrosstalk, 2.0}}},
        {"Vintage Lo-Fi Chamber", {{kChWetDry, 35.0}, {kSpeaker, kSpkC}, {kMicType, kMicC}, {kTapeDrive, 6.0}, {kModulation, 6.0},
                                   {kNoise, 3.0}, {kPlWetDry, 15.0}, {kPlDrive, 3.0}}},
        {"808 Safe Space", {{kChWetDry, 20.0}, {kBassCut, 200.0}, {kPlWetDry, 20.0}, {kPlBassCut, 3.0}}},
        {"Custom", {}},
    };
}

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> out;
    const auto at = [&](int i) { return v[static_cast<std::size_t>(i)]; };
    if ((p == kTapeL || p == kTapeLink) && at(kTapeLink) > 0.5 && std::fabs(at(kTapeR) - at(kTapeL)) > 1e-9) out.emplace_back(kTapeR, at(kTapeL));
    if (p == kTapeR && at(kTapeLink) > 0.5 && std::fabs(at(kTapeR) - at(kTapeL)) > 1e-9) out.emplace_back(kTapeL, at(kTapeR));
    const auto pair = [&](int a, int b, int link) {
        if (at(link) < 0.5 || (p != a && p != b)) return;
        const int other = p == a ? b : a;
        const double n = std::clamp(at(other) + (at(p) - old), -24.0, 12.0);
        if (std::fabs(n - at(other)) > 1e-9) out.emplace_back(other, n);
    };
    pair(kPlInL, kPlInR, kPlInLink);
    pair(kPlOutL, kPlOutR, kPlOutLink);
    return out;
}

} // namespace hem::chamberplate
