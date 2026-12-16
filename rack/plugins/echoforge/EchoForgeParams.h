// HEM EchoForge - parameters (Plate Vault "HEM ECHOFORGE", modulated character delay).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

namespace hem::echoforge {

enum : int {
    kLeftNote = 0, kLeftMs, kRightNote, kRightMs, kSyncMode, kBpm, kDualLink, kPingPong, kDirection, kPolL, kPolR,
    kFeedback, kModDepth, kModRate, kHighPass, kLowPass, kFilterLink, kFilterOff, kCharacter, kLofi, kMix, kOutput,
    kLearn, kBypass,
    kMap0 = 24, // kMapSlots x (CC + 1, 0 = empty) then kMapSlots x target parameter (hidden: the MIDI LEARN map)
    kMapSlots = 8,
    kNumParams = kMap0 + 2 * kMapSlots
};
enum SyncMode { kSyncHost = 0, kSyncBpm, kSyncMs };
enum Direction { kLtoR = 0, kRtoL };
enum Character { kCharOff = 0, kChar1, kChar2, kChar3, kChar4 };
inline constexpr int kNoteCount = 16;
inline constexpr double kHpOff = 20.0, kLpOff = 20000.0;
inline int mapCc(int slot) { return kMap0 + slot; }
inline int mapTarget(int slot) { return kMap0 + kMapSlots + slot; }
// length of a note value in quarter notes ("1/8" = 0.5, "1/8D" = 0.75, "1/8T" = 1/3)
double noteQuarters(int index);
// faceplate links: when the user moves control p from oldPlain, the other controls that follow (DUAL LINK keeps the
// two times' ratio / note distance, FILTER LINK keeps the filters' ratio, a ms knob moved while synced switches to MS)
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& plain, int p, double oldPlain);
// a control MIDI LEARN may take over
inline bool learnable(int p) { return p >= 0 && p < kLearn; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();

} // namespace hem::echoforge
