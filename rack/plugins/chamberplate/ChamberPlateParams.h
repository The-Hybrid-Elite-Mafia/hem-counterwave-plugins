// HEM ChamberPlate - parameters (Plate Vault "HEM CHAMBERPLATE": chamber & plate ambience).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <utility>
#include <vector>

namespace hem::chamberplate {

enum : int {
    // CHAMBER
    kChInL = 0, kChInR, kTopCut, kBassCut, kBellFreq, kBellGain,
    kTapeL, kTapeR, kTapeLink, kTapeSync, kFeedback, kTapeDrive, kModulation,
    kFbTopCut, kFbBassCut, kFbMidGain,
    kRoom, kSpeaker, kFacing, kMicType, kMicPos, kTimeMult, kTapeOn, kChamberOn, kBalance, kChWetDry, kChOutput,
    // PLATE
    kPlInL, kPlInR, kPlInLink, kCharacter, kPlOutL, kPlOutR, kPlOutLink,
    kDamper, kPlBassCut, kPlDrive, kNoise, kTreble, kPredelay, kPlWetDry, kCrosstalk,
    kBypass,
    kNumParams
};
enum Room { kRoomA = 0, kRoomB, kRoomC };
enum Speaker { kSpkA = 0, kSpkB, kSpkC };      // full range / mid horn / vintage cone
enum Facing { kFront = 0, kBack, kWall };
enum MicType { kMicA = 0, kMicB, kMicC };      // dynamic / condenser / ribbon
enum MicPos { kNear = 0, kCenter, kFar };
enum Character { kCharA = 0, kCharB, kCharC, kCharD };

std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// faceplate LINK moves (edit hook): TAPE LINK copies LEFT to RIGHT, plate INPUT / OUTPUT LINK move the other fader by
// the same dB. Returns (index, new plain value).
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old);

} // namespace hem::chamberplate
