// HEM VCA Compressor - plugin definition: ids, faceplate and help page (Plate Vault "HEM VCA COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackCompUi.h"
#include "RackFactory.h"
#include "VcaCompressorEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;
using namespace hem::rackcomp;

namespace hem::vcacomp {
namespace {

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("VCA COMPRESSOR", "FAST, CLEAN, PUNCHY CONTROL", "VCA GAIN CELL  -  VU IN / OUT  -  SIDE-CHAIN INT / HPF / EXT");

    // ================= row A: THRESHOLD | IN | VU INPUT | VU OUTPUT | OUT | RATIO
    const double aT = 250, aB = 600;
    KnobStyle big;
    big.tickCount = 13;
    b.panel(CRect(120, aT, 410, aB), "THRESHOLD", col::cyan, 18.0);
    b.knob(kThreshold, 265, 430, 180, "", big, true, "-60", "0");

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
    b.label(CRect(540, aT + 292, 1138, aT + 330), "0 VU = -18 dBFS", 12.0, col::dim);
    ui::ledMeters(b, CRect(1160, aT, 1256, aB), true);

    b.panel(CRect(1268, aT, 1558, aB), "RATIO", col::amber, 18.0);
    KnobStyle rk;
    rk.arc = col::amber;
    rk.tickCount = 7;
    b.knob(kRatio, 1413, 430, 160, "", rk, true);
    b.stepLabels(kRatio, 1413, 430, 112, 12.5);

    // ================= row B: ATTACK  RELEASE  KNEE  MAKEUP  MIX
    const double bT = 612, bB = 815;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    KnobStyle k;
    const double cy = 712, d = 104;
    const double step = (1558.0 - 120.0) / 5.0;
    const auto cx = [&](int i) { return 120.0 + step * (i + 0.5); };
    b.knob(kAttack, cx(0), cy, d, "ATTACK", k, true, "0.1 ms", "30 ms");
    b.knob(kRelease, cx(1), cy, d, "RELEASE", k, true, "10 ms", "500 ms");
    b.knob(kKnee, cx(2), cy, d, "KNEE", k, true, "HARD", "SOFT");
    KnobStyle mk;
    mk.arc = col::amber;
    mk.origin = 12.0 / 36.0; // arc grows from 0 dB
    b.knob(kMakeup, cx(3), cy, d, "MAKEUP", mk, true, "-12 dB", "+24 dB");
    KnobStyle xk;
    xk.arc = col::amber;
    b.knob(kMix, cx(4), cy, d, "MIX", xk, true, "0%", "100%");

    // ================= row C: MODE | GAIN REDUCTION | SIDECHAIN
    const double cT = 826, cB = 922;
    b.panel(CRect(120, cT, 470, cB), "MODE", col::cyan, 15.0);
    b.select(kMode, kClean, CRect(136, cT + 42, 236, cT + 80), "CLEAN", 14.0, col::cyan);
    b.select(kMode, kPunch, CRect(245, cT + 42, 345, cT + 80), "PUNCH", 14.0, col::amber);
    b.select(kMode, kVintage, CRect(354, cT + 42, 454, cT + 80), "VINTAGE", 14.0, col::amber);
    ui::grBar(b, CRect(482, cT, 1196, cB), 20.0, {0, 1, 2, 3, 5, 7, 10, 15, 20}, true);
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
} // namespace hem::vcacomp

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM VCA Compressor";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x56434143, 0x31A7D20B, 0x00000001}, c[4] = {0x48454D52, 0x56434143, 0x31A7D20B, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::vcacomp::params();
        i.presets = hem::vcacomp::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::vcacomp::VcaCompressorEngine>(); };
        i.buildUi = &hem::vcacomp::buildUi;
        i.help = {
            "VCA COMPRESSOR  -  fast, clean, punchy: drum buses, the mix bus, kicks, 808s and vocals.",
            "THRESHOLD: where squeezing starts (dBFS). Starts at 0 = nothing is touched; turn it down until the VUs differ.",
            "RATIO: 1:1 (off) .. 1.5:1 gentle glue .. 4:1 firm .. 20:1 nearly a limiter.",
            "ATTACK 0.1-30 ms: short grabs every peak, 10-30 ms lets the drum's crack through first.",
            "RELEASE 10-500 ms: short = lively and pumpy, long = smooth.",
            "KNEE: HARD squeezes right at the threshold; toward SOFT starts gradually.",
            "MAKEUP -12..+24 dB: level after squeezing. MIX: blend with the untouched sound (parallel compression).",
            "MODE: CLEAN = transparent. PUNCH = grabs 3x later and lets go faster, hits stay snappy.",
            "      VINTAGE = feedback detector, softer knee, warm colour.",
            "SIDECHAIN: INT = the track itself. HPF = ignores lows below 100 Hz (no 808 pumping).",
            "      EXT = another track on the side-chain input pushes this one down (ducking).",
            "VU INPUT / VU OUTPUT: average level (0 VU = -18 dBFS). IN / OUT: peak LEDs. GAIN REDUCTION: dB turned down now.",
            "Presets, A/B, audition and export are in the bottom bar. Click this page to close it.",
        };
        using namespace hem::vcacomp;
        // the generic test signal must sit around the threshold so every control (KNEE too) can be heard
        i.testSetup = {{kThreshold, -4.0}, {kMix, 70.0}};
        // EXT listens only to the (silent) side-chain bus in the generic test: moving it stops the compression, which
        // the test hears; the ducking itself is proven by vca_external_key_ducks
        i.testSkip = {};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM VCA Compressor", 0x48454D52, 0x56434143, 0x31A7D20B, 0x00000001, 0x48454D52, 0x56434143, 0x31A7D20B, 0x00000002,
                 "Fx|Dynamics")
