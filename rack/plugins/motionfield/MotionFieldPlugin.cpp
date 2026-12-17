// HEM MotionField - plugin definition: ids, faceplate (Plate Vault "HEM MOTIONFIELD"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MotionFieldEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::motionfield {
namespace {

KnobStyle ks(CColor c, bool bip = false) {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    return k;
}

// effect panel: title, ENABLE, INPUT GAIN fader + value
void fxPanel(UiBuilder& b, double l, double r, double T, double B, const char* name, int on, int inGain) {
    b.panel(CRect(l, T, r, B), "", col::cyan, 16.0);
    b.label(CRect(l + 16, T + 10, l + 220, T + 44), name, 26.0, col::cyan, kLeftText, true);
    b.toggle(on, CRect(r - 150, T + 12, r - 80, T + 44), "ON", 13.0, col::cyan);
    b.label(CRect(r - 76, T + 12, r - 10, T + 44), "ENABLE", 11.0, col::label);
    b.label(CRect(l + 8, T + 58, l + 100, T + 76), "INPUT GAIN", 11.0, col::label);
    FaderStyle fs;
    fs.glow = col::cyan;
    fs.zeroFrac = 24.0 / 36.0;
    b.fader(inGain, CRect(l + 30, T + 84, l + 74, B - 64), fs);
    b.valueBox(inGain, CRect(l + 12, B - 54, l + 96, B - 26), 12.0, col::cyan);
}

void arrow(UiBuilder& b, double x0, double x1, double y) {
    b.paint(CRect(x0, y - 8, x1, y + 8), [](CDrawContext* c, const CRect& r) {
        c->setFrameColor(CColor(0, 240, 255, 200));
        c->setLineWidth(2.0);
        const double ym = r.top + r.getHeight() / 2;
        c->drawLine(CPoint(r.left, ym), CPoint(r.right - 2, ym));
        c->setFillColor(CColor(0, 240, 255, 230));
        if (auto* p = c->createGraphicsPath()) {
            p->beginSubpath(CPoint(r.right - 10, r.top));
            p->addLine(CPoint(r.right, ym));
            p->addLine(CPoint(r.right - 10, r.bottom));
            p->closeSubpath();
            c->drawGraphicsPath(p, CDrawContext::kPathFilled);
            p->forget();
        }
    });
}

void buildUi(UiBuilder& b) {
    b.height(1560);
    const double Y1 = b.y1();
    b.title("HEM MOTIONFIELD", "REACTIVE SPATIAL EFFECTS", "CHORUS  -  DELAY  -  REVERB  -  MORPH");
    b.toolBar(CRect(262, 246, 1416, 286));
    const double T = 298, B1 = T + 450;

    // ================= CHORUS
    fxPanel(b, 120, 520, T, B1, "CHORUS", kChOn, kChIn);
    b.label(CRect(230, T + 58, 500, T + 76), "TYPE", 12.0, col::label);
    b.selector(kChType, CRect(230, T + 82, 500, T + 120), 2, 10.0, 13.0, col::cyan);
    b.knob(kChIntensity, 262, T + 250, 72, "INTENSITY", ks(col::cyan), true, "0", "100");
    b.knob(kChWidth, 362, T + 250, 72, "WIDTH", ks(col::amber), true, "0", "100");
    b.knob(kChToDelay, 462, T + 250, 72, "TO DELAY", ks(col::cyan), true, "0", "100");

    // ================= DELAY
    fxPanel(b, 532, 1126, T, B1, "DELAY", kDlOn, kDlIn);
    const double dx = 680;
    b.label(CRect(dx - 30, T + 58, dx + 60, T + 76), "PING PONG", 11.0, col::label);
    b.select(kDlPing, 0.0, CRect(dx - 30, T + 82, dx + 12, T + 112), "OFF", 11.0, col::cyan);
    b.select(kDlPing, 1.0, CRect(dx + 16, T + 82, dx + 58, T + 112), "ON", 11.0, col::cyan);
    b.toggle(kDlSync, CRect(dx - 30, T + 126, dx + 58, T + 158), "SYNC", 12.0, col::amber);
    b.label(CRect(dx + 100, T + 58, dx + 200, T + 76), "TIME", 11.0, col::label);
    b.beginPage(kDlSync, 1);
    b.knob(kDlNote, dx + 150, T + 130, 66, "", ks(col::amber), true, "1/16", "1/1");
    b.endPage();
    b.beginPage(kDlSync, 0);
    b.knob(kDlMs, dx + 150, T + 130, 66, "", ks(col::amber), true, "1", "2000");
    b.endPage();
    b.knob(kDlFeedback, dx + 250, T + 130, 62, "FEEDBACK", ks(col::cyan), true, "0", "100");
    b.knob(kDlHp, dx + 330, T + 130, 56, "HP", ks(col::amber), true, "20", "2k");
    b.knob(kDlLp, dx + 404, T + 130, 56, "LP", ks(col::cyan), true, "2k", "20k");
    const double r2 = T + 318;
    b.knob(kDlModDepth, dx + 10, r2, 58, "MOD DEPTH", ks(col::cyan), true, "0", "100");
    b.knob(kDlModRate, dx + 108, r2, 58, "MOD RATE", ks(col::amber), true, "0.1", "10");
    b.knob(kDlLrOffset, dx + 206, r2, 58, "L/R OFFSET", ks(col::cyan, true), true, "-100", "+100");
    b.knob(kDlModOffset, dx + 304, r2, 58, "MOD OFFSET", ks(col::amber, true), true, "-180", "+180");
    b.knob(kDlToReverb, dx + 400, r2, 58, "TO REVERB", ks(col::cyan), true, "0", "100");

    // ================= REVERB
    fxPanel(b, 1138, 1558, T, B1, "REVERB", kRvOn, kRvIn);
    b.label(CRect(1236, T + 58, 1386, T + 76), "SPACE TYPE", 11.0, col::label);
    b.selector(kRvType, CRect(1236, T + 82, 1386, T + 120), 2, 8.0, 12.0, col::cyan);
    b.knob(kRvDecay, 1270, T + 210, 64, "DECAY", ks(col::cyan), true, "0.1", "20");
    b.knob(kRvDamp, 1380, T + 210, 56, "DAMP", ks(col::amber), true, "0", "100");
    b.knob(kRvWidth, 1484, T + 210, 56, "WIDTH", ks(col::cyan), true, "0", "100");
    b.knob(kRvHp, 1270, r2 + 20, 56, "HP", ks(col::amber), true, "20", "2k");
    b.knob(kRvLp, 1380, r2 + 20, 56, "LP", ks(col::cyan), true, "1k", "20k");
    b.knob(kRvPredelay, 1484, r2 + 20, 56, "PREDELAY", ks(col::amber), true, "0", "2000");

    // ================= SIGNAL ROUTING
    const double S = B1 + 12, SB = S + 96, sy = S + 58;
    b.panel(CRect(120, S, 1558, SB), "", col::cyan, 14.0);
    b.label(CRect(130, sy - 16, 290, sy + 16), "SIGNAL ROUTING", 13.0, col::label, kLeftText);
    auto chip = [&](double x, const char* t) {
        b.paint(CRect(x, sy - 18, x + 110, sy + 18), [](CDrawContext* c, const CRect& r) {
            c->setFillColor(CColor(18, 22, 28, 255));
            c->setFrameColor(CColor(120, 130, 145, 255));
            c->setLineWidth(1.5);
            c->drawRect(r, kDrawFilledAndStroked);
        });
        b.label(CRect(x, sy - 18, x + 110, sy + 18), t, 13.0, col::label);
    };
    chip(300, "INPUT");
    arrow(b, 412, 470, sy);
    b.toggle(kChOn, CRect(472, sy - 18, 600, sy + 18), "CHORUS", 13.0, col::cyan);
    arrow(b, 602, 690, sy);
    b.label(CRect(640, S + 4, 800, S + 20), "CHORUS TO DELAY", 10.0, col::label);
    b.knob(kChToDelay, 720, sy, 36, "", ks(col::cyan), false);
    arrow(b, 742, 800, sy);
    b.toggle(kDlOn, CRect(802, sy - 18, 930, sy + 18), "DELAY", 13.0, col::amber);
    arrow(b, 932, 1020, sy);
    b.label(CRect(970, S + 4, 1130, S + 20), "DELAY TO REVERB", 10.0, col::label);
    b.knob(kDlToReverb, 1050, sy, 36, "", ks(col::amber), false);
    arrow(b, 1072, 1130, sy);
    b.toggle(kRvOn, CRect(1132, sy - 18, 1260, sy + 18), "REVERB", 13.0, col::amber);
    arrow(b, 1262, 1320, sy);
    chip(1322, "OUTPUT");

    // ================= MORPH SLIDER
    const double M = SB + 12, MB = Y1 - 74;
    b.panel(CRect(120, M, 1150, MB), "", col::cyan, 14.0);
    b.label(CRect(136, M + 8, 600, M + 44), "MORPH SLIDER", 26.0, col::cyan, kLeftText, true);
    b.label(CRect(470, M + 18, 1120, M + 38), "ASSIGN A REACTIVE MODULATION TO ANY PARAMETER", 12.0, col::label, kLeftText);
    const double m1 = M + 54;
    b.label(CRect(136, m1, 220, m1 + 18), "MODE", 11.0, col::label);
    b.select(kMorphAuto, 0.0, CRect(136, m1 + 22, 226, m1 + 54), "MANUAL", 11.0, col::cyan);
    b.select(kMorphAuto, 1.0, CRect(232, m1 + 22, 300, m1 + 54), "AUTO", 11.0, col::amber);
    b.label(CRect(316, m1, 560, m1 + 18), "ASSIGN", 11.0, col::label);
    b.stepper(kAssign, CRect(316, m1 + 22, 560, m1 + 54), 13.0);
    b.label(CRect(574, m1, 670, m1 + 18), "RANGE MIN", 11.0, col::label);
    b.valueBox(kRangeMin, CRect(578, m1 + 22, 666, m1 + 54), 13.0, col::cyan);
    b.label(CRect(676, m1, 772, m1 + 18), "RANGE MAX", 11.0, col::label);
    b.valueBox(kRangeMax, CRect(680, m1 + 22, 768, m1 + 54), 13.0, col::cyan);
    b.label(CRect(782, m1, 960, m1 + 18), "DIRECTION", 11.0, col::label);
    b.selector(kDirection, CRect(782, m1 + 22, 960, m1 + 54), 2, 6.0, 11.0, col::cyan);
    b.label(CRect(970, m1, 1050, m1 + 18), "RESET", 11.0, col::label);
    b.action(6, CRect(970, m1 + 22, 1050, m1 + 54), "PARAM", 11.0, col::cyan);
    b.label(CRect(1058, m1, 1138, m1 + 18), "GLOBAL", 11.0, col::label);
    b.action(3, CRect(1058, m1 + 22, 1138, m1 + 54), "REVERSE", 11.0, col::cyan);
    const double m2 = m1 + 74;
    b.label(CRect(136, m2, 200, m2 + 18), "START", 11.0, col::label);
    b.action(4, CRect(140, m2 + 24, 196, m2 + 80), "A", 22.0, col::cyan);
    {
        FaderStyle fs;
        fs.horizontal = true;
        fs.glow = col::cyan;
        b.fader(kMorph, CRect(216, m2 + 26, 1000, m2 + 78), fs);
        // where the morph really is (follows the input in AUTO)
        b.live(CRect(216, m2 + 4, 1000, m2 + 22), [](CDrawContext* c, const CRect& r, UiContext& u) {
            const double x = r.left + 12 + (r.getWidth() - 24) * std::clamp(static_cast<double>(u.tele(kTMorph)), 0.0, 1.0);
            c->setFillColor(CColor(255, 140, 0, 255));
            if (auto* p = c->createGraphicsPath()) {
                p->beginSubpath(CPoint(x - 8, r.top));
                p->addLine(CPoint(x + 8, r.top));
                p->addLine(CPoint(x, r.bottom));
                p->closeSubpath();
                c->drawGraphicsPath(p, CDrawContext::kPathFilled);
                p->forget();
            }
        }, [](UiContext& u) { return std::round(static_cast<double>(u.tele(kTMorph)) * 400.0); });
    }
    b.label(CRect(1016, m2, 1080, m2 + 18), "END", 11.0, col::label);
    b.action(5, CRect(1020, m2 + 24, 1076, m2 + 80), "B", 22.0, col::cyan);
    b.readout(CRect(216, m2 + 84, 1000, m2 + 104), [](UiContext& u) {
        char s[64];
        std::snprintf(s, sizeof s, "MORPH %.0f %%", 100.0 * static_cast<double>(u.tele(kTMorph)));
        return std::string(s);
    }, 12.0, col::amber, false);
    const double m3 = m2 + 120;
    b.label(CRect(136, m3, 560, m3 + 18), "AUTO: the input's level moves the morph", 11.0, col::dim, kLeftText);
    b.knob(kSens, 680, m3 + 54, 64, "SENSITIVITY", ks(col::cyan), true, "0", "100");
    b.knob(kMAttack, 830, m3 + 54, 64, "ATTACK", ks(col::amber), true, "1", "1000");
    b.knob(kMRelease, 980, m3 + 54, 64, "RELEASE", ks(col::cyan), true, "1", "3000");

    // ================= WET / DRY, OUTPUT, PEAK, BYPASS
    b.panel(CRect(1162, M, 1558, MB), "", col::cyan, 14.0);
    b.knob(kWetDry, 1240, M + 110, 90, "WET / DRY", ks(col::cyan), true, "DRY", "WET");
    b.knob(kOutput, 1376, M + 110, 90, "OUTPUT", ks(col::cyan, true), true, "-12", "+12");
    b.label(CRect(1450, M + 18, 1550, M + 36), "PEAK", 12.0, col::label);
    for (int c = 0; c < 2; ++c) {
        MeterStyle m;
        m.dbMin = -18.0;
        m.dbMax = 6.0;
        m.segments = 12;
        b.meter(c == 0 ? kTPeakL : kTPeakR, CRect(1470 + c * 26, M + 44, 1490 + c * 26, M + 200), m);
    }
    b.toggle(kBypass, CRect(1200, MB - 80, 1520, MB - 30), "MASTER BYPASS", 14.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::motionfield

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM MotionField";
        i.category = "Fx|Modulation";
        const uint32_t p[4] = {0x48454D52, 0x4D4F5446, 0x3D8B42E6, 0x00000001}, c[4] = {0x48454D52, 0x4D4F5446, 0x3D8B42E6, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::motionfield::params();
        i.presets = hem::motionfield::presets();
        i.makeEngine = [] { return std::make_unique<hem::motionfield::MotionFieldEngine>(); };
        i.buildUi = &hem::motionfield::buildUi;
        i.help = {
            "MOTIONFIELD  -  chorus, delay and reverb in a row, plus a MORPH SLIDER that moves any one control for you.",
            "Starts dry: WET / DRY 0 = only the original. Turn WET / DRY up to hear the effects.",
            "Each effect has ENABLE and an INPUT GAIN fader (how much of your sound goes in).",
            "CHORUS: TYPE 1 = classic two-voice, TYPE 2 = thick four-voice. INTENSITY = depth, WIDTH = stereo spread.",
            "DELAY: SYNC ON follows the song tempo (1/16 .. 1/1), OFF = milliseconds. FEEDBACK = number of repeats.",
            "DELAY HP / LP shape every repeat; MOD adds tape-like wobble; PING PONG bounces the echoes left and right.",
            "REVERB: HUGE = big hall, PLATE = dense and bright. DECAY = how long, PREDELAY = gap before it starts.",
            "ROUTING: CHORUS TO DELAY and DELAY TO REVERB feed one effect into the next.",
            "MORPH: pick a control in ASSIGN, set RANGE MIN / MAX, then move the slider (or press A / B).",
            "AUTO: your playing moves the morph - louder = further along. SENSITIVITY, ATTACK and RELEASE set how.",
            "GLOBAL REVERSE flips the slider; RESET PARAM sets the range back to 0-100 % NORMAL.",
        };
        using namespace hem::motionfield;
        i.testSetup = {{kChIntensity, 50.0}, {kChWidth, 50.0}, {kChToDelay, 50.0}, {kDlSync, 0.0}, {kDlMs, 120.0}, {kDlFeedback, 40.0},
                       {kDlHp, 150.0}, {kDlLp, 8000.0}, {kDlModDepth, 30.0}, {kDlLrOffset, 20.0}, {kDlModOffset, 60.0}, {kDlToReverb, 40.0},
                       {kRvHp, 150.0}, {kRvLp, 9000.0}, {kRvDecay, 1.2}, {kRvPredelay, 15.0}, {kRvDamp, 40.0}, {kRvWidth, 70.0},
                       {kAssign, 16}, {kRangeMin, 10.0}, {kRangeMax, 80.0}, {kMorph, 40.0}, {kWetDry, 60.0}, {kOutput, -2.0}};
        // DELAY TIME (SYNC) only acts with SYNC ON (motionfield_delay_times); SENSITIVITY / ATTACK / RELEASE only act in
        // AUTO (motionfield_morph_auto); the morph is ASSIGNed to REVERB DAMP here, so that knob is overridden
        // (motionfield_reverb proves DAMP)
        i.testSkip = {kDlNote, kSens, kMAttack, kMRelease, kRvDamp};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM MotionField", 0x48454D52, 0x4D4F5446, 0x3D8B42E6, 0x00000001, 0x48454D52, 0x4D4F5446, 0x3D8B42E6, 0x00000002, "Fx|Modulation")
