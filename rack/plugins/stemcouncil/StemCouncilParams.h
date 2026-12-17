// HEM StemCouncil - parameters (Plate Vault "HEM STEMCOUNCIL": multitrack channel control).
// One instance = one channel (put one on every stem). The instances in a session find each other, so the strip row
// shows and moves every channel's fader, pan, mute and solo, and groups / track order are shared.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackParams.h"

#include <string>
#include <vector>

namespace hem::stemcouncil {

constexpr int kMaxChannels = 16, kGroups = 8, kNumNames = 24;

enum : int {
    kChannel = 0, kName, kGroupSel, kGroup, kGroupLock, kGroupName, kBank, kView,
    kInOn, kEqOn, kDynOn, kInsOn, kOutOn,
    // INPUT
    kInType, kTrim, kNoise, kHumHz, kPolarity, kPad, kHpf, kLpf,
    // EQ
    kEqSolo, kLfType, kLfGain, kLfFreq, kLfQ, kLmfGain, kLmfFreq, kLmfQ, kHmfGain, kHmfFreq, kHmfQ, kHfType, kHfGain, kHfFreq, kHfQ,
    // DYNAMICS
    kCompType, kCompThr, kCompRatio, kCompRel, kCompMix, kFastAttack,
    kGateType, kGateThr, kGateRange, kGateAtt, kGateHold, kGateRel,
    kScEq, kExtSc, kGateListen, kCompListen,
    // INSERT
    kIns, kInsAmount, kInsTone, kInsExpand,
    // STEREO / LINK
    kStereo, kChanLink,
    // MASTER
    kWidthMode, kPan, kProtect, kReverse, kMonitor, kCal, kVuSource, kWidth, kProtectFreq, kMonSel,
    // OUTPUT + strip
    kOutLink, kOutL, kOutR, kFader, kMute, kSolo, kBypass,
    kNumParams
};
enum InType { kLine = 0, kMic, kAnalog };
enum ShelfBell { kShelf = 0, kBellType };
enum CompType { kCompressor = 0, kConsole, kFast };
enum GateType { kGate = 0, kExpand, kDuck };
enum Insert { kInsNone = 0, kInsTape, kInsTube, kInsClip, kInsExciter, kInsDeEss, kInsTransient };
enum Stereo { kStereoLinked = 0, kDual, kMidSide };
enum MonSel { kMonAll = 0, kMonL, kMonR, kMonM, kMonS };
enum View { kViewChannel = 0, kViewGroup, kViewExpanded };

const std::vector<std::string>& channelNames();
std::vector<hem::rack::Param> params();
std::vector<hem::rack::Preset> presets();
// OUTPUT LINKED: moving L or R moves the other by the same amount
std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old);

} // namespace hem::stemcouncil
