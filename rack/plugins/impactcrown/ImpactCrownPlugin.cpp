// HEM ImpactCrown - plugin definition: ids, faceplate (Plate Vault "HEM IMPACTCROWN"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactCrownEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::impactcrown {
namespace {

void buildUi(UiBuilder& b) {
    b.height(1220);
    const double Y1 = b.y1();
    b.title("HEM IMPACTCROWN", "ENHANCEMENT & LOUDNESS", "TUNED LOW  -  EXCITER  -  PUNCH  -  FINAL STAGE");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc;
    kcb.bipolar = true;
    const double T = 298, B = Y1 - 74;

    // ================= INPUT
    b.panel(CRect(120, T, 380, B), "INPUT", col::cyan, 18.0);
    b.knob(kInput, 250, T + 150, 130, "INPUT GAIN", kcb, true, "-24", "+24");
    b.label(CRect(136, T + 270, 364, T + 288), "SENSITIVITY", 12.0, col::label);
    b.selector(kSens, CRect(170, T + 294, 330, T + 430), 1, 6.0, 13.0, col::cyan, {"LOW  (-12 dB)", "MED  (-24 dB)", "HIGH  (-36 dB)"});
    b.label(CRect(136, T + 446, 364, T + 464), "DETECTOR", 11.0, col::label);
    {
        MeterStyle m;
        m.dbMin = -24.0;
        m.dbMax = 12.0;
        m.horizontal = true;
        m.segments = 18;
        b.meter(kTOver, CRect(146, T + 470, 354, T + 492), m);
    }
    b.readout(CRect(146, T + 498, 354, T + 524), [](UiContext& u) {
        char s[40];
        const double over = u.tele(kTOver);
        std::snprintf(s, sizeof s, "%s %+.1f dB", over > 0.0 ? "ACTIVE" : "below", over);
        return std::string(s);
    }, 12.0, col::cyan, true);

    // ================= ENHANCEMENT
    b.panel(CRect(392, T, 1140, B), "ENHANCEMENT", col::amber, 18.0);
    const double kr = T + 150;
    const auto band = [&](int amt, int en, double cx, double size, const char* name, const KnobStyle& k) {
        b.knob(amt, cx, kr, size, name, k, true, "0", "100");
        b.toggle(en, CRect(cx - 56, kr + size / 2 + 50, cx + 56, kr + size / 2 + 82), "ENABLE", 11.0, k.arc);
    };
    band(kLow, kLowOn, 480, 100, "LOW", kc);
    band(kBody, kBodyOn, 620, 100, "BODY", kc);
    band(kEnhance, kEnhOn, 800, 170, "ENHANCE", ka);
    band(kHigh, kHighOn, 1010, 100, "HIGH", kc);
    b.label(CRect(410, T + 330, 700, T + 348), "LOW NOTE / FREQ", 12.0, col::label);
    b.stepper(kNote, CRect(420, T + 354, 640, T + 392), 16.0);
    b.readout(CRect(420, T + 396, 640, T + 420), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%.1f Hz", kNoteHz[static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(u.plain(kNote))), 0, 13))]);
        return std::string(s);
    }, 12.0, col::cyan, false);
    b.knob(kFocus, 520, T + 540, 96, "FOCUS", kc, true, "0", "100");
    b.knob(kPunch, 766, T + 540, 110, "DYNAMIC PUNCH", ka, true, "0", "100");
    b.knob(kImage, 1012, T + 540, 96, "STEREO IMAGE", kc, true, "0", "100");

    // ================= FINAL STAGE
    b.panel(CRect(1152, T, 1558, B), "FINAL STAGE", col::cyan, 18.0);
    b.knob(kDrive, 1260, T + 140, 110, "DRIVE GAIN", ka, true, "0", "24");
    b.selector(kFinal, CRect(1180, T + 260, 1340, T + 296), 2, 6.0, 12.0, col::amber);
    b.label(CRect(1360, T + 40, 1540, T + 58), "GR / CLIPPING", 11.0, col::label);
    {
        MeterStyle r;
        r.dbMin = 0.0;
        r.dbMax = 12.0;
        r.reduction = true;
        b.meter(kTGr, CRect(1388, T + 66, 1414, T + 296), r);
        b.meterScale(CRect(1388, T + 66, 1414, T + 296), r, {0, 3, 6, 9, 12}, true, 10.0);
    }
    b.label(CRect(1170, T + 320, 1340, T + 338), "OUTPUT PEAK", 12.0, col::label);
    b.knob(kCeiling, 1255, T + 410, 90, "", kc, true, "-20", "+6");
    b.label(CRect(1170, T + 506, 1340, T + 524), "PEAK", 11.0, col::label);
    b.readout(CRect(1180, T + 528, 1330, T + 556), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%.1f dBFS", std::max(-99.0, static_cast<double>(u.tele(kTPeak))));
        return std::string(s);
    }, 14.0, col::amber, true);
    b.action(1, CRect(1205, T + 564, 1305, T + 596), "RESET", 12.0, CColor(255, 90, 90, 255));
    b.label(CRect(1350, T + 320, 1550, T + 338), "OUTPUT ATTEN.", 12.0, col::label);
    {
        FaderStyle fs;
        fs.glow = col::amber;
        fs.zeroFrac = 1.0;
        b.fader(kOutAtt, CRect(1430, T + 346, 1470, B - 110), fs);
        b.valueBox(kOutAtt, CRect(1396, B - 100, 1504, B - 70), 13.0, col::amber);
    }
    b.toggle(kBypass, CRect(1176, B - 56, 1536, B - 16), "MASTER BYPASS", 13.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::impactcrown

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ImpactCrown";
        i.category = "Fx|Mastering";
        const uint32_t p[4] = {0x48454D52, 0x494D4352, 0x6A0C33F1, 0x00000001}, c[4] = {0x48454D52, 0x494D4352, 0x6A0C33F1, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::impactcrown::params();
        i.presets = hem::impactcrown::presets();
        i.makeEngine = [] { return std::make_unique<hem::impactcrown::ImpactCrownEngine>(); };
        i.buildUi = &hem::impactcrown::buildUi;
        i.help = {
            "IMPACTCROWN  -  makes a mix or instrument bigger and louder: tuned low end, excitement, punch, then a safe final stage.",
            "Starts neutral: every amount at 0 = unchanged (the OUTPUT PEAK ceiling of -1 dBFS only catches overs).",
            "LOW: a boost tuned to a NOTE (pick the song's key note, D1 to D#2). BODY: warmth. HIGH: air. FOCUS: mids forward.",
            "ENHANCE: adds fresh high harmonics (sparkle) on loud parts. DYNAMIC PUNCH: more smack on each hit.",
            "SENSITIVITY: the level where ENHANCE and PUNCH wake up (HIGH = reacts to quiet parts). DETECTOR shows it.",
            "STEREO IMAGE: wider sides (mono stays mono). ENABLE buttons switch each band in / out to compare.",
            "DRIVE GAIN pushes into the final stage: LIMIT = clean, CLIP = harder, louder. OUTPUT PEAK = the ceiling.",
            "OUTPUT ATTENUATION turns the result down (to match levels). PEAK shows the loudest output (RESET clears).",
        };
        using namespace hem::impactcrown;
        i.testSetup = {{kLow, 50.0}, {kBody, 40.0}, {kEnhance, 60.0}, {kHigh, 40.0}, {kFocus, 40.0}, {kPunch, 50.0},
                       {kImage, 30.0}, {kDrive, 6.0}, {kSens, kSensHigh}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ImpactCrown", 0x48454D52, 0x494D4352, 0x6A0C33F1, 0x00000001, 0x48454D52, 0x494D4352, 0x6A0C33F1, 0x00000002, "Fx|Mastering")
