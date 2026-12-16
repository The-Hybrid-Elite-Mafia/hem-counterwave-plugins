// HEM LevelPilot - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LevelPilotParams.h"

namespace hem::levelpilot {
using namespace hem::rack;

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    p[kTarget] = lin("Target", "dBFS", -42.0, 0.0, -21.0, 1);
    p[kVoiceDetect] = lin("Voice Detect", "dB", -12.0, 12.0, 0.0, 1);
    p[kMusicDetect] = lin("Music Detect", "dB", -12.0, 12.0, 0.0, 1);
    p[kSpeed] = list("Speed", {"FAST", "SLOW"}, kSlow);
    p[kMaxGain] = lin("Max Gain", "dB", -12.0, 12.0, 6.0, 1);
    p[kMinGain] = lin("Min Gain", "dB", -12.0, 12.0, -6.0, 1);
    p[kIdleGain] = lin("Idle Gain", "dB", -12.0, 12.0, 0.0, 1);
    p[kOutTrim] = lin("Output Trim", "dB", -12.0, 12.0, 0.0, 1);
    p[kLowLatency] = toggle("Low Latency", false);
    p[kBleedGuard] = lin("Bleed Guard", "dBFS", -48.0, -12.0, -48.0, 1);
    p[kAutomation] = list("Automation", {"OFF", "WRITE", "READ"}, kAutoOff);
    p[kRide] = lin("Ride", "dB", -12.0, 12.0, 0.0, 2);
    p[kBypass] = toggle("Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Control", {{kTarget, -21.0}, {kSpeed, kSlow}, {kMaxGain, 6.0}, {kMinGain, -6.0}}},
        {"Rap Verse Tight", {{kTarget, -18.0}, {kSpeed, kFast}, {kMaxGain, 8.0}, {kMinGain, -8.0}, {kBleedGuard, -42.0}}},
        {"Country Ballad Gentle", {{kTarget, -22.0}, {kSpeed, kSlow}, {kMaxGain, 4.0}, {kMinGain, -4.0}}},
        {"Sit On The Beat (side-chain)", {{kTarget, -24.0}, {kMusicDetect, 2.0}, {kMaxGain, 8.0}, {kMinGain, -6.0}}},
        {"Podcast / Voice-Over", {{kTarget, -20.0}, {kSpeed, kFast}, {kMaxGain, 10.0}, {kMinGain, -10.0}, {kBleedGuard, -40.0}, {kIdleGain, -6.0}}},
        {"Live Mic Bleed Guard", {{kTarget, -21.0}, {kBleedGuard, -30.0}, {kIdleGain, -6.0}}},
        {"Backing Line Even", {{kTarget, -26.0}, {kSpeed, kSlow}, {kMaxGain, 5.0}, {kMinGain, -5.0}, {kVoiceDetect, 4.0}}},
        {"Low Latency Tracking", {{kLowLatency, 1.0}, {kSpeed, kFast}}},
        {"Custom", {}},
    };
}

} // namespace hem::levelpilot
