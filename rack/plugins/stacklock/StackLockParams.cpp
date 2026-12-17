// HEM StackLock - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StackLockParams.h"

namespace hem::stacklock {
using namespace hem::rack;

const std::vector<std::string>& trackNames() {
    static const std::vector<std::string> n = {"LEAD", "DOUBLE L", "DOUBLE R", "HIGH HARMONY", "LOW HARMONY", "ADLIB", "ADLIB L",
                                               "ADLIB R", "HARMONY 3", "GANG VOCAL", "CHOIR", "INSTRUMENT", "BACKING", "TRACK"};
    return n;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: LVL 0 dB, TRANSPOSE / FORMANT / FINE 0. Working numbers kept from the plate: TIME LOCK 85, PITCH
    // LOCK 65 (how hard a captured track is pulled onto its reference; nothing moves before a capture anyway).
    p[kName] = list("Track Name", trackNames(), kNumNames - 1);
    p[kRef] = toggle("Reference", false);
    p[kRefGroup] = list("Ref Group", {"A", "B", "C", "D"}, 0);
    p[kCap] = toggle("Capture", false);
    p[kSolo] = toggle("Solo", false);
    p[kMute] = toggle("Mute", false);
    p[kLvl] = lin("Level", "dB", -60.0, 12.0, 0.0, 1);
    p[kLvl].offText = "-INF";
    p[kTimeOn] = toggle("Time Align", true);
    p[kTimeLock] = lin("Time Lock", "%", 0.0, 100.0, 85.0, 0);
    p[kPitchOn] = toggle("Pitch Align", true);
    p[kPitchLock] = lin("Pitch Lock", "%", 0.0, 100.0, 65.0, 0);
    p[kLink] = toggle("Global Link", true);
    p[kResolution] = list("Resolution", {"LOW", "MEDIUM", "HIGH"}, kResMed);
    p[kStereo] = list("Stereo Mode", {"SUM", "DUAL", "MID-SIDE"}, kSum);
    p[kSoloMode] = list("Solo Mode", {"NORMAL", "EXCLUSIVE"}, kSoloNormal);
    p[kTimeMode] = list("Time Mode", {"A TIGHT", "B LOOSE"}, kTimeA);
    p[kPitchMode] = list("Pitch Mode", {"NATURAL", "VIBRATO"}, kNatural);
    p[kTranspose] = lin("Transpose", "st", -12.0, 12.0, 0.0, 0);
    p[kFormant] = lin("Formant", "st", -12.0, 12.0, 0.0, 1);
    p[kFine] = lin("Fine", "ct", -100.0, 100.0, 0.0, 0);
    p[kNoise] = list("Noise Filter", {"AUTO", "ON", "OFF"}, kNoiseAuto);
    p[kRegA] = lin("Region Start", "s", 0.0, 600.0, 0.0, 2);
    p[kRegA].display = true;
    p[kRegB] = lin("Region End", "s", 0.0, 600.0, 0.0, 2);
    p[kRegB].display = true;
    p[kRegTime] = lin("Region Time Lock", "%", 0.0, 100.0, 85.0, 0);
    p[kRegPitch] = lin("Region Pitch Lock", "%", 0.0, 100.0, 65.0, 0);
    p[kRegTimeMode] = list("Region Time Mode", {"A TIGHT", "B LOOSE"}, kTimeA);
    p[kRegTranspose] = lin("Region Transpose", "st", -12.0, 12.0, 0.0, 0);
    p[kRegFormant] = lin("Region Formant", "st", -12.0, 12.0, 0.0, 1);
    p[kRegFine] = lin("Region Fine", "ct", -100.0, 100.0, 0.0, 0);
    p[kRegLinkPlay] = toggle("Region Link To Playhead", false);
    p[kRegBypass] = toggle("Bypass Region", false);
    p[kSkipRef] = toggle("Skip Ref Gaps", false);
    p[kMarkers] = toggle("Markers", true);
    p[kMarkers].display = true;
    p[kOverlay] = toggle("Overlay", true);
    p[kOverlay].display = true;
    p[kZoom] = logp("Zoom", "x", 1.0, 64.0, 1.0, 1);
    p[kZoom].display = true;
    p[kScroll] = lin("Scroll", "%", 0.0, 100.0, 0.0, 1);
    p[kScroll].display = true;
    p[kAutoScroll] = toggle("Auto Scroll", true);
    p[kAutoScroll].display = true;
    p[kTooltips] = toggle("Tooltips", true);
    p[kTooltips].display = true;
    p[kWarnings] = toggle("Warnings", true);
    p[kWarnings].display = true;
    p[kBank] = list("Track Bank", {"1 - 8", "9 - 16"}, 0);
    p[kBank].display = true;
    p[kBypass] = toggle("Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Tight Doubles", {{kName, 1}, {kTimeLock, 95.0}, {kPitchLock, 70.0}, {kTimeMode, kTimeA}, {kPitchMode, kNatural}, {kLvl, -3.0}}},
        {"Loose Natural Doubles", {{kName, 1}, {kTimeLock, 70.0}, {kPitchLock, 40.0}, {kTimeMode, kTimeB}, {kLvl, -3.0}}},
        {"Stacked Harmony", {{kName, 3}, {kTimeLock, 90.0}, {kPitchLock, 80.0}, {kPitchMode, kVibrato}, {kLvl, -6.0}}},
        {"Ad-lib Follow", {{kName, 6}, {kRefGroup, 1}, {kTimeLock, 75.0}, {kPitchLock, 50.0}, {kTimeMode, kTimeB}, {kSkipRef, 1.0}, {kLvl, -4.0}}},
        {"Time Only", {{kName, 1}, {kTimeLock, 90.0}, {kPitchOn, 0.0}}},
        {"Pitch Only", {{kName, 1}, {kTimeOn, 0.0}, {kPitchLock, 80.0}}},
        {"Gang Vocal Width", {{kName, 9}, {kStereo, kDual}, {kTimeLock, 60.0}, {kPitchLock, 45.0}, {kTimeMode, kTimeB}, {kLvl, -5.0}}},
    };
}

} // namespace hem::stacklock
