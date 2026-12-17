// HEM MonitorSphere - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MonitorSphereParams.h"

#include <string>

namespace hem::monitorsphere {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    static const char* sn[kSpk] = {"L", "R", "C", "LFE", "Ls", "Rs", "Lr", "Rr"};
    p[kScene] = list("Scene", {"A", "B", "C"}, 0);
    p[kSystem] = list("Monitor System", {"2.0 STEREO", "5.1 SURROUND", "7.1 SURROUND"}, kSys71);
    p[kRotation] = lin("Rotation", "deg", -180.0, 180.0, 0.0, 0);
    p[kFormat] = list("Input Format", {"MONO", "STEREO", "SURROUND", "AMBIX"}, kFmtStereo);
    for (int s = 0; s < kSpk; ++s) {
        const std::string n = sn[s];
        p[static_cast<std::size_t>(kLevel0 + s)] = lin(n + " Level", "dB", -24.0, 12.0, 0.0, 1);
        p[static_cast<std::size_t>(kSolo0 + s)] = toggle(n + " Solo", false);
        p[static_cast<std::size_t>(kMute0 + s)] = toggle(n + " Mute", false);
    }
    p[kTracking] = list("Head Tracking", {"OFF", "ON"}, 0);
    p[kDevice] = list("Tracking Device", {"MIDI CC 16-18", "MIDI CC 1-3", "HOST AUTOMATION"}, kDevCc16);
    p[kTrackYaw] = lin("Track Yaw", "deg", -180.0, 180.0, 0.0, 1);
    p[kTrackPitch] = lin("Track Pitch", "deg", -90.0, 90.0, 0.0, 1);
    p[kTrackRoll] = lin("Track Roll", "deg", -90.0, 90.0, 0.0, 1);
    p[kRate] = logp("Tracking Rate", "ms", 5.0, 500.0, 50.0, 0);
    p[kLockX] = toggle("Lock X (pitch)", false);
    p[kLockY] = toggle("Lock Y (yaw)", false);
    p[kLockZ] = toggle("Lock Z (roll)", false);
    p[kCenterYaw] = lin("Center Yaw", "deg", -180.0, 180.0, 0.0, 1);
    p[kCenterPitch] = lin("Center Pitch", "deg", -90.0, 90.0, 0.0, 1);
    p[kCenterRoll] = lin("Center Roll", "deg", -90.0, 90.0, 0.0, 1);
    for (int k : {kCenterYaw, kCenterPitch, kCenterRoll}) p[static_cast<std::size_t>(k)].hidden = true;
    p[kHeadSize] = lin("Head Size", "cm", 50.0, 65.0, 57.0, 1);
    p[kUnits] = list("Units", {"CM", "IN"}, 0);
    p[kUnits].display = true;
    p[kEarToEar] = lin("Ear To Ear", "cm", 20.0, 40.0, 28.0, 1);
    p[kUserSlot] = list("User Preset", {"SLOT 1", "SLOT 2", "SLOT 3", "SLOT 4"}, 0);
    p[kUserSlot].display = true;
    // zero rule: AMBIENCE 0, CENTER TRIM 0, levels 0, output 0; spreads sit on the standard angles (ITU 30 / 90-110 /
    // 150 degrees), head size on the average adult head
    p[kAmbience] = lin("Ambience", "%", 0.0, 100.0, 0.0, 0);
    p[kCenterTrim] = lin("Center Trim", "dB", -12.0, 12.0, 0.0, 1);
    p[kFrontSpread] = lin("Front Spread", "deg", 15.0, 45.0, 30.0, 0);
    p[kSideSpread] = lin("Side Spread", "deg", 60.0, 120.0, 90.0, 0);
    p[kRearSpread] = lin("Rear Spread", "deg", 120.0, 170.0, 150.0, 0);
    p[kHpProfile] = list("Headphone Profile", {"OPEN-BACK", "CLOSED-BACK", "IN-EAR", "ON-EAR"}, kHpOpen);
    p[kCorrection] = toggle("Correction", false);
    p[kEqOnly] = toggle("EQ Only", false);
    p[kCorrSolo] = toggle("Correction Solo", false);
    p[kOutL] = lin("Output L", "dB", -24.0, 12.0, 0.0, 1);
    p[kOutR] = lin("Output R", "dB", -24.0, 12.0, 0.0, 1);
    p[kBypass] = toggle("Master Bypass", false);
    for (int s = 0; s < 3; ++s) {
        for (int v = 0; v < kSceneVals; ++v) {
            Param q = p[static_cast<std::size_t>(kSceneParams[static_cast<std::size_t>(v)])];
            q.name = std::string("Scene ") + static_cast<char>('A' + s) + " " + q.name;
            q.hidden = true;
            p[static_cast<std::size_t>(kSceneData + s * kSceneVals + v)] = q;
        }
        p[static_cast<std::size_t>(kSceneUsed + s)] = toggle(std::string("Scene ") + static_cast<char>('A' + s) + " Used", false);
        p[static_cast<std::size_t>(kSceneUsed + s)].hidden = true;
    }
    for (int s = 0; s < kSlots; ++s) {
        Param a = p[kHeadSize], b = p[kEarToEar];
        a.name = "Slot " + std::to_string(s + 1) + " Head Size";
        b.name = "Slot " + std::to_string(s + 1) + " Ear To Ear";
        a.hidden = b.hidden = true;
        p[static_cast<std::size_t>(kSlotData + 2 * s)] = a;
        p[static_cast<std::size_t>(kSlotData + 2 * s + 1)] = b;
        p[static_cast<std::size_t>(kSlotUsed + s)] = toggle("Slot " + std::to_string(s + 1) + " Used", false);
        p[static_cast<std::size_t>(kSlotUsed + s)].hidden = true;
    }
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Studio Stereo Pair", {{kSystem, kSys20}, {kAmbience, 15.0}}},
        {"Near-field Wide", {{kSystem, kSys20}, {kFrontSpread, 40.0}, {kAmbience, 10.0}}},
        {"7.1 Upmix Check", {{kFormat, kFmtSurround}, {kAmbience, 20.0}}},
        {"5.1 Upmix Check", {{kSystem, kSys51}, {kFormat, kFmtSurround}, {kSideSpread, 110.0}, {kAmbience, 20.0}}},
        {"Mono Center Check", {{kFormat, kFmtMono}}},
        {"Closed-back Corrected", {{kSystem, kSys20}, {kHpProfile, kHpClosed}, {kCorrection, 1.0}, {kAmbience, 15.0}}},
        {"In-Ear Corrected", {{kSystem, kSys20}, {kHpProfile, kHpInEar}, {kCorrection, 1.0}, {kAmbience, 15.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::monitorsphere
