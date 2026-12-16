// HEM BusFoundry - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BusFoundryParams.h"

#include <algorithm>
#include <array>

namespace hem::busfoundry {
using namespace hem::rack;

namespace {
constexpr std::array<double, 7> kAtt = {0.03, 0.1, 0.3, 1.0, 3.0, 10.0, 30.0};
constexpr std::array<double, 7> kRat = {1.5, 2.0, 3.0, 4.0, 6.0, 10.0, 1000.0};
constexpr std::array<double, 6> kRel = {50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0};
constexpr std::array<double, 7> kLnk = {0.0, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0};
std::size_t at(int i, std::size_t n) { return static_cast<std::size_t>(std::clamp(i, 0, static_cast<int>(n) - 1)); }
} // namespace

double attackMs(int i) { return kAtt[at(i, kAtt.size())]; }
double ratioOf(int i) { return kRat[at(i, kRat.size())]; }
double releaseMs(int i) { return kRel[at(i, kRel.size())]; }
double linkOf(int i) { return kLnk[at(i, kLnk.size())]; }
double kneeDb(int i) { return i == kHard ? 0.0 : i == kMedium ? 6.0 : 12.0; }

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: THRESHOLD 0 dB (nothing under full scale is touched), OUTPUT MAKEUP 0 dB, ANALOG off. Working choices
    // from the plate: ratio 4, attack 0.3 ms, release 0.5 s, MEDIUM knee and weight, FEEDBACK topology, link 100 %.
    p[kThreshold] = lin("Threshold", "dB", -40.0, 10.0, 0.0, 1);
    p[kMakeup] = lin("Output Makeup", "dB", -24.0, 24.0, 0.0, 1);
    p[kAutoMakeup] = list("Auto Makeup", {"AUTO", "MANUAL"}, kAuto);
    p[kVuMode] = list("VU Mode", {"IN", "GR", "OUT"}, kVuGr);
    p[kVuMode].display = true;
    p[kAttack] = list("Attack", {"0.03", "0.1", "0.3", "1", "3", "10", "30"}, 2);
    p[kRatio] = list("Ratio", {"1.5", "2", "3", "4", "6", "10", "INF"}, 3);
    p[kRelease] = list("Release", {"0.05", "0.1", "0.2", "0.5", "1", "2", "VAR"}, 3);
    p[kVarRelease] = logp("Variable Release", "ms", 50.0, 3000.0, 500.0, 0);
    p[kKnee] = list("Knee", {"HARD", "MEDIUM", "SOFT"}, kMedium);
    p[kWeight] = list("Detector Weight", {"NORMAL", "MEDIUM", "STRONG"}, kWeightMedium);
    p[kTopology] = list("Topology", {"FEEDBACK", "FEEDFORWARD"}, kFeedback);
    p[kLink] = list("Stereo Link", {"IND", "50", "60", "70", "80", "90", "100"}, 6);
    p[kLinkFilter] = list("Link Filter", {"OFF", "HP", "LP", "BP"}, kLfOff);
    p[kAnalog] = toggle("Analog", false);
    p[kCompIn] = list("Comp In", {"OUT", "IN"}, kCompOn);
    p[kExtSc] = toggle("Ext Sidechain", false);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Mix Glue", {{kThreshold, -12.0}, {kRatio, 1}, {kAttack, 5}, {kRelease, kReleaseVar}, {kVarRelease, 300.0}, {kKnee, kSoft}, {kAnalog, 1.0}}},
        {"Drum Bus Smash", {{kThreshold, -24.0}, {kRatio, 5}, {kAttack, 3}, {kRelease, 1}, {kKnee, kHard}, {kWeight, kStrong}, {kTopology, kFeedforward},
                            {kAnalog, 1.0}}},
        {"808 & Kick Bus", {{kThreshold, -14.0}, {kRatio, 3}, {kAttack, 6}, {kRelease, 2}, {kLinkFilter, kLfHp}}},
        {"Vocal Bus Control", {{kThreshold, -16.0}, {kRatio, 2}, {kAttack, 4}, {kRelease, 3}, {kKnee, kSoft}, {kWeight, kNormal}}},
        {"Banjo & Fiddle Bus", {{kThreshold, -14.0}, {kRatio, 1}, {kAttack, 5}, {kRelease, 2}, {kLink, 3}}},
        {"Master Gentle", {{kThreshold, -8.0}, {kRatio, 0}, {kAttack, 6}, {kRelease, kReleaseVar}, {kVarRelease, 600.0}, {kKnee, kSoft}}},
        {"Brickwall Catch", {{kThreshold, -6.0}, {kRatio, 6}, {kAttack, 0}, {kRelease, 0}, {kKnee, kHard}, {kWeight, kStrong},
                             {kTopology, kFeedforward}}},
        {"Kick Ducks The Bus", {{kThreshold, -26.0}, {kRatio, 3}, {kAttack, 1}, {kRelease, 1}, {kTopology, kFeedforward}, {kExtSc, 1.0},
                                {kAutoMakeup, kManual}}},
        {"Custom", {}},
    };
}

} // namespace hem::busfoundry
