// HEM GlowLevel - plugin definition: ids, faceplate (Plate Vault "HEM GLOWLEVEL"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GlowLevelEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::glowlevel {
namespace {

void buildUi(UiBuilder& b) {
    b.height(1250);
    const double Y1 = b.y1();
    b.title("HEM GLOWLEVEL", "OPTICAL LEVELING AMPLIFIER", "SMOOTH  -  MUSICAL  -  GLOWING");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc;
    kcb.bipolar = true;
    const double T = 298, B = Y1 - 74;

    // ================= GAIN (left) / COMPRESSION (right) around the VU, like the plate
    b.panel(CRect(120, T, 500, T + 420), "GAIN", col::cyan, 18.0);
    b.knob(kGain, 310, T + 200, 200, "GAIN", kc, true, "0", "100");
    b.toggle(kAutoMakeup, CRect(200, T + 350, 420, T + 390), "AUTO MAKEUP", 13.0, col::cyan);

    b.panel(CRect(512, T, 1166, T + 420), "LEVEL", col::cyan, 18.0);
    {
        NeedleStyle v;
        v.dbMin = -20.0;
        v.dbMax = 3.0;
        v.redFrom = 0.0;
        v.marks = {-20, -10, -5, -3, 0, 3};
        v.title = "VU";
        b.needle(kTVu, CRect(540, T + 40, 1138, T + 320), v);
    }
    b.selector(kMeter, CRect(620, T + 340, 1060, T + 384), 3, 8.0, 14.0, col::cyan, {"INPUT", "GAIN REDUCTION", "OUTPUT"});

    b.panel(CRect(1178, T, 1558, T + 420), "COMPRESSION", col::amber, 18.0);
    b.knob(kCompression, 1368, T + 200, 200, "PEAK REDUCTION", ka, true, "0", "100");
    b.selector(kMode, CRect(1240, T + 350, 1496, T + 390), 2, 6.0, 13.0, col::amber);

    // ================= bottom row
    const double R = T + 432;
    b.panel(CRect(120, R, 500, B), "HI FREQ EMPHASIS", col::cyan, 16.0);
    b.knob(kHiFreq, 310, R + 140, 120, "EMPHASIS", kc, true, "MAX", "FLAT");
    b.label(CRect(140, R + 246, 480, R + 286), "lower = the leveler reacts more to bright highs", 10.5, col::dim);

    b.panel(CRect(512, R, 1166, B), "MIX  /  TRIM", col::cyan, 16.0);
    b.knob(kMix, 690, R + 140, 120, "MIX", kc, true, "DRY", "WET");
    b.knob(kTrim, 990, R + 140, 120, "POST-MIX TRIM", kcb, true, "-18", "+18");
    b.label(CRect(540, R + 246, 1138, R + 266), "ANALOG NOISE", 12.0, col::label);
    b.selector(kNoise, CRect(660, R + 270, 1020, R + 304), 3, 6.0, 12.0, col::cyan);

    b.panel(CRect(1178, R, 1558, B), "OUTPUT", col::amber, 16.0);
    b.label(CRect(1200, R + 50, 1300, R + 68), "CLIP", 12.0, CColor(255, 80, 80, 255));
    b.live(CRect(1240, R + 76, 1262, R + 98), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    b.action(1, CRect(1210, R + 110, 1300, R + 144), "RESET", 12.0, CColor(255, 80, 80, 255));
    b.label(CRect(1330, R + 50, 1540, R + 68), "GAIN REDUCTION", 12.0, col::label);
    b.readout(CRect(1330, R + 76, 1540, R + 104), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTGr)));
        return std::string(s);
    }, 16.0, col::amber, false);
    b.label(CRect(1330, R + 114, 1540, R + 132), "AUTO MAKEUP", 11.0, col::label);
    b.readout(CRect(1330, R + 136, 1540, R + 160), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "+%.1f dB", static_cast<double>(u.tele(kTMakeup)));
        return std::string(s);
    }, 13.0, col::cyan, false);
    b.toggle(kBypass, CRect(1210, B - 60, 1526, B - 18), "MASTER BYPASS", 13.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::glowlevel

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM GlowLevel";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x474C4F57, 0x5B21C9E4, 0x00000001}, c[4] = {0x48454D52, 0x474C4F57, 0x5B21C9E4, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::glowlevel::params();
        i.presets = hem::glowlevel::presets();
        i.makeEngine = [] { return std::make_unique<hem::glowlevel::GlowLevelEngine>(); };
        i.buildUi = &hem::glowlevel::buildUi;
        i.help = {
            "GLOWLEVEL  -  a smooth optical-style leveler: two big knobs, like the classic studio levelers.",
            "Starts neutral: GAIN 0 and COMPRESSION 0 = the sound passes unchanged.",
            "COMPRESSION (PEAK REDUCTION): turn up until the VU on GAIN REDUCTION moves 3-6 dB on loud parts.",
            "GAIN: make the level back up after the reduction (0 to +30 dB). AUTO MAKEUP does it for you, slowly.",
            "MODE: COMPRESS = gentle 3:1; LIMITER = firm 20:1 that stops peaks.",
            "HI FREQ EMPHASIS: FLAT (full right) = normal. Turn left and bright, harsh parts get pulled down more.",
            "MIX: blend with the untouched sound (parallel). POST-MIX TRIM: final level after the blend.",
            "ANALOG NOISE: adds faint mains hum (50 or 60 Hz) and hiss, for a vintage feel. OFF = clean.",
            "VU shows INPUT, GAIN REDUCTION or OUTPUT (0 VU = -18 dBFS). CLIP lamp: output over 0 dBFS (RESET).",
        };
        using namespace hem::glowlevel;
        i.testSetup = {{kGain, 20.0}, {kCompression, 50.0}, {kHiFreq, 50.0}, {kMix, 80.0}, {kTrim, -3.0}};
        // METER is display-only (glowlevel_vu); AUTO MAKEUP builds up over seconds (glowlevel_auto_makeup); ANALOG NOISE
        // is deliberately faint, -78 dBFS hum (glowlevel_noise)
        i.testSkip = {kAutoMakeup, kNoise};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM GlowLevel", 0x48454D52, 0x474C4F57, 0x5B21C9E4, 0x00000001, 0x48454D52, 0x474C4F57, 0x5B21C9E4, 0x00000002, "Fx|Dynamics")
