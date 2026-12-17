// HEM StemCouncil - parameter table, presets, OUTPUT LINK.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StemCouncilParams.h"

#include <algorithm>

namespace hem::stemcouncil {
using namespace hem::rack;

const std::vector<std::string>& channelNames() {
    static const std::vector<std::string> n = {"KICK", "SNARE", "HATS", "808", "BASS", "KEYS", "GUITAR", "BANJO", "SLIDE GTR", "FIDDLE",
                                               "HARMONICA", "BAGPIPES", "ACCORDION", "VOCAL", "DOUBLE", "ADLIB", "HARMONY", "PERC",
                                               "FX", "SYNTH", "DRUM BUS", "MUSIC BUS", "VOX BUS", "CHANNEL"};
    return n;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    std::vector<std::string> ch, grp{"NONE"}, gname;
    for (int i = 1; i <= kMaxChannels; ++i) ch.push_back(std::to_string(i));
    for (int i = 1; i <= kGroups; ++i) grp.push_back(std::to_string(i));
    for (const char* g : {"DRUMS", "MUSIC", "VOCALS", "STRINGS", "BASS", "FX", "BUS A", "BUS B"}) gname.push_back(g);
    // zero rule: TRIM / EQ gains / PAN / CAL / faders 0 dB, THRESHOLD 0 (no compression), gate OFF, filters OFF.
    // Working numbers kept: EQ frequencies + Q, RATIO 4:1, times, comp MIX 100, gate RANGE 60, WIDTH 100 %, PROTECT 120 Hz.
    p[kChannel] = list("Channel", ch, 0);
    p[kName] = list("Channel Name", channelNames(), kNumNames - 1);
    p[kGroupSel] = list("Group Select", {"1", "2", "3", "4", "5", "6", "7", "8"}, 0);
    p[kGroupSel].display = true;
    p[kGroup] = list("Group", grp, 0);
    p[kGroupLock] = toggle("Group Lock", false);
    p[kGroupName] = list("Group Name", gname, 0);
    p[kBank] = list("Bank", {"1 - 8", "9 - 16"}, 0);
    p[kBank].display = true;
    p[kView] = list("View", {"CHANNEL", "GROUP", "EXPANDED"}, kViewChannel);
    p[kView].display = true;
    p[kInOn] = toggle("Input Stage", true);
    p[kEqOn] = toggle("EQ Stage", true);
    p[kDynOn] = toggle("Dynamics Stage", true);
    p[kInsOn] = toggle("Insert Stage", true);
    p[kOutOn] = toggle("Output Stage", true);
    p[kInType] = list("Input Type", {"LINE", "MIC", "ANALOG"}, kLine);
    p[kTrim] = lin("Trim", "dB", -24.0, 24.0, 0.0, 1);
    p[kNoise] = toggle("Hum Filter", false);
    p[kHumHz] = list("Hum Freq", {"50 Hz", "60 Hz"}, 0);
    p[kPolarity] = toggle("Polarity", false);
    p[kPad] = toggle("Pad -20 dB", false);
    p[kHpf] = logp("HPF", "Hz", 20.0, 20000.0, 20.0, 0);
    p[kHpf].offText = "OFF";
    p[kLpf] = logp("LPF", "Hz", 20.0, 20000.0, 20000.0, 0);
    p[kEqSolo] = toggle("EQ Solo", false);
    p[kLfType] = list("LF Type", {"SHELF", "BELL"}, kShelf);
    p[kLfGain] = lin("LF Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kLfFreq] = logp("LF Freq", "Hz", 20.0, 500.0, 80.0, 0);
    p[kLfQ] = logp("LF Q", "", 0.1, 10.0, 0.7, 2);
    p[kLmfGain] = lin("LMF Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kLmfFreq] = logp("LMF Freq", "Hz", 100.0, 2000.0, 400.0, 0);
    p[kLmfQ] = logp("LMF Q", "", 0.1, 10.0, 1.2, 2);
    p[kHmfGain] = lin("HMF Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kHmfFreq] = logp("HMF Freq", "Hz", 500.0, 10000.0, 3000.0, 0);
    p[kHmfQ] = logp("HMF Q", "", 0.1, 10.0, 1.0, 2);
    p[kHfType] = list("HF Type", {"SHELF", "BELL"}, kShelf);
    p[kHfGain] = lin("HF Gain", "dB", -18.0, 18.0, 0.0, 1);
    p[kHfFreq] = logp("HF Freq", "Hz", 1000.0, 20000.0, 12000.0, 0);
    p[kHfQ] = logp("HF Q", "", 0.1, 10.0, 0.7, 2);
    p[kCompType] = list("Compressor Type", {"COMPRESSOR", "CONSOLE", "FAST"}, kCompressor);
    p[kCompThr] = lin("Comp Threshold", "dB", -60.0, 0.0, 0.0, 1);
    p[kCompRatio] = logp("Comp Ratio", ":1", 1.0, 20.0, 4.0, 1);
    p[kCompRel] = logp("Comp Release", "ms", 20.0, 2000.0, 120.0, 0);
    p[kCompMix] = lin("Comp Mix", "%", 0.0, 100.0, 100.0, 0);
    p[kFastAttack] = toggle("Fast Attack", false);
    p[kGateType] = list("Gate Type", {"GATE", "EXPAND", "DUCK"}, kGate);
    p[kGateThr] = lin("Gate Threshold", "dB", -80.0, 0.0, -80.0, 1);
    p[kGateThr].offText = "OFF";
    p[kGateRange] = lin("Gate Range", "dB", 0.0, 60.0, 60.0, 1);
    p[kGateAtt] = logp("Gate Attack", "ms", 0.1, 100.0, 1.0, 1);
    p[kGateHold] = lin("Gate Hold", "ms", 0.0, 1000.0, 50.0, 0);
    p[kGateRel] = logp("Gate Release", "ms", 20.0, 2000.0, 250.0, 0);
    p[kScEq] = toggle("Side-chain EQ", false);
    p[kExtSc] = toggle("External Side-chain", false);
    p[kGateListen] = toggle("Gate Listen", false);
    p[kCompListen] = toggle("Comp Listen", false);
    p[kIns] = list("Insert", {"NONE", "TAPE", "TUBE", "CLIPPER", "EXCITER", "DE-ESSER", "TRANSIENT"}, kInsNone);
    p[kInsAmount] = lin("Insert Amount", "%", 0.0, 100.0, 0.0, 0);
    p[kInsTone] = lin("Insert Tone", "", -100.0, 100.0, 0.0, 0);
    p[kInsExpand] = toggle("Insert Expand", false);
    p[kInsExpand].display = true;
    p[kStereo] = list("Stereo Mode", {"STEREO", "DUAL", "M/S"}, kStereoLinked);
    p[kChanLink] = toggle("Channel Link", false);
    p[kWidthMode] = list("Width Mode", {"NORMAL", "MAX WIDTH"}, 0);
    p[kPan] = lin("Pan", "", -100.0, 100.0, 0.0, 0);
    p[kProtect] = toggle("Protect Lows", false);
    p[kReverse] = toggle("Reverse", false);
    p[kMonitor] = list("Monitor", {"STEREO", "MONO"}, 0);
    p[kCal] = lin("VU Cal", "dB", -18.0, 18.0, 0.0, 1);
    p[kCal].display = true;
    p[kVuSource] = list("VU Source", {"INPUT", "POST", "GR"}, 1);
    p[kVuSource].display = true;
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kProtectFreq] = logp("Protect Lows Freq", "Hz", 20.0, 500.0, 120.0, 0);
    p[kMonSel] = list("Monitor Select", {"ALL", "L", "R", "M", "S"}, kMonAll);
    p[kOutLink] = toggle("Output Linked", true);
    p[kOutL] = lin("Output L", "dB", -60.0, 12.0, 0.0, 1);
    p[kOutL].offText = "-INF";
    p[kOutR] = lin("Output R", "dB", -60.0, 12.0, 0.0, 1);
    p[kOutR].offText = "-INF";
    p[kFader] = lin("Fader", "dB", -60.0, 12.0, 0.0, 1);
    p[kFader].offText = "-INF";
    p[kMute] = toggle("Mute", false);
    p[kSolo] = toggle("Solo", false);
    p[kBypass] = toggle("Master Bypass", false);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Studio Clean", {{kHpf, 30.0}, {kCompThr, -18.0}, {kCompRatio, 2.0}, {kLmfGain, -1.5}, {kOutL, 4.0}, {kOutR, 4.0}}},
        {"Kick Punch", {{kName, 0}, {kLfType, kBellType}, {kLfFreq, 60.0}, {kLfGain, 3.0}, {kLmfFreq, 350.0}, {kLmfGain, -4.0}, {kHmfFreq, 4000.0},
                        {kHmfGain, 2.5}, {kCompType, kFast}, {kCompThr, -16.0}, {kCompRatio, 4.0}, {kGateThr, -40.0}, {kGateRange, 20.0}, {kOutL, 5.0}, {kOutR, 5.0}}},
        {"808 Solid", {{kName, 3}, {kLfFreq, 50.0}, {kLfGain, 2.0}, {kLpf, 8000.0}, {kCompType, kConsole}, {kCompThr, -14.0}, {kCompRatio, 3.0},
                       {kProtect, 1.0}, {kProtectFreq, 150.0}, {kIns, kInsTube}, {kInsAmount, 30.0}}},
        {"Hats Crisp", {{kName, 2}, {kHpf, 300.0}, {kHfGain, 2.5}, {kHmfFreq, 7000.0}, {kHmfGain, -1.5}, {kIns, kInsDeEss}, {kInsAmount, 30.0}, {kOutL, 2.0}, {kOutR, 2.0}}},
        {"Lead Vocal", {{kName, 13}, {kHpf, 90.0}, {kLmfFreq, 300.0}, {kLmfGain, -2.0}, {kHmfFreq, 3500.0}, {kHmfGain, 2.0}, {kHfGain, 2.0},
                        {kCompThr, -20.0}, {kCompRatio, 3.0}, {kIns, kInsDeEss}, {kInsAmount, 50.0}, {kOutL, 8.0}, {kOutR, 8.0}}},
        {"Banjo Bright", {{kName, 7}, {kHpf, 120.0}, {kLmfFreq, 500.0}, {kLmfGain, -2.0}, {kHfGain, 2.0}, {kCompThr, -16.0}, {kCompRatio, 2.5},
                          {kIns, kInsTransient}, {kInsAmount, 30.0}, {kOutL, 5.0}, {kOutR, 5.0}}},
        {"Fiddle Smooth", {{kName, 9}, {kHpf, 180.0}, {kHmfFreq, 2500.0}, {kHmfGain, -2.0}, {kCompType, kConsole}, {kCompThr, -18.0},
                           {kCompRatio, 2.0}, {kIns, kInsTape}, {kInsAmount, 30.0}, {kOutL, 4.0}, {kOutR, 4.0}}},
        {"Drum Bus Glue", {{kName, 20}, {kCompType, kConsole}, {kCompThr, -12.0}, {kCompRatio, 2.0}, {kCompMix, 60.0}, {kIns, kInsTape},
                           {kInsAmount, 25.0}, {kWidth, 110.0}}},
    };
}

std::vector<std::pair<int, double>> linkedMoves(const std::vector<double>& v, int p, double old) {
    std::vector<std::pair<int, double>> m;
    if (v.size() < static_cast<std::size_t>(kNumParams) || v[kOutLink] < 0.5) return m;
    const double d = v[static_cast<std::size_t>(p)] - old;
    if (p == kOutL) m.emplace_back(kOutR, std::clamp(v[kOutR] + d, -60.0, 12.0));
    else if (p == kOutR) m.emplace_back(kOutL, std::clamp(v[kOutL] + d, -60.0, 12.0));
    return m;
}

} // namespace hem::stemcouncil
