// HEM Optical Compressor - plugin definition: ids, faceplate and help page (Plate Vault "HEM OPTICAL COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "OpticalCompressorEngine.h"
#include "RackCompUi.h"
#include "RackFactory.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;
using namespace hem::rackcomp;

namespace hem::opticalcomp {
namespace {

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("OPTICAL COMPRESSOR", "SMOOTH LIGHT-CELL LEVELLING", "LIGHT CELL  -  MEMORY RELEASE  -  SIDE-CHAIN INT / HPF / EXT");

    // ================= row A: THRESHOLD | IN | VU INPUT | VU OUTPUT | OUT | RATIO
    const double aT = 250, aB = 590;
    KnobStyle big;
    big.tickCount = 9;
    b.panel(CRect(120, aT, 410, aB), "THRESHOLD", col::cyan, 18.0);
    b.knob(kThreshold, 265, 425, 180, "", big, true, "-40", "0");

    ui::ledMeters(b, CRect(422, aT, 518, aB), false);
    b.panel(CRect(530, aT, 836, aB), "VU INPUT", col::cyan, 16.0);
    ui::vu(b, kTVuIn, CRect(540, aT + 40, 826, aT + 232), "VU");
    b.panel(CRect(842, aT, 1148, aB), "VU OUTPUT", col::amber, 16.0);
    ui::vu(b, kTVuOut, CRect(852, aT + 40, 1138, aT + 232), "VU");
    b.readout(CRect(540, aT + 250, 1138, aT + 280), [](UiContext& c) {
        char s[96];
        std::snprintf(s, sizeof s, "VU in %+.1f   -   reduction %.1f dB   -   VU out %+.1f", static_cast<double>(c.tele(kTVuIn)),
                      static_cast<double>(c.tele(kTGr)), static_cast<double>(c.tele(kTVuOut)));
        return std::string(s);
    }, 14.0, col::amber, true);
    b.label(CRect(540, aT + 290, 1138, aT + 320), "0 VU = -18 dBFS", 12.0, col::dim);
    ui::ledMeters(b, CRect(1160, aT, 1256, aB), true);

    b.panel(CRect(1268, aT, 1558, aB), "RATIO", col::amber, 18.0);
    KnobStyle rk;
    rk.arc = col::amber;
    rk.tickCount = 5;
    b.knob(kRatio, 1413, 425, 160, "", rk, true);
    b.stepLabels(kRatio, 1413, 425, 112, 12.5);

    // ================= row B: ATTACK  RELEASE  KNEE  MAKEUP  MIX
    const double bT = 602, bB = 795;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    KnobStyle k;
    const double cy = 698, d = 100;
    const double step = (1558.0 - 120.0) / 5.0;
    const auto cx = [&](int i) { return 120.0 + step * (i + 0.5); };
    b.knob(kAttack, cx(0), cy, d, "ATTACK", k, true, "1 ms", "300 ms");
    b.knob(kRelease, cx(1), cy, d, "RELEASE", k, true, "10 ms", "3 s");
    KnobStyle kk;
    kk.tickCount = 3;
    // KNEE: three positions; its name sits higher so the MED mark above the dial stays readable
    b.label(CRect(cx(2) - 80, bT + 10, cx(2) + 80, bT + 34), "KNEE", 18.0, col::label);
    b.knob(kKnee, cx(2), cy + 8, 88, "", kk, true);
    b.stepLabels(kKnee, cx(2), cy + 8, 62, 12.0);
    KnobStyle mk;
    mk.arc = col::amber;
    mk.origin = 12.0 / 36.0; // arc grows from 0 dB
    b.knob(kMakeup, cx(3), cy, d, "MAKEUP", mk, true, "-12 dB", "+24 dB");
    KnobStyle xk;
    xk.arc = col::amber;
    b.knob(kMix, cx(4), cy, d, "MIX", xk, true, "0%", "100%");

    // ================= row L: the light cell | GAIN REDUCTION 0..24
    const double lT = 807, lB = 915;
    b.panel(CRect(120, lT, 600, lB), "OPTO CELL", col::amber, 15.0);
    ui::lamp(b, CRect(140, lT + 26, 270, lB - 4), kTCell, CColor(255, 150, 40, 255), "OPTICAL CELL");
    ui::lamp(b, CRect(295, lT + 26, 425, lB - 4), kTCell, CColor(255, 200, 90, 255), "LAMP");
    ui::lamp(b, CRect(450, lT + 26, 580, lB - 4), kTMemory, CColor(255, 110, 30, 255), "PHOTO RESISTOR");
    ui::grBar(b, CRect(612, lT, 1558, lB), 24.0, {0, 2, 4, 6, 8, 10, 12, 16, 20, 24}, false);

    // ================= row C: MODE | cell readout | SIDECHAIN
    const double cT = 927, cB = 1023;
    b.panel(CRect(120, cT, 470, cB), "MODE", col::cyan, 15.0);
    b.select(kMode, kClean, CRect(136, cT + 42, 236, cT + 80), "CLEAN", 14.0, col::cyan);
    b.select(kMode, kSmooth, CRect(245, cT + 42, 345, cT + 80), "SMOOTH", 14.0, col::amber);
    b.select(kMode, kVintage, CRect(354, cT + 42, 454, cT + 80), "VINTAGE", 14.0, col::amber);
    b.panel(CRect(482, cT, 1196, cB), "CELL", col::amber, 15.0);
    b.readout(CRect(500, cT + 42, 1178, cT + 80), [](UiContext& c) {
        char s[120];
        const double cell = c.tele(kTCell), mem = c.tele(kTMemory);
        std::snprintf(s, sizeof s, "lamp %3.0f%%   -   photo resistor memory %3.0f%%   -   %s", cell * 100.0, mem * 100.0,
                      mem > 0.25 ? "slow release (it remembers the loud part)" : cell > 0.05 ? "levelling" : "at rest");
        return std::string(s);
    }, 14.0, col::amber, true);
    b.panel(CRect(1208, cT, 1558, cB), "SIDECHAIN", col::cyan, 15.0);
    b.select(kSidechain, kScInt, CRect(1224, cT + 42, 1324, cT + 80), "INT", 14.0, col::cyan);
    b.select(kSidechain, kScHpf, CRect(1333, cT + 42, 1433, cT + 80), "HPF", 14.0, col::amber);
    b.select(kSidechain, kScExt, CRect(1442, cT + 42, 1542, cT + 80), "EXT", 14.0, col::amber);
    b.readout(CRect(1300, cT + 6, 1546, cT + 26), [](UiContext& c) {
        const int s = static_cast<int>(std::lround(c.plain(kSidechain)));
        if (s == kScHpf) return std::string("detector: lows below 100 Hz ignored");
        if (s == kScExt) return c.tele(kTKeyExt) > 0.5f ? std::string("key: side-chain input") : std::string("no side-chain signal");
        return std::string("detector: this track");
    }, 11.0, col::dim, false);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::opticalcomp

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Optical Compressor";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x4F50544F, 0x7C04E95A, 0x00000001}, c[4] = {0x48454D52, 0x4F50544F, 0x7C04E95A, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::opticalcomp::params();
        i.presets = hem::opticalcomp::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::opticalcomp::OpticalCompressorEngine>(); };
        i.buildUi = &hem::opticalcomp::buildUi;
        i.help = {
            "OPTICAL COMPRESSOR  -  smooth, musical levelling for vocals, fiddle, banjo, bass and 808 body.",
            "A lamp shines on a light cell: the louder the track, the brighter the lamp, the more the cell turns it down.",
            "THRESHOLD: where levelling starts (dBFS). Starts at 0 = nothing is touched; turn it down until the lamps glow.",
            "RATIO 1.5:1 .. 12:1: how hard it levels. KNEE SOFT / MED / HARD: how gradually it starts.",
            "ATTACK 1-300 ms: the cell reacts slower to small changes on its own (that is the opto sound).",
            "RELEASE 10 ms-3 s: the fast part of letting go; after long loud parts the PHOTO RESISTOR stays dim and",
            "      lets go slowly on its own (memory). That is what keeps vocals even without pumping.",
            "MAKEUP -12..+24 dB: level after levelling. MIX: blend with the untouched sound.",
            "MODE: CLEAN. SMOOTH = softer knee and 1.6x longer release. VINTAGE = softer knee, feedback and warm colour.",
            "SIDECHAIN: INT = the track itself. HPF = ignores lows below 100 Hz. EXT = another track pushes this one down.",
            "VU INPUT / OUTPUT: average level (0 VU = -18 dBFS). GAIN REDUCTION: dB turned down now (0..24).",
            "Presets, A/B, audition and export are in the bottom bar. Click this page to close it.",
        };
        using namespace hem::opticalcomp;
        // the generic test signal sits around the threshold so every control can be heard; SOFT knee as the base so moving
        // KNEE to HARD changes the sound
        i.testSetup = {{kThreshold, -4.0}, {kMix, 70.0}, {kKnee, kSoft}};
        // EXT listens only to the (silent) side-chain bus in the generic test: moving it stops the compression, which
        // the test hears; the ducking itself is proven by opto_external_key_ducks
        i.testSkip = {};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Optical Compressor", 0x48454D52, 0x4F50544F, 0x7C04E95A, 0x00000001, 0x48454D52, 0x4F50544F, 0x7C04E95A, 0x00000002,
                 "Fx|Dynamics")
