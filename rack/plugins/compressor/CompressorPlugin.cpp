// HEM Compressor - plugin definition: ids, faceplate and help page (Plate Vault "HEM COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "CompressorEngine.h"
#include "RackCompUi.h"
#include "RackFactory.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;
using namespace hem::rackcomp;

namespace hem::compressor {
namespace {

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("COMPRESSOR", "ALL-ROUND DYNAMICS CONTROL", "CLEAN / PUNCH / VINTAGE  -  SOFT KNEE  -  SIDE-CHAIN HPF / EXT");

    // ================= row A: THRESHOLD | IN | COMPRESSION needle | OUT | RATIO
    const double aT = 250, aB = 600;
    KnobStyle big;
    big.tickCount = 13;
    b.panel(CRect(120, aT, 440, aB), "THRESHOLD", col::cyan, 18.0);
    b.knob(kThreshold, 280, 430, 190, "", big, true, "-60", "0");

    ui::ledMeters(b, CRect(452, aT, 572, aB), false);
    ui::ledMeters(b, CRect(1106, aT, 1226, aB), true);

    b.panel(CRect(584, aT, 1094, aB), "", col::amber);
    NeedleStyle gr;
    gr.reduction = true;
    gr.dbMax = 30.0;
    gr.marks = {0, 3, 5, 7, 10, 15, 20, 30};
    gr.title = "COMPRESSION";
    b.needle(kTGr, CRect(604, aT + 20, 1074, aT + 270), gr);
    b.readout(CRect(604, aT + 284, 1074, aT + 314), [](UiContext& c) {
        char s[96];
        const int r = static_cast<int>(std::lround(c.plain(kRatio)));
        static const char* rt[7] = {"1:1", "2:1", "4:1", "8:1", "12:1", "20:1", "inf:1"};
        std::snprintf(s, sizeof s, "%s above %.1f dBFS  -  now %.1f dB", rt[std::clamp(r, 0, 6)], c.plain(kThreshold), static_cast<double>(c.tele(kTGr)));
        return std::string(s);
    }, 14.0, col::amber, true);

    b.panel(CRect(1238, aT, 1558, aB), "RATIO", col::amber, 18.0);
    KnobStyle rk;
    rk.arc = col::amber;
    rk.tickCount = 7;
    b.knob(kRatio, 1398, 430, 170, "", rk, true);
    b.stepLabels(kRatio, 1398, 430, 118, 13.0);

    // ================= row B: ATTACK  RELEASE  KNEE  MAKEUP  MIX
    const double bT = 612, bB = 815;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    KnobStyle k;
    const double cy = 712, d = 104;
    const double step = (1558.0 - 120.0) / 5.0;
    const auto cx = [&](int i) { return 120.0 + step * (i + 0.5); };
    b.knob(kAttack, cx(0), cy, d, "ATTACK", k, true, "0.1 ms", "100 ms");
    b.knob(kRelease, cx(1), cy, d, "RELEASE", k, true, "10 ms", "2.0 s");
    b.knob(kKnee, cx(2), cy, d, "KNEE", k, true, "HARD", "SOFT");
    KnobStyle mk;
    mk.arc = col::amber;
    b.knob(kMakeup, cx(3), cy, d, "MAKEUP", mk, true, "0 dB", "+24 dB");
    b.knob(kMix, cx(4), cy, d, "MIX", mk, true, "0%", "100%");

    // ================= row C: MODE | GAIN REDUCTION | SIDECHAIN
    const double cT = 826, cB = 922;
    b.panel(CRect(120, cT, 470, cB), "MODE", col::cyan, 15.0);
    b.select(kMode, kClean, CRect(136, cT + 42, 236, cT + 80), "CLEAN", 14.0, col::cyan);
    b.select(kMode, kPunch, CRect(245, cT + 42, 345, cT + 80), "PUNCH", 14.0, col::amber);
    b.select(kMode, kVintage, CRect(354, cT + 42, 454, cT + 80), "VINTAGE", 14.0, col::amber);
    ui::grBar(b, CRect(482, cT, 1196, cB), 20.0, {0, 1, 2, 3, 5, 7, 10, 15, 20}, true);
    b.panel(CRect(1208, cT, 1558, cB), "SIDECHAIN", col::cyan, 15.0);
    b.select(kSidechain, kScOff, CRect(1224, cT + 42, 1324, cT + 80), "OFF", 14.0, col::cyan);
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
} // namespace hem::compressor

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Compressor";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x434F4D50, 0x5E2B91C4, 0x00000001}, c[4] = {0x48454D52, 0x434F4D50, 0x5E2B91C4, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::compressor::params();
        i.presets = hem::compressor::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::compressor::CompressorEngine>(); };
        i.buildUi = &hem::compressor::buildUi;
        i.help = {
            "COMPRESSOR  -  all-round compressor for vocals, instruments, drums and buses.",
            "THRESHOLD: where squeezing starts (dBFS). Starts at 0 = nothing is touched; turn it down until the needle moves.",
            "RATIO: how hard it squeezes above the threshold. 2:1 gentle, 4:1 firm, 8:1-20:1 heavy, inf:1 = a limiter.",
            "ATTACK: how fast it grabs. Short = tames peaks; longer (10-30 ms) lets the hit punch through first.",
            "RELEASE: how fast it lets go. Short = lively and pumpy; long = smooth and steady.",
            "KNEE: HARD squeezes right at the threshold; turn toward SOFT for a gradual, gentler start.",
            "MAKEUP: turns the track back up after squeezing. MIX: blend with the untouched sound (parallel compression).",
            "MODE: CLEAN = transparent. PUNCH = waits 3x longer before grabbing and lets go faster: hits stay snappy.",
            "      VINTAGE = feedback detector (smoother, breathes with the music), softer knee and a warm analog colour.",
            "SIDECHAIN: OFF = the track itself. HPF = ignores lows below 100 Hz (808s and kicks stop pumping the track).",
            "      EXT = another track sent to the side-chain input pushes this one down (ducking).",
            "COMPRESSION needle and GAIN REDUCTION bar: how many dB it is turning the track down right now.",
            "UNDO / REDO, presets, A/B, audition and export are in the bars. Click this page to close it.",
        };
        using namespace hem::compressor;
        // the generic test signal must cross the threshold so ATTACK / RELEASE / KNEE / MODE / SIDECHAIN can be heard
        // (its peaks ride a few dB under 0 dBFS, so -4 dB keeps the level inside the knee too)
        i.testSetup = {{kThreshold, -4.0}, {kMix, 70.0}};
        // EXT listens only to the side-chain bus, which the generic test leaves silent: moving it stops the compression,
        // which the test hears. The ducking itself is proven by comp_external_key_ducks.
        i.testSkip = {};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Compressor", 0x48454D52, 0x434F4D50, 0x5E2B91C4, 0x00000001, 0x48454D52, 0x434F4D50, 0x5E2B91C4, 0x00000002,
                 "Fx|Dynamics")
