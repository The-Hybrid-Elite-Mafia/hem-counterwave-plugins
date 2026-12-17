// HEM ReelAura - parameter table, presets, INVERSE LINK.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ReelAuraParams.h"

#include <cmath>

namespace hem::reelaura {
using namespace hem::rack;

int syncIndex(double ms, double bpm) {
    int best = 0;
    double bd = 1e9;
    for (int i = 0; i < static_cast<int>(kSyncBeats.size()); ++i) {
        const double m = syncMs(i, bpm);
        if (m > 2000.0) break;
        const double d = std::fabs(std::log(m / std::max(ms, 1.0)));
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: faders 0 dB, wow / flutter / noise / saturation 0, echo levels -INF (no echo), CALIBRATION 0.
    // Working numbers: SPEED 15 IPS, BIAS NOM, character A, wow 0.5 Hz, flutter 6 Hz, delay 120 / 350 ms, filters open.
    p[kInL] = lin("Input L", "dB", -18.0, 18.0, 0.0, 1);
    p[kInR] = lin("Input R", "dB", -18.0, 18.0, 0.0, 1);
    p[kInvLink] = toggle("Inverse Link", false);
    p[kCharacter] = list("Tape Character", {"A", "B", "C"}, kCharA);
    p[kSpeed] = lin("Speed", "IPS", 7.5, 15.0, 15.0, 1);
    p[kBias] = list("Bias", {"NOM", "+3", "+5"}, kBiasNom);
    p[kTrack] = list("Track Select", {"TRACK A", "A+B", "B"}, kTrackAB);
    p[kCal] = lin("Calibration", "dB", -12.0, 12.0, 0.0, 1);
    p[kCal].display = true;
    p[kVuSource] = list("VU Source", {"INPUT", "OUTPUT"}, 0);
    p[kVuSource].display = true;
    p[kWowDepth] = lin("Wow Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kWowRate] = logp("Wow Rate", "Hz", 0.1, 10.0, 0.5, 2);
    p[kFlutDepth] = lin("Flutter Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kFlutRate] = logp("Flutter Rate", "Hz", 0.1, 20.0, 6.0, 1);
    p[kNoiseOn] = toggle("Noise", false);
    p[kNoiseLevel] = lin("Noise Level", "%", 0.0, 100.0, 0.0, 0);
    p[kSaturation] = lin("Saturation", "%", 0.0, 100.0, 0.0, 0);
    p[kOutL] = lin("Output L", "dB", -18.0, 18.0, 0.0, 1);
    p[kOutR] = lin("Output R", "dB", -18.0, 18.0, 0.0, 1);
    p[kDlType] = list("Delay Type", {"SLAP", "FEEDBACK", "PING PONG"}, kSlap);
    p[kRouting] = list("Delay Routing", {"INSERT", "SEND - RETURN"}, kInsert);
    p[kTimeL] = logp("Left Time", "ms", 1.0, 2000.0, 120.0, 0);
    p[kSyncL] = toggle("Left Sync", false);
    p[kLink] = toggle("Time Link", false);
    p[kTimeR] = logp("Right Time", "ms", 1.0, 2000.0, 350.0, 0);
    p[kSyncR] = toggle("Right Sync", false);
    p[kLevelL] = lin("Left Level", "dB", -60.0, 12.0, -60.0, 1);
    p[kLevelL].offText = "-INF";
    p[kLevelR] = lin("Right Level", "dB", -60.0, 12.0, -60.0, 1);
    p[kLevelR].offText = "-INF";
    p[kDlHp] = logp("Delay HP Filter", "Hz", 20.0, 20000.0, 20.0, 0);
    p[kDlLp] = logp("Delay LP Filter", "Hz", 20.0, 20000.0, 20000.0, 0);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Ambient Space", {{kCharacter, kCharB}, {kSpeed, 15.0}, {kWowDepth, 20.0}, {kFlutDepth, 15.0}, {kNoiseOn, 1.0}, {kNoiseLevel, 10.0},
                           {kSaturation, 40.0}, {kDlType, kFeedback}, {kTimeL, 120.0}, {kTimeR, 350.0}, {kLevelL, -6.0}, {kLevelR, -9.0},
                           {kDlHp, 200.0}, {kDlLp, 8000.0}, {kOutL, -3.0}, {kOutR, -3.0}}},
        {"Warm Bus Tape", {{kCharacter, kCharB}, {kSaturation, 35.0}, {kWowDepth, 5.0}, {kFlutDepth, 5.0}, {kOutL, -1.5}, {kOutR, -1.5}}},
        {"Vintage 7.5", {{kCharacter, kCharC}, {kSpeed, 7.5}, {kSaturation, 55.0}, {kWowDepth, 25.0}, {kFlutDepth, 20.0}, {kNoiseOn, 1.0},
                         {kNoiseLevel, 25.0}, {kOutL, -3.0}, {kOutR, -3.0}}},
        {"Slapback Vocal", {{kSaturation, 25.0}, {kDlType, kSlap}, {kTimeL, 110.0}, {kLink, 1.0}, {kLevelL, -8.0}, {kLevelR, -8.0},
                            {kDlHp, 250.0}, {kDlLp, 6000.0}, {kOutL, -1.0}, {kOutR, -1.0}}},
        {"Banjo Echo", {{kCharacter, kCharB}, {kSaturation, 30.0}, {kDlType, kPingPong}, {kTimeL, 375.0}, {kSyncL, 1.0}, {kLink, 1.0},
                        {kLevelL, -10.0}, {kLevelR, -10.0}, {kDlLp, 7000.0}, {kOutL, -2.0}, {kOutR, -2.0}}},
        {"Hot 808 Tape", {{kCharacter, kCharC}, {kBias, kBias3}, {kSaturation, 60.0}, {kInL, 4.0}, {kInR, 4.0}, {kOutL, -7.0}, {kOutR, -7.0}}},
        {"Echo Return", {{kRouting, kSendReturn}, {kDlType, kFeedback}, {kTimeL, 250.0}, {kTimeR, 375.0}, {kLevelL, -3.0}, {kLevelR, -3.0},
                         {kDlHp, 300.0}, {kDlLp, 5000.0}, {kSaturation, 20.0}}},
        {"Custom", {}},
    };
}

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> m;
    if (v.size() < static_cast<std::size_t>(kNumParams) || v[kInvLink] < 0.5) return m;
    const double d = v[static_cast<std::size_t>(p)] - old;
    auto move = [&](int k) { m.emplace_back(k, std::clamp(v[static_cast<std::size_t>(k)] - d, -18.0, 18.0)); };
    if (p == kInL) move(kOutL);
    else if (p == kInR) move(kOutR);
    else if (p == kOutL) move(kInL);
    else if (p == kOutR) move(kInR);
    return m;
}

} // namespace hem::reelaura
