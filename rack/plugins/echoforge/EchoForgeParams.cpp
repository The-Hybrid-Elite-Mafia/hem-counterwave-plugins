// HEM EchoForge - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EchoForgeParams.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace hem::echoforge {
using namespace hem::rack;

namespace {
const std::vector<std::string> kNotes = {"1/64", "1/32T", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8",
                                         "1/8D", "1/4T", "1/4",   "1/4D", "1/2T",  "1/2",  "1/2D",  "1/1"};
constexpr std::array<double, kNoteCount> kQ = {1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 1.0 / 4, 3.0 / 8, 1.0 / 3, 1.0 / 2,
                                               3.0 / 4,  2.0 / 3,  1.0,     1.5,     4.0 / 3, 2.0,     3.0,     4.0};
} // namespace

double noteQuarters(int i) { return kQ[static_cast<std::size_t>(std::clamp(i, 0, kNoteCount - 1))]; }

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> m;
    const auto P = [&](int i) { return v[static_cast<std::size_t>(i)]; };
    const double now = P(p);
    if (now == old) return m;
    if ((p == kLeftMs || p == kRightMs) && std::lround(P(kSyncMode)) != kSyncMs) m.push_back({kSyncMode, kSyncMs});
    if (P(kDualLink) > 0.5) {
        if ((p == kLeftMs || p == kRightMs) && old > 0.0) {
            const int o = p == kLeftMs ? kRightMs : kLeftMs;
            m.push_back({o, std::clamp(P(o) * now / old, 1.0, 5000.0)});
        } else if (p == kLeftNote || p == kRightNote) {
            const int o = p == kLeftNote ? kRightNote : kLeftNote;
            m.push_back({o, std::clamp(P(o) + std::round(now - old), 0.0, static_cast<double>(kNoteCount - 1))});
        }
    }
    if (P(kFilterLink) > 0.5 && (p == kHighPass || p == kLowPass) && old > 0.0) {
        const int o = p == kHighPass ? kLowPass : kHighPass;
        m.push_back({o, std::clamp(P(o) * now / old, 20.0, 20000.0)});
    }
    return m;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: WET / DRY 0 (dry: a fresh EchoForge changes nothing), FEEDBACK 0, MODULATION 0, filters open, CHARACTER
    // OFF, LOFI off, links off. Working numbers kept: times 1/8 and 1/4 (250 / 500 ms), HOST sync, 120 BPM, rate 1.25 Hz.
    p[kLeftNote] = list("Left Note", kNotes, 7);
    p[kLeftMs] = logp("Left Time", "ms", 1.0, 5000.0, 250.0, 0);
    p[kRightNote] = list("Right Note", kNotes, 10);
    p[kRightMs] = logp("Right Time", "ms", 1.0, 5000.0, 500.0, 0);
    p[kSyncMode] = list("Sync Mode", {"HOST", "BPM", "MS"}, kSyncHost);
    p[kBpm] = lin("BPM", "", 40.0, 300.0, 120.0, 1);
    p[kDualLink] = toggle("Dual Link", false);
    p[kPingPong] = toggle("Ping Pong", false);
    p[kDirection] = list("Direction", {"L -> R", "R -> L"}, kLtoR);
    p[kPolL] = toggle("Polarity L", false);
    p[kPolR] = toggle("Polarity R", false);
    p[kFeedback] = lin("Feedback", "%", 0.0, 200.0, 0.0, 0);
    p[kModDepth] = lin("Modulation Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kModRate] = logp("Modulation Rate", "Hz", 0.1, 6000.0, 1.25, 2);
    p[kHighPass] = logp("High Pass", "Hz", kHpOff, 20000.0, kHpOff, 0);
    p[kLowPass] = logp("Low Pass", "Hz", 20.0, kLpOff, kLpOff, 0);
    p[kFilterLink] = toggle("Filter Link", false);
    p[kFilterOff] = toggle("Filter Off", false);
    p[kCharacter] = list("Character", {"OFF", "1", "2", "3", "4"}, kCharOff);
    p[kLofi] = toggle("Lofi", false);
    p[kMix] = lin("Wet/Dry", "%", 0.0, 100.0, 0.0, 0);
    p[kOutput] = lin("Output", "dB", -18.0, 18.0, 0.0, 1);
    p[kLearn] = toggle("MIDI Learn", false);
    p[kLearn].display = true;
    p[kBypass] = toggle("Master Bypass", false);
    for (int s = 0; s < kMapSlots; ++s) {
        p[static_cast<std::size_t>(mapCc(s))] = lin("Learn CC " + std::to_string(s + 1), "", 0.0, 128.0, 0.0, 0);
        p[static_cast<std::size_t>(mapCc(s))].hidden = true;
        p[static_cast<std::size_t>(mapCc(s))].display = true;
        p[static_cast<std::size_t>(mapTarget(s))] = lin("Learn Target " + std::to_string(s + 1), "", 0.0, static_cast<double>(kLearn), 0.0, 0);
        p[static_cast<std::size_t>(mapTarget(s))].hidden = true;
        p[static_cast<std::size_t>(mapTarget(s))].display = true;
    }
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Forge", {{kLeftNote, 7}, {kRightNote, 10}, {kFeedback, 35.0}, {kModDepth, 42.0}, {kModRate, 1.25}, {kHighPass, 90.0},
                         {kLowPass, 8000.0}, {kCharacter, kChar2}, {kMix, 32.0}, {kOutput, -1.0}}},
        {"Slap Back", {{kSyncMode, kSyncMs}, {kLeftMs, 95.0}, {kRightMs, 110.0}, {kFeedback, 8.0}, {kHighPass, 150.0}, {kLowPass, 6000.0},
                       {kCharacter, kChar1}, {kMix, 25.0}}},
        {"Banjo Ping Pong", {{kLeftNote, 8}, {kRightNote, 8}, {kPingPong, 1.0}, {kFeedback, 40.0}, {kHighPass, 200.0}, {kLowPass, 9000.0},
                             {kMix, 25.0}}},
        {"Fiddle Dotted Eighth", {{kLeftNote, 8}, {kRightNote, 10}, {kFeedback, 30.0}, {kModDepth, 20.0}, {kHighPass, 180.0}, {kLowPass, 7000.0},
                                  {kMix, 22.0}}},
        {"Tape Echo", {{kLeftNote, 10}, {kRightNote, 10}, {kFeedback, 55.0}, {kModDepth, 30.0}, {kModRate, 0.7}, {kLowPass, 5000.0},
                       {kCharacter, kChar1}, {kMix, 30.0}}},
        {"Lofi Dub", {{kLeftNote, 9}, {kRightNote, 11}, {kFeedback, 75.0}, {kHighPass, 250.0}, {kLowPass, 3000.0}, {kCharacter, kChar4},
                      {kLofi, 1.0}, {kMix, 35.0}, {kOutput, -2.0}}},
        {"Wide Stereo Eighths", {{kLeftNote, 7}, {kRightNote, 8}, {kFeedback, 30.0}, {kPolR, 1.0}, {kHighPass, 120.0}, {kMix, 25.0}}},
        {"Runaway Feedback", {{kLeftNote, 10}, {kRightNote, 10}, {kFeedback, 120.0}, {kHighPass, 300.0}, {kLowPass, 4000.0}, {kCharacter, kChar2},
                              {kMix, 30.0}, {kOutput, -6.0}}},
        {"Metal FM Echo", {{kLeftNote, 4}, {kRightNote, 5}, {kFeedback, 45.0}, {kModDepth, 60.0}, {kModRate, 440.0}, {kCharacter, kChar3},
                           {kMix, 28.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::echoforge
