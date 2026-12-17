// HEM ReelAura - parameters (Plate Vault "HEM REELAURA": tape colour & character engine + tape delay engine).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <array>
#include <utility>
#include <vector>

namespace hem::reelaura {

enum : int {
    kInL = 0, kInR, kInvLink, kCharacter, kSpeed, kBias, kTrack, kCal, kVuSource,
    kWowDepth, kWowRate, kFlutDepth, kFlutRate, kNoiseOn, kNoiseLevel, kSaturation, kOutL, kOutR,
    kDlType, kRouting, kTimeL, kSyncL, kLink, kTimeR, kSyncR, kLevelL, kLevelR, kDlHp, kDlLp,
    kBypass,
    kNumParams
};
enum Character { kCharA = 0, kCharB, kCharC };
enum Bias { kBiasNom = 0, kBias3, kBias5 };
enum Track { kTrackA = 0, kTrackAB, kTrackB };
enum DlType { kSlap = 0, kFeedback, kPingPong };
enum Routing { kInsert = 0, kSendReturn };

// SYNC: the nearest musical note value (1/64 .. 1/1, with triplets and dotted) at the host tempo
inline constexpr std::array<double, 16> kSyncBeats{0.0625, 1.0 / 12.0, 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5,
                                                   0.75,   2.0 / 3.0,  1.0,   1.5,       4.0 / 3.0, 2.0, 3.0, 4.0};
inline constexpr std::array<const char*, 16> kSyncNames{"1/64", "1/32T", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8",
                                                        "1/8D", "1/4T",  "1/4",  "1/4D",  "1/2T", "1/2",   "1/2D", "1/1"};
// index of the note value closest (in ratio) to `ms` at `bpm`, among those that fit in 2 s
int syncIndex(double ms, double bpm);
inline double syncMs(int i, double bpm) { return kSyncBeats[static_cast<std::size_t>(i)] * 60000.0 / bpm; }

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// INVERSE LINK: moving an INPUT fader moves the matching OUTPUT fader the other way (and back), so the level through
// the tape stays put while you drive it harder. `v` = all plain values after the edit of `p`, `old` = p's old value.
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old);

} // namespace hem::reelaura
