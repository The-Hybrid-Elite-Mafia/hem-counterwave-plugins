// HEM ThroatShift - parameter table, stock shapes and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ThroatShiftParams.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::throat {
using namespace hem::rack;

double stockShape(int shape, double p) {
    p -= std::floor(p);
    switch (shape) {
    case kTriangle: return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;
    case kSawUp: return 2.0 * p - 1.0;
    case kSawDown: return 1.0 - 2.0 * p;
    case kSquare: return p < 0.5 ? 1.0 : -1.0;
    case kRandom: {
        // repeatable stepped random: 8 steps per cycle from a fixed hash
        const int k = static_cast<int>(p * 8.0);
        const unsigned h = (static_cast<unsigned>(k) * 2654435761u) ^ 0x5bd1e995u;
        return static_cast<double>((h >> 8) & 0xffff) / 32767.5 - 1.0;
    }
    default: return std::sin(2.0 * std::numbers::pi * p);
    }
}

double shapeAt(int shape, bool seq, int steps, double phaseDeg, double warpPct, const double* points, double p) {
    p += phaseDeg / 360.0;
    p -= std::floor(p);
    // WARP: the first half of the cycle is squeezed into a shorter time (up to 10 x faster), the second half stretched
    const double k = 0.5 * (1.0 - 0.9 * std::clamp(warpPct, 0.0, 100.0) / 100.0);
    p = p < k ? 0.5 * p / k : 0.5 + 0.5 * (p - k) / (1.0 - k);
    if (seq) {
        const int n = std::clamp(steps, 1, 32);
        p = std::min(std::floor(p * n) / n, 1.0 - 1e-9);
    }
    if (shape != kDrawn) return stockShape(shape, p);
    const double x = p * kPoints;
    const int i0 = std::clamp(static_cast<int>(x), 0, kPoints - 1), i1 = (i0 + 1) % kPoints;
    if (seq) return points[i0];
    const double f = x - i0;
    return points[i0] * (1.0 - f) + points[i1] * f;
}

std::vector<Param> params() {
    std::vector<Param> p(kNumParams);
    // zero rule: PITCH / FORMANT / LINK OFFSET and every modulation depth at 0, FLATTEN off = the voice passes
    // unchanged (MIX 100 % is the working setting of an insert effect). Rates, times, steps and LEVEL 100 % are the
    // modulators' working numbers.
    p[kFlatten] = toggle("Flatten", false);
    std::vector<std::string> notes = {"NEAREST", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    p[kNote] = list("Flatten Note", notes, 0);
    p[kRange] = lin("Flatten Range", "%", 0.0, 100.0, 100.0, 0);
    p[kPitch] = lin("Pitch", "st", -12.0, 12.0, 0.0, 2);
    p[kLink] = lin("Link Offset", "st", -12.0, 12.0, 0.0, 2);
    p[kFine] = toggle("Fine", false);
    p[kFormant] = lin("Formant", "st", -12.0, 12.0, 0.0, 2);
    const char* src[4] = {"M1", "M2", "AM", "PT"};
    for (int s = 0; s < 4; ++s) {
        p[kPitchM1 + s] = lin(std::string("Pitch ") + src[s], "%", -100.0, 100.0, 0.0, 0);
        p[kFormM1 + s] = lin(std::string("Formant ") + src[s], "%", -100.0, 100.0, 0.0, 0);
    }
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 100.0, 0);
    const std::vector<std::string> shapes = {"SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM", "DRAWN"};
    for (int m = 0; m < 2; ++m) {
        const std::string n = m == 0 ? "M1 " : "M2 ";
        const int o = m == 0 ? kM1Mode : kM2Mode;
        p[o] = list(n + "Mode", {"LFO", "SEQ"}, kLfo);
        const int rate = m == 0 ? kM1Rate : kM2Rate;
        p[rate] = logp(n + "Rate", "Hz", 0.05, 20.0, 1.0, 2);
        p[rate + 1] = toggle(n + "Sync", false);
        p[rate + 2] = lin(n + "Phase", "deg", 0.0, 360.0, 0.0, 0);
        p[rate + 3] = lin(n + "Warp", "%", 0.0, 100.0, 0.0, 0);
        p[rate + 4] = lin(n + "Smooth", "%", 0.0, 100.0, 0.0, 0);
        p[rate + 5] = lin(n + "Level", "%", 0.0, 100.0, 100.0, 0);
        p[rate + 6] = list(n + "Shape", shapes, kSine);
    }
    p[kM2Steps] = lin("M2 Steps", "", 1.0, 32.0, 16.0, 0);
    p[kAmLive] = toggle("AM Live Input", true);
    p[kAmAttack] = logp("AM Attack", "ms", 0.5, 200.0, 10.0, 1);
    p[kAmRelease] = logp("AM Release", "ms", 10.0, 2000.0, 200.0, 0);
    p[kAmLevel] = lin("AM Level", "%", 0.0, 100.0, 100.0, 0);
    p[kPtLive] = toggle("PT Live Input", true);
    p[kPtSmooth] = lin("PT Smooth", "%", 0.0, 100.0, 0.0, 0);
    p[kPtOffset] = lin("PT Offset", "st", -24.0, 24.0, 0.0, 1);
    p[kPtLevel] = lin("PT Level", "%", 0.0, 100.0, 100.0, 0);
    // routing helper: picks a source and a target and writes DEPTH into that depth knob (ASSIGN / CLEAR)
    p[kRouteSource] = list("Route Source", {"M1", "M2", "AM", "PT"}, 0);
    p[kRouteTarget] = list("Route Target", {"PITCH", "FORMANT"}, 0);
    p[kRouteDepth] = lin("Route Depth", "%", -100.0, 100.0, 0.0, 0);
    p[kRouteSource].display = p[kRouteTarget].display = p[kRouteDepth].display = true;
    p[kBypass] = toggle("Bypass", false);
    for (int k = 0; k < kPoints; ++k) {
        p[kM1Pts + k] = lin("M1 Point " + std::to_string(k + 1), "", -1.0, 1.0, 0.0, 3);
        p[kM2Pts + k] = lin("M2 Point " + std::to_string(k + 1), "", -1.0, 1.0, 0.0, 3);
        p[kM1Pts + k].hidden = p[kM2Pts + k].hidden = true;
    }
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Deep Throat Lead", {{kFormant, -3.0}}},
        {"Small Throat Lead", {{kFormant, 2.5}}},
        {"Octave Down Monster", {{kPitch, -12.0}, {kFormant, -2.0}}},
        {"Pitch Up, Same Voice", {{kPitch, 5.0}}},
        {"Robot Flatten", {{kFlatten, 1.0}, {kRange, 100.0}}},
        {"Gentle Tune To A", {{kFlatten, 1.0}, {kNote, 10.0}, {kRange, 60.0}}},
        {"Formant Wobble", {{kFormM1, 40.0}, {kM1Rate, 0.8}, {kM1Shape, kTriangle}}},
        {"Vibrato", {{kPitchM1, 4.0}, {kM1Rate, 5.5}}},
        {"Stutter Steps", {{kPitchM2, 60.0}, {kM2Mode, kSeq}, {kM2Steps, 8.0}, {kM2Rate, 2.0}, {kM2Shape, kRandom}}},
        {"Talking Envelope", {{kFormAM, 60.0}, {kAmAttack, 5.0}, {kAmRelease, 120.0}}},
        {"Pitch Follows Pitch", {{kFormPT, 30.0}, {kPtSmooth, 40.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::throat
