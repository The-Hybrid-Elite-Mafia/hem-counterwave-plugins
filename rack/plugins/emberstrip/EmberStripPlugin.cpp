// HEM EmberStrip - plugin definition: ids, faceplate (Plate Vault "HEM EMBERSTRIP"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EmberStripEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::emberstrip {
namespace {

void activity(UiBuilder& b, int slot, const CRect& r, CColor c) {
    b.live(r, [slot, c](CDrawContext* dc, const CRect& rr, UiContext& u) {
        recess(dc, rr, 4.0);
        const int n = 16;
        const double gr = u.tele(slot);
        const double w = (rr.getWidth() - 8) / n;
        // segments light from the left: 0.5 dB .. 24 dB of reduction (log steps)
        for (int k = 0; k < n; ++k) {
            const double at = 0.5 * std::pow(48.0, k / (n - 1.0));
            const CRect s(rr.left + 4 + k * w + 1, rr.top + 4, rr.left + 4 + (k + 1) * w - 1, rr.bottom - 4);
            dc->setFillColor(gr >= at ? c : CColor(30, 36, 44, 255));
            dc->drawRect(s, kDrawFilled);
        }
    }, [slot](UiContext& u) { return std::round(u.tele(slot) * 4.0); });
    b.readout(CRect(r.left, r.bottom + 4, r.right, r.bottom + 24), [slot](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(slot)));
        return std::string(s);
    }, 11.0, col::dim, false);
}

void buildUi(UiBuilder& b) {
    b.height(1170);
    const double Y1 = b.y1();
    b.title("HEM EMBERSTRIP", "SATURATING CHANNEL PROCESSOR", "DRIVE  -  TONE  -  EXPAND  -  COMPRESS");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc;
    kcb.bipolar = true;
    const double T = 298, B = Y1 - 74;

    // ================= INPUT / TONE
    b.panel(CRect(120, T, 640, B), "INPUT / TONE", col::cyan, 18.0);
    b.label(CRect(140, T + 44, 260, T + 62), "POLARITY", 12.0, col::label);
    b.toggle(kPolarity, CRect(160, T + 66, 240, T + 104), "\xC3\x98", 18.0, col::cyan);
    b.label(CRect(300, T + 44, 620, T + 62), "HP (Hz)", 12.0, col::label);
    b.selector(kHp, CRect(300, T + 66, 620, T + 104), 3, 6.0, 14.0, col::cyan);
    b.knob(kSensitivity, 240, T + 230, 120, "SENSITIVITY", kcb, true, "-12", "+12");
    b.knob(kDrive, 500, T + 230, 130, "DRIVE", ka, true, "0", "100");
    const double eqT = T + 380;
    b.label(CRect(140, eqT - 10, 620, eqT + 8), "TONE", 13.0, col::cyan);
    b.knob(kBass, 190, eqT + 100, 74, "BASS SHELF", kcb, true, "-12", "+12");
    b.selector(kBassShape, CRect(136, eqT + 196, 250, eqT + 226), 2, 3.0, 11.0, col::cyan);
    b.knob(kMidFreq, 315, eqT + 100, 70, "MID FREQ", kc, true, "100", "5k");
    b.knob(kMidGain, 435, eqT + 100, 70, "MID GAIN", kcb, true, "-12", "+12");
    b.knob(kHigh, 565, eqT + 100, 74, "HIGH SHELF", kcb, true, "-12", "+12");
    b.selector(kHighShape, CRect(508, eqT + 196, 622, eqT + 226), 2, 3.0, 11.0, col::cyan);

    // ================= DYNAMICS
    b.panel(CRect(652, T, 1100, B), "DYNAMICS", col::cyan, 18.0);
    b.knob(kExpand, 765, T + 170, 140, "EXPAND", kc, true, "0", "100");
    b.selector(kExpMode, CRect(690, T + 300, 840, T + 336), 2, 6.0, 12.0, col::cyan);
    b.knob(kCompress, 985, T + 170, 140, "COMPRESS", ka, true, "0", "100");
    b.toggle(kAggressive, CRect(915, T + 300, 1055, T + 336), "AGGRESSIVE", 12.0, col::amber);
    b.label(CRect(670, T + 356, 860, T + 374), "EXPANSION ACTIVITY", 11.0, col::label);
    activity(b, kTExp, CRect(676, T + 378, 856, T + 404), col::cyan);
    b.label(CRect(890, T + 356, 1082, T + 374), "COMPRESSION ACTIVITY", 11.0, col::label);
    activity(b, kTComp, CRect(896, T + 378, 1076, T + 404), col::amber);
    b.label(CRect(670, T + 460, 1082, T + 478), "SIGNAL PATH", 12.0, col::label);
    b.paint(CRect(676, T + 484, 1076, T + 520), [](CDrawContext* c, const CRect& r) {
        plainText(c, CRect(r.left, r.top, r.left + 80, r.bottom), "INPUT  >", 12.0, col::label, kCenterText, false);
        plainText(c, CRect(r.right - 90, r.top, r.right, r.bottom), ">  OUTPUT", 12.0, col::label, kCenterText, false);
    });
    b.selector(kOrder, CRect(760, T + 484, 990, T + 520), 2, 6.0, 11.0, col::cyan, {"EQ > DYN", "DYN > EQ"});
    b.label(CRect(670, T + 530, 1082, T + 570), "click to swap: tone before or after the dynamics", 10.5, col::dim);

    // ================= OUTPUT
    b.panel(CRect(1112, T, 1558, B), "OUTPUT", col::cyan, 18.0);
    {
        NeedleStyle v;
        v.dbMin = -20.0;
        v.dbMax = 6.0;
        v.redFrom = 0.0;
        v.marks = {-20, -10, -7, -5, -3, 0, 3, 6};
        v.title = "VU";
        b.needle(kTVu, CRect(1130, T + 40, 1540, T + 250), v);
    }
    b.label(CRect(1130, T + 270, 1250, T + 288), "CLIP", 12.0, CColor(255, 80, 80, 255));
    b.live(CRect(1180, T + 294, 1200, T + 314), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    b.action(1, CRect(1140, T + 326, 1240, T + 360), "RESET", 12.0, CColor(255, 80, 80, 255));
    b.label(CRect(1130, T + 380, 1270, T + 398), "CALIBRATION", 11.5, col::label);
    b.knob(kCalibration, 1200, T + 470, 64, "", kc, true, "-24", "-6");
    b.label(CRect(1290, T + 270, 1540, T + 288), "OUTPUT", 12.0, col::label);
    {
        FaderStyle fs;
        fs.glow = col::amber;
        fs.zeroFrac = 48.0 / 60.0;
        b.fader(kOutput, CRect(1400, T + 296, 1440, B - 110), fs);
        b.valueBox(kOutput, CRect(1366, B - 100, 1474, B - 70), 13.0, col::amber);
    }
    b.toggle(kBypass, CRect(1300, B - 56, 1540, B - 16), "MASTER BYPASS", 13.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::emberstrip

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM EmberStrip";
        i.category = "Fx|Distortion";
        const uint32_t p[4] = {0x48454D52, 0x454D4252, 0x3F82A61C, 0x00000001}, c[4] = {0x48454D52, 0x454D4252, 0x3F82A61C, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::emberstrip::params();
        i.presets = hem::emberstrip::presets();
        i.makeEngine = [] { return std::make_unique<hem::emberstrip::EmberStripEngine>(); };
        i.buildUi = &hem::emberstrip::buildUi;
        i.help = {
            "EMBERSTRIP  -  a channel strip with warm saturation, tone, an expander / gate and a one-knob compressor.",
            "Starts neutral: everything at 0 = the sound passes unchanged.",
            "SENSITIVITY: how hard the sound hits the saturation. DRIVE: how much glow / grit (the level stays the same).",
            "HP removes rumble (60 or 110 Hz). POLARITY flips the wave (fixes a mic that fights another).",
            "TONE: BASS and HIGH (shelf or bell), MID GAIN at MID FREQ.",
            "EXPAND turns down what is quiet (room, bleed). GATE mode closes fully between hits.",
            "COMPRESS evens the level out; AGGRESSIVE = harder and faster. The activity bars show how much each works.",
            "SIGNAL PATH: tone before or after the dynamics. VU: 0 = CALIBRATION level. CLIP lamp: over 0 dBFS (RESET).",
            "OUTPUT fader sets the final level. MASTER BYPASS = untouched.",
        };
        using namespace hem::emberstrip;
        i.testSetup = {{kDrive, 50.0}, {kBass, 3.0}, {kMidGain, 3.0}, {kHigh, 3.0}, {kExpand, 85.0}, {kCompress, 60.0}, {kSensitivity, 3.0}};
        // CALIBRATION only moves the VU needle (emberstrip_vu_clip); EXPAND / its mode only act on quiet passages,
        // which the steady test signal never has (emberstrip_expand_gate)
        i.testSkip = {kCalibration, kExpand, kExpMode};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM EmberStrip", 0x48454D52, 0x454D4252, 0x3F82A61C, 0x00000001, 0x48454D52, 0x454D4252, 0x3F82A61C, 0x00000002, "Fx|Distortion")
