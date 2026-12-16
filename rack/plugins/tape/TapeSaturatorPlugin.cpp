// HEM Tape Saturator - plugin definition: ids and faceplate (Plate Vault "HEM Elite Rack - Tape Saturator").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "TapeEngine.h"

#include "vstgui/lib/cgradient.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::tape {
namespace {

std::string fmtDb(float db) {
    if (db < -99.0f) return "-inf dB";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

// one spinning reel: chrome flange, three cut-outs that turn with the tape, tape pack, hub
void drawReel(CDrawContext* c, const CPoint& ce, double R, double angleDeg, bool running) {
    auto disc = [&](double r, CColor a, CColor b2) {
        if (auto p = owned(c->createGraphicsPath())) {
            p->addEllipse(CRect(ce.x - r, ce.y - r, ce.x + r, ce.y + r));
            auto g = owned(CGradient::create(0.0, 1.0, a, b2));
            c->fillRadialGradient(p, *g, CPoint(ce.x - r * 0.35, ce.y - r * 0.45), r * 1.6);
        }
    };
    disc(R, CColor(214, 220, 228, 255), CColor(70, 76, 86, 255));          // brushed flange
    disc(R * 0.80, CColor(78, 52, 30, 255), CColor(34, 22, 12, 255));       // tape pack (brown oxide)
    // the three cut-outs show the dark machine behind the flange
    const double a0 = angleDeg * std::numbers::pi / 180.0;
    for (int k = 0; k < 3; ++k) {
        const double a = a0 + k * 2.0 * std::numbers::pi / 3.0;
        if (auto p = owned(c->createGraphicsPath())) {
            const double r0 = R * 0.30, r1 = R * 0.74, half = 0.42;
            p->beginSubpath(CPoint(ce.x + r0 * std::cos(a - half), ce.y + r0 * std::sin(a - half)));
            for (int s = 0; s <= 12; ++s) {
                const double t = a - half + 2.0 * half * s / 12.0;
                p->addLine(CPoint(ce.x + r1 * std::cos(t), ce.y + r1 * std::sin(t)));
            }
            p->addLine(CPoint(ce.x + r0 * std::cos(a + half), ce.y + r0 * std::sin(a + half)));
            p->closeSubpath();
            c->setFillColor(CColor(10, 12, 15, 235));
            c->drawGraphicsPath(p, CDrawContext::kPathFilled);
            c->setFrameColor(CColor(255, 255, 255, 40));
            c->setLineWidth(1.2);
            c->drawGraphicsPath(p, CDrawContext::kPathStroked);
        }
    }
    disc(R * 0.24, CColor(232, 236, 242, 255), CColor(96, 102, 112, 255)); // hub
    c->setFillColor(CColor(20, 22, 26, 255));
    for (int k = 0; k < 3; ++k) { // hub keys turn too
        const double a = a0 + k * 2.0 * std::numbers::pi / 3.0 + 1.0;
        const CPoint p(ce.x + R * 0.15 * std::cos(a), ce.y + R * 0.15 * std::sin(a));
        c->drawEllipse(CRect(p.x - 4, p.y - 4, p.x + 4, p.y + 4), kDrawFilled);
    }
    c->setFrameColor(running ? col::alpha(col::amber, 170) : CColor(255, 255, 255, 30));
    c->setLineWidth(2.0);
    c->drawEllipse(CRect(ce.x - R - 3, ce.y - R - 3, ce.x + R + 3, ce.y + R + 3), kDrawStroked);
}

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("TAPE SATURATOR", "MAGNETIC TAPE HYSTERESIS MODEL", "BIAS  -  HEAD BUMP  -  TAPE STOCK & SPEED  -  WOW & FLUTTER");

    // ---- IN / OUT meters
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 6;
    ms.segments = 33;
    const double mTop = 250, mBot = 760;
    for (int s = 0; s < 2; ++s) {
        const double x0 = s == 0 ? 120 : 1438, x1 = x0 + 120;
        b.panel(CRect(x0, mTop, x1, mBot), s == 0 ? "IN" : "OUT", col::cyan, 20.0);
        ms.holdSlot = s == 0 ? kTInHold : kTOutHold;
        const CRect m(x0 + 20, mTop + 50, x0 + 38, mBot - 50);
        b.meter(s == 0 ? kTInL : kTOutL, m, ms);
        b.meter(s == 0 ? kTInR : kTOutR, CRect(m.right + 4, m.top, m.right + 22, m.bottom), ms);
        b.meterScale(CRect(m.left, m.top, m.right + 22, m.bottom), ms, {6, 0, -6, -12, -18, -24, -30, -36, -42, -48, -60}, true, 12.0);
        b.readout(CRect(x0 + 8, mBot - 42, x1 - 8, mBot - 12), [s](UiContext& c) { return fmtDb(c.tele(s == 0 ? kTInHold : kTOutHold)); }, 13.0);
    }

    // ---- left column: DRIVE / BIAS ; right column: OUTPUT / MIX
    b.panel(CRect(252, 250, 452, 760), "");
    b.panel(CRect(1226, 250, 1426, 760), "");
    KnobStyle ks;
    ks.tickCount = 11;
    KnobStyle bi;
    bi.bipolar = true;
    bi.tickCount = 9;
    b.knob(kDrive, 352, 380, 120, "DRIVE", ks, true, "0", "100");
    b.knob(kBias, 352, 630, 120, "BIAS", bi, true, "-12", "+12");
    KnobStyle ob = bi;
    ob.arc = col::cyan;
    b.knob(kOutput, 1326, 380, 120, "OUTPUT", ob, true, "-24", "+24");
    b.knob(kMix, 1326, 630, 120, "MIX", ks, true, "0", "100");

    // ---- VU meters
    NeedleStyle vu;
    vu.dbMin = -20.0;
    vu.dbMax = 3.0;
    vu.redFrom = 0.0;
    vu.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    vu.title = "VU   INPUT";
    b.needle(kTInVu, CRect(464, 250, 834, 468), vu);
    vu.title = "VU   OUTPUT";
    b.needle(kTOutVu, CRect(844, 250, 1214, 468), vu);

    // ---- the tape machine: two reels, tape path, heads, TAPE in/out button in the middle
    const CRect deck(464, 480, 1214, 760);
    b.panel(deck, "");
    b.live(CRect(deck.left + 4, deck.top + 4, deck.right - 4, deck.bottom - 4), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const bool on = u.plain(kTapeIn) >= 0.5;
        const bool run = on && u.tele(kTRunning) > 0.5f;
        const double ang = u.tele(kTReel);
        const double R = 112;
        const CPoint lc(r.left + 150, r.top + 124), rc(r.right - 150, r.top + 124);
        // tape path: from the bottom of each reel down to the head block
        const double hy = r.bottom - 36;
        c->setFrameColor(CColor(92, 60, 32, 255));
        c->setLineWidth(3.0);
        c->drawLine(CPoint(lc.x - R * 0.78, lc.y + 18), CPoint(r.left + 120, hy));
        c->drawLine(CPoint(r.left + 120, hy), CPoint(r.right - 120, hy));
        c->drawLine(CPoint(r.right - 120, hy), CPoint(rc.x + R * 0.78, rc.y + 18));
        // guide rollers and heads
        for (double gx : {r.left + 120.0, r.right - 120.0}) {
            c->setFillColor(CColor(200, 206, 214, 255));
            c->drawEllipse(CRect(gx - 10, hy - 10, gx + 10, hy + 10), kDrawFilled);
        }
        const char* heads[3] = {"E", "R", "P"};
        for (int k = 0; k < 3; ++k) {
            const double hx = r.getCenter().x - 90 + k * 90;
            if (auto p = owned(c->createRoundRectGraphicsPath(CRect(hx - 22, hy - 30, hx + 22, hy - 4), 5.0))) {
                auto g = owned(CGradient::create(0.0, 1.0, CColor(190, 196, 206, 255), CColor(90, 96, 108, 255)));
                c->fillLinearGradient(p, *g, CPoint(0, hy - 30), CPoint(0, hy - 4));
            }
            plainText(c, CRect(hx - 22, hy - 30, hx + 22, hy - 4), heads[k], 12.0, CColor(20, 22, 26, 255), kCenterText, false);
            if (run && k == 1) {
                c->setFillColor(col::alpha(col::amber, 140));
                c->drawRect(CRect(hx - 18, hy - 3, hx + 18, hy), kDrawFilled);
            }
        }
        drawReel(c, lc, R, ang, run);
        drawReel(c, rc, R, ang * 1.07 + 40.0, run); // take-up spins slightly differently
    }, [](UiContext& u) { return std::round(u.tele(kTReel) * 2.0) + (u.tele(kTRunning) > 0.5f ? 0.5 : 0.0) + (u.plain(kTapeIn) >= 0.5 ? 0.25 : 0.0); });
    b.toggle(kTapeIn, CRect(789, 560, 889, 604), "TAPE", 18.0, col::amber);
    b.readout(CRect(764, 612, 914, 640), [](UiContext& c) {
        if (c.plain(kTapeIn) < 0.5) return std::string("tape out");
        char s[32];
        std::snprintf(s, sizeof s, "hit %.1f dB", static_cast<double>(c.tele(kTSat)));
        return std::string(s);
    }, 13.0, col::amber, true);

    // ---- bottom row: TAPE TYPE, SPEED, TAPE FORMULA, HF ROLLOFF, WOW & FLUTTER
    const double r3 = 772, r3b = 900;
    b.panel(CRect(120, r3, 470, r3b), "TAPE TYPE", col::cyan, 17.0);
    b.selector(kTapeType, CRect(138, r3 + 56, 452, r3 + 104), 3, 10.0, 15.0, col::amber);
    b.panel(CRect(480, r3, 740, r3b), "SPEED", col::cyan, 17.0);
    b.selector(kSpeed, CRect(498, r3 + 56, 722, r3 + 104), 2, 10.0, 15.0, col::amber);
    b.panel(CRect(750, r3, 1110, r3b), "TAPE FORMULA", col::cyan, 17.0);
    b.selector(kFormula, CRect(768, r3 + 56, 1092, r3 + 104), 3, 10.0, 15.0, col::amber);
    b.panel(CRect(1120, r3, 1330, r3b), "HF ROLLOFF", col::cyan, 17.0);
    KnobStyle hk;
    hk.tickCount = 6;
    b.knob(kHfRolloff, 1180, r3 + 80, 62, "", hk, false, "2K", "20K");
    b.valueBox(kHfRolloff, CRect(1224, r3 + 64, 1318, r3 + 94), 13.0);
    b.panel(CRect(1340, r3, 1558, r3b), "WOW & FLUTTER", col::cyan, 15.0);
    KnobStyle wk;
    wk.tickCount = 6;
    b.knob(kWow, 1400, r3 + 80, 62, "", wk, false, "0%", "100%");
    b.valueBox(kWow, CRect(1444, r3 + 64, 1546, r3 + 94), 13.0);

    // ---- studio bar
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
}

} // namespace
} // namespace hem::tape

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Tape Saturator";
        i.category = "Fx|Distortion";
        const uint32_t p[4] = {0x48454D52, 0x54415045, 0x5D1F38B2, 0x00000001}, c[4] = {0x48454D52, 0x54415045, 0x5D1F38B2, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::tape::params();
        i.presets = hem::tape::presets();
        i.makeEngine = [] { return std::make_unique<hem::tape::TapeEngine>(); };
        i.buildUi = &hem::tape::buildUi;
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Tape Saturator", 0x48454D52, 0x54415045, 0x5D1F38B2, 0x00000001, 0x48454D52, 0x54415045, 0x5D1F38B2, 0x00000002,
                 "Fx|Distortion")
