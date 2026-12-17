// HEM SilkContour - plugin definition: ids, faceplate (Plate Vault "HEM SILKCONTOUR"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "SilkContourEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::silkcontour {
namespace {

constexpr double kL = 120, kR = 1558;

// a column cell with a title
void cell(UiBuilder& b, double l, double r, double t, double bot, const char* title) {
    b.panel(CRect(l, t, r, bot), "", col::cyan, 14.0);
    b.label(CRect(l, t + 8, r, t + 28), title, 13.0, col::label);
}
void knobCell(UiBuilder& b, int p, double l, double r, double t, double bot, const char* title, CColor c) {
    cell(b, l, r, t, bot, title);
    KnobStyle k;
    k.arc = c;
    k.tickCount = 11;
    b.knob(p, (l + r) / 2, t + 118, 118, "", k, true, "0", "10");
}
void switchCell(UiBuilder& b, int p, double l, double r, double t, double bot, const char* title, int cols, const std::vector<std::string>& texts = {}) {
    cell(b, l, r, t, bot, title);
    b.stepper(p, CRect(l + 14, t + 40, r - 14, t + 80), 15.0);
    const Param& pr = b.ctx.info().params[static_cast<std::size_t>(p)];
    const int n = static_cast<int>(pr.items.size()), rows = (n + cols - 1) / cols;
    b.selector(p, CRect(l + 12, t + 100, r - 12, t + 100 + rows * 36 + (rows - 1) * 6), cols, 6.0, 11.0, col::cyan, texts);
}

// EQ IN/OUT | NOISE FILTER | OUTPUT TRIM | VU | CLIP RESET | MASTER BYPASS
void bottomRow(UiBuilder& b, double t, double bot, int in, int noise, int trim, int bypass, int vuSlot, int clipSlot, int resetId) {
    cell(b, kL, 330, t, bot, "EQ IN/OUT");
    b.select(in, 0.0, CRect(kL + 16, t + 50, kL + 98, t + 90), "OFF", 13.0, col::cyan);
    b.select(in, 1.0, CRect(kL + 108, t + 50, kL + 190, t + 90), "ON", 13.0, col::cyan);
    cell(b, 342, 600, t, bot, "NOISE FILTER");
    b.selector(noise, CRect(356, t + 50, 586, t + 90), 3, 6.0, 12.0, col::cyan);
    cell(b, 612, 820, t, bot, "OUTPUT TRIM");
    KnobStyle k;
    k.arc = col::cyan;
    k.bipolar = true;
    b.knob(trim, 716, t + 82, 76, "", k, true, "-18", "+18");
    b.panel(CRect(832, t, 1186, bot), "", col::cyan, 14.0);
    NeedleStyle v;
    v.dbMin = -18.0;
    v.dbMax = 18.0;
    v.redFrom = 12.0;
    v.marks = {-18, -12, -6, 0, 6, 12, 18};
    v.title = "dB";
    b.needle(vuSlot, CRect(846, t + 10, 1172, bot - 10), v);
    cell(b, 1198, 1360, t, bot, "CLIP");
    b.live(CRect(1268, t + 38, 1290, t + 60), [clipSlot](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(clipSlot) > 0.5f);
    }, [clipSlot](UiContext& u) { return static_cast<double>(u.tele(clipSlot)); });
    b.action(resetId, CRect(1224, t + 72, 1334, t + 106), "CLIP RESET", 12.0, CColor(255, 80, 80, 255));
    cell(b, 1372, kR, t, bot, "");
    b.toggle(bypass, CRect(1388, t + 40, 1542, t + 100), "MASTER BYPASS", 12.0, col::cyan);
}

void sectionHeader(UiBuilder& b, double t, const char* name, const char* sub) {
    b.label(CRect(kL + 10, t, kL + 330, t + 34), name, 24.0, col::cyan, kLeftText, true);
    b.label(CRect(kL + 330, t + 8, kL + 800, t + 30), sub, 13.0, col::label, kLeftText);
}

void buildUi(UiBuilder& b) {
    b.height(1480);
    const double Y1 = b.y1();
    b.title("HEM SILKCONTOUR", "BROADBAND & MIDRANGE TONE", "PASSIVE-STYLE  -  SMOOTH  -  MUSICAL");
    b.toolBar(CRect(262, 246, 1416, 286));
    const double cw = (kR - kL - 7 * 8) / 8.0;
    auto col8 = [&](int i) { return std::pair<double, double>(kL + i * (cw + 8), kL + i * (cw + 8) + cw); };

    // ================= BROADBAND
    double t = 300;
    sectionHeader(b, t, "BROADBAND", "BROADBAND TONE SHAPING");
    t += 42;
    const double r1 = t + 250;
    {
        auto [l0, r0] = col8(0);
        switchCell(b, kLowFreq, l0, r0, t, r1, "LOW FREQ", 4, {"20", "30", "60", "100"});
        auto [l1, rr1] = col8(1);
        knobCell(b, kLowBoost, l1, rr1, t, r1, "LOW BOOST", col::cyan);
        auto [l2, r2] = col8(2);
        knobCell(b, kLowAtten, l2, r2, t, r1, "LOW ATTEN", col::amber);
        auto [l3, r3] = col8(3);
        knobCell(b, kHighBoost, l3, r3, t, r1, "HIGH BOOST", col::cyan);
        auto [l4, r4] = col8(4);
        switchCell(b, kHighFreq, l4, r4, t, r1, "HIGH FREQ", 4, {"3", "4", "5", "8", "10", "12", "16"});
        auto [l5, r5] = col8(5);
        switchCell(b, kBandwidth, l5, r5, t, r1, "BANDWIDTH", 3, {"SHARP", "MED", "WIDE"});
        auto [l6, r6] = col8(6);
        knobCell(b, kHighAtten, l6, r6, t, r1, "HIGH ATTEN", col::amber);
        auto [l7, r7] = col8(7);
        switchCell(b, kAttenFreq, l7, r7, t, r1, "ATTEN FREQ", 3, {"5", "10", "20"});
    }
    bottomRow(b, r1 + 10, r1 + 172, kBbIn, kBbNoise, kBbTrim, kBbBypass, kTVuBb, kTClipBb, 1);

    // ================= MIDRANGE
    t = r1 + 186;
    sectionHeader(b, t, "MIDRANGE", "MIDRANGE TONE SCULPTING");
    t += 42;
    const double r2 = t + 250;
    const double w6 = (kR - kL - 5 * 8) / 6.0;
    auto col6 = [&](int i, double span = 1.0) { return std::pair<double, double>(kL + i * (w6 + 8), kL + i * (w6 + 8) + w6 * span + (span - 1.0) * 8); };
    {
        auto [a0, a1] = col6(0);
        knobCell(b, kLmBoost, a0, a1, t, r2, "LOW-MID BOOST", col::cyan);
        auto [c0, c1] = col6(1);
        switchCell(b, kLmFreq, c0, c1, t, r2, "FREQ", 3, {"200", "300", "500", "700", "1000"});
        auto [d0, d1] = col6(2);
        knobCell(b, kMidDip, d0, d1, t, r2, "MID DIP", col::amber);
        auto [e0, e1] = col6(3);
        switchCell(b, kMidFreq, e0, e1, t, r2, "FREQ", 4);
        auto [g0, g1] = col6(4);
        knobCell(b, kHmBoost, g0, g1, t, r2, "HIGH-MID BOOST", col::cyan);
        auto [h0, h1] = col6(5);
        switchCell(b, kHmFreq, h0, h1, t, r2, "FREQ", 3, {"1.5", "2", "3", "4", "5"});
    }
    bottomRow(b, r2 + 10, r2 + 172, kMrIn, kMrNoise, kMrTrim, kMrBypass, kTVuMr, kTClipMr, 2);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::silkcontour

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM SilkContour";
        i.category = "Fx|EQ";
        const uint32_t p[4] = {0x48454D52, 0x534C4B43, 0x0E5A93D7, 0x00000001}, c[4] = {0x48454D52, 0x534C4B43, 0x0E5A93D7, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::silkcontour::params();
        i.presets = hem::silkcontour::presets();
        i.makeEngine = [] { return std::make_unique<hem::silkcontour::SilkContourEngine>(); };
        i.buildUi = &hem::silkcontour::buildUi;
        i.help = {
            "SILKCONTOUR  -  two classic passive-style tone sections in a row: BROADBAND, then MIDRANGE.",
            "Starts flat: every BOOST / ATTEN / DIP knob at 0 does nothing. Turn a knob, then pick its frequency.",
            "LOW BOOST + LOW ATTEN at the same LOW FREQ: the old trick, a deep bump with the mud dipped out above it.",
            "HIGH BOOST at HIGH FREQ adds air or presence. BANDWIDTH: SHARP = narrow, WIDE = broad and smooth.",
            "HIGH ATTEN softens the very top (ATTEN FREQ 5, 10 or 20 kHz).",
            "MIDRANGE: LOW-MID BOOST adds body, MID DIP cleans boxiness or honk, HIGH-MID BOOST adds bite.",
            "Each section: EQ IN/OUT to compare, NOISE FILTER removes 50 or 60 Hz hum, OUTPUT TRIM sets level.",
            "VU shows each section's output (0 = -18 dBFS). CLIP lamp = over 0 dBFS (CLIP RESET). BYPASS = section off.",
        };
        using namespace hem::silkcontour;
        i.testSetup = {{kLowBoost, 4.0}, {kLowAtten, 3.0}, {kHighBoost, 3.0}, {kHighAtten, 3.0}, {kLmBoost, 3.0}, {kMidDip, 3.0},
                       {kHmBoost, 3.0}, {kBbTrim, -3.0}, {kMrTrim, -2.0}, {kBbNoise, kHum60}, {kMrNoise, kHum50}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM SilkContour", 0x48454D52, 0x534C4B43, 0x0E5A93D7, 0x00000001, 0x48454D52, 0x534C4B43, 0x0E5A93D7, 0x00000002, "Fx|EQ")
