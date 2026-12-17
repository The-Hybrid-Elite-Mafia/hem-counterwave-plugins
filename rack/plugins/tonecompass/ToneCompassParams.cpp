// HEM ToneCompass - parameter table, presets, built-in target curves.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ToneCompassParams.h"

#include <algorithm>
#include <string>

namespace hem::tonecompass {
using namespace hem::rack;

namespace {
// long-term tonal shapes per band (25 Hz .. 16 kHz), measured-style starting points relative to pink noise
constexpr double kInst[kNumInstruments][kBands] = {
    {-6, -1, 1, 1, 0.5, 0, -0.5, -1, -1.5, -2, -2.5, -3, -4, -5, -6.5, -9},          // MIX
    {-6, 0, 1, 0, -1, -2, -3, -3, -3, -3, -3, -3, -3, -4, -5, -7},                   // DRUM BUS
    {-30, -24, -12, -3, 0, 1, 1, 0.5, 0, 0, 0.5, 1, 0, -2, -4, -8},                  // MALE VOCAL
    {-36, -30, -20, -10, -3, 0, 1, 1, 0.5, 0, 0.5, 1, 0.5, -1, -3, -7},              // FEMALE VOCAL
    {-30, -24, -12, -4, -1, 0, 0.5, 0.5, 0.5, 1, 1.5, 2, 1, -1, -3, -7},             // RAP VOCAL
    {-6, 2, 3, 1, -2, -4, -6, -8, -9, -9, -8, -7, -8, -10, -14, -20},                // KICK
    {-2, 3, 3, 0, -4, -8, -12, -16, -20, -24, -26, -28, -30, -32, -34, -36},         // 808 / SUB
    {-40, -36, -32, -28, -24, -20, -16, -12, -8, -5, -3, -1, 0, 0, -1, -3},          // HI-HATS
    {-6, 0, 2, 2, 1, 0, -2, -4, -6, -7, -8, -10, -12, -15, -18, -22},                // BASS GUITAR
    {-24, -18, -10, -4, -1, 0, 0, -1, -2, -2, -2, -2, -3, -4, -6, -9},               // ACOUSTIC GUITAR
    {-30, -22, -12, -5, -1, 0, 0, 0, 0, -1, -1, -2, -5, -9, -14, -20},               // ELECTRIC GUITAR
    {-36, -30, -22, -14, -8, -3, 0, 0, 0, 0, 0, -1, -2, -4, -7, -11},                // BANJO
    {-40, -34, -26, -18, -10, -3, 0, 1, 1, 0, 0, -1, -3, -5, -8, -12},               // FIDDLE
    {-40, -34, -26, -18, -10, -5, -1, 0, 1, 1, 0, -2, -5, -8, -12, -16},             // HARMONICA
    {-20, -12, -6, -2, 0, 0, 0, -1, -2, -3, -4, -5, -7, -9, -12, -16},               // KEYS
    {-12, -6, -2, 0, 0, 0, 0, -1, -1, -2, -2, -3, -3, -4, -6, -9},                   // SYNTH
};
constexpr double kCat[kNumCategories][kBands] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},                                 // NEUTRAL
    {1.5, 1.5, 1.3, 1.1, 0.9, 0.7, 0.4, 0.2, 0, -0.2, -0.4, -0.7, -0.9, -1.1, -1.3, -1.5}, // WARM
    {-1.5, -1.3, -1.1, -0.9, -0.7, -0.4, -0.2, 0, 0.2, 0.4, 0.7, 0.9, 1.1, 1.3, 1.5, 1.5}, // BRIGHT
    {0, 0, 0, -0.5, -1, -1, -0.5, 0, 0.5, 1, 2, 2, 1.5, 0.5, 0, 0},                   // VOCAL (presence, less mud)
    {1, 2, 2, 1, 0, -0.5, -1, -1.5, -1.5, -1, -0.5, 0, 1, 1.5, 2, 2},                 // MODERN (smile)
    {-3, -2, -1, 0, 0.5, 1, 1, 1, 1, 1, 0.5, 0, -0.5, -1, -2, -3},                    // VINTAGE (band-limited, warm mids)
};
} // namespace

std::array<double, kBands> builtInTarget(int instrument, int category) {
    std::array<double, kBands> t{};
    const int i = std::clamp(instrument, 0, kNumInstruments - 1), c = std::clamp(category, 0, kNumCategories - 1);
    for (int b = 0; b < kBands; ++b) t[static_cast<std::size_t>(b)] = kInst[i][b] + kCat[c][b];
    return t;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: PROCESSING AMOUNT 0 (no automatic change), node GAINs 0, TILT / OFFSET / BALANCE / IN / OUT 0, filters OFF.
    // Working numbers kept from the plate: CUT -6 / BOOST +6, zone limits, DYNAMIC-STATIC 50, ATTACK 10 / RELEASE 250 ms,
    // DETAIL 80, PIVOT 1 kHz, side-chain LEVEL -24 dBFS, WET/DRY 100.
    p[kInstrument] = list("Instrument", {"MIX", "DRUM BUS", "MALE VOCAL", "FEMALE VOCAL", "RAP VOCAL", "KICK", "808 / SUB", "HI-HATS", "BASS GUITAR",
                                         "ACOUSTIC GTR", "ELECTRIC GTR", "BANJO", "FIDDLE", "HARMONICA", "KEYS", "SYNTH"}, 0);
    p[kCategory] = list("Category", {"NEUTRAL", "WARM", "BRIGHT", "VOCAL", "MODERN", "VINTAGE"}, 0);
    p[kLearn] = toggle("Learn", false);
    p[kShowTarget] = toggle("Show Target", true);
    p[kShowTarget].display = true;
    p[kTarget] = list("Target Slot", {"1", "2", "3", "4", "5"}, 0);
    p[kAmount] = lin("Processing Amount", "%", 0.0, 200.0, 0.0, 0);
    p[kCut] = lin("Cut", "dB", -24.0, 0.0, -6.0, 1);
    p[kBoost] = lin("Boost", "dB", 0.0, 24.0, 6.0, 1);
    p[kHearCut] = toggle("Hear Cut Change", false);
    p[kHearBoost] = toggle("Hear Boost Change", false);
    p[kDynStatic] = lin("Dynamic / Static", "%", 0.0, 100.0, 50.0, 0);
    p[kLockTarget] = toggle("Lock Target", false);
    p[kSel] = list("Selected Node", {"1", "2", "3", "4", "5", "6", "7", "8"}, 0);
    const double nf[kNodes] = {60, 150, 400, 1000, 2500, 5000, 10000, 16000};
    for (int n = 0; n < kNodes; ++n) {
        const std::string s = "Node " + std::to_string(n + 1) + " ";
        p[static_cast<std::size_t>(np(n, kNFreq))] = logp(s + "Freq", "Hz", 20.0, 20000.0, nf[n], 0);
        p[static_cast<std::size_t>(np(n, kNGain))] = lin(s + "Gain", "dB", -24.0, 24.0, 0.0, 1);
        p[static_cast<std::size_t>(np(n, kNQ))] = logp(s + "Q", "", 0.1, 10.0, 0.7, 2);
        p[static_cast<std::size_t>(np(n, kNType))] =
            list(s + "Type", {"LOW SHELF", "BELL", "PEAKING", "HIGH SHELF"}, n == 0 ? kLowShelf : n == kNodes - 1 ? kHighShelf : kBell);
        p[static_cast<std::size_t>(np(n, kNOn))] = toggle(s + "Enable", true);
    }
    p[kSolo] = toggle("Solo Node", false);
    p[kHpFreq] = logp("High Pass", "Hz", 20.0, 20000.0, 20.0, 0);
    p[kHpFreq].offText = "OFF";
    p[kHpSlope] = list("HP Slope", {"6", "12", "24", "48"}, k12);
    p[kLpFreq] = logp("Low Pass", "Hz", 1000.0, 20000.0, 20000.0, 0);
    p[kLpSlope] = list("LP Slope", {"6", "12", "24", "48"}, k12);
    const char* zn[kZones] = {"Low", "Low-Mid", "High-Mid", "High"};
    const double zb[kZones] = {8.0, 6.0, 6.0, 6.0};
    for (int z = 0; z < kZones; ++z) {
        p[static_cast<std::size_t>(zp(z, 0))] = lin(std::string(zn[z]) + " Cut Limit", "dB", -24.0, 0.0, -12.0, 1);
        p[static_cast<std::size_t>(zp(z, 1))] = lin(std::string(zn[z]) + " Boost Limit", "dB", 0.0, 24.0, zb[z], 1);
    }
    p[kTiltMode] = list("Tilt Mode", {"FULL", "TOP", "BOTTOM", "FLAT"}, kTiltFull);
    p[kPivot] = logp("Pivot Freq", "Hz", 50.0, 10000.0, 1000.0, 0);
    p[kTilt] = lin("Tilt Amount", "dB", -12.0, 12.0, 0.0, 1);
    p[kOffset] = lin("Offset", "dB", -12.0, 12.0, 0.0, 1);
    p[kScOn] = toggle("Mix Aware", false);
    p[kScLevel] = lin("Side-chain Level", "dBFS", -60.0, 0.0, -24.0, 1);
    p[kScListen] = toggle("Side-chain Listen", false);
    p[kAttack] = logp("Attack", "ms", 0.1, 500.0, 10.0, 1);
    p[kRelease] = logp("Release", "ms", 10.0, 5000.0, 250.0, 0);
    p[kDetail] = lin("Detail", "%", 0.0, 100.0, 80.0, 0);
    p[kAutoMakeup] = toggle("Auto Makeup", false);
    p[kLimiter] = toggle("Limiter", false);
    p[kMix] = lin("Wet / Dry", "%", 0.0, 100.0, 100.0, 0);
    p[kLock] = toggle("Lock Curve", false);
    p[kPolarity] = toggle("Polarity", false);
    p[kStereo] = list("Stereo", {"LINKED", "SPLIT L/R", "M/S"}, kLinked);
    p[kBalance] = lin("Balance", "", -100.0, 100.0, 0.0, 0);
    p[kInGain] = lin("Input Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kOutGain] = lin("Output Gain", "dB", -24.0, 24.0, 0.0, 1);
    p[kShowInput] = toggle("Display Input", true);
    p[kShowInput].display = true;
    p[kShowProc] = toggle("Display Processing", true);
    p[kShowProc].display = true;
    p[kBypass] = toggle("Master Bypass", false);
    for (int s = 0; s < kSlots; ++s) {
        p[static_cast<std::size_t>(slotFlag(s))] = toggle("Target " + std::to_string(s + 1) + " Learned", false);
        p[static_cast<std::size_t>(slotFlag(s))].hidden = true;
        for (int b = 0; b < kBands; ++b) {
            Param& q = p[static_cast<std::size_t>(slotBand(s, b))];
            q = lin("Target " + std::to_string(s + 1) + " Band " + std::to_string(b + 1), "dB", -60.0, 60.0, 0.0, 2);
            q.hidden = true;
        }
    }
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Clean", {{kInstrument, 2}, {kCategory, 3}, {kAmount, 70.0}, {kHpFreq, 80.0}, {kHpSlope, k24}, {kLimiter, 1.0}}},
        {"Rap Vocal Forward", {{kInstrument, 4}, {kCategory, 3}, {kAmount, 80.0}, {kHpFreq, 90.0}, {kDynStatic, 30.0}, {kLimiter, 1.0}}},
        {"Mix Polish", {{kInstrument, 0}, {kCategory, 0}, {kAmount, 50.0}, {kDynStatic, 80.0}, {kDetail, 50.0}, {kLimiter, 1.0}}},
        {"Warm Mix", {{kInstrument, 0}, {kCategory, 1}, {kAmount, 60.0}, {kDynStatic, 80.0}, {kLimiter, 1.0}}},
        {"Banjo Sparkle", {{kInstrument, 11}, {kCategory, 2}, {kAmount, 70.0}, {kHpFreq, 100.0}, {kLimiter, 1.0}}},
        {"Fiddle Smooth", {{kInstrument, 12}, {kCategory, 1}, {kAmount, 70.0}, {kHpFreq, 150.0}, {zp(2, 1), 3.0}, {kLimiter, 1.0}}},
        {"808 Focus", {{kInstrument, 6}, {kCategory, 0}, {kAmount, 60.0}, {kLpFreq, 8000.0}, {kDynStatic, 90.0}, {kLimiter, 1.0}}},
        {"Hi-Hat Air", {{kInstrument, 7}, {kCategory, 2}, {kAmount, 60.0}, {kHpFreq, 300.0}, {kLimiter, 1.0}}},
        {"Make Room (side-chain)", {{kInstrument, 0}, {kAmount, 30.0}, {kScOn, 1.0}, {kScLevel, -30.0}, {kLimiter, 1.0}}},
    };
}

} // namespace hem::tonecompass
