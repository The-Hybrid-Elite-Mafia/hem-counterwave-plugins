// HEM Stereo Phase Lab - plugin definition: ids, faceplate (Plate Vault "STEREO PHASE LAB"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PhaseLabEngine.h"
#include "RackFactory.h"
#include "RackUi.h"
#include "StereoUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::phaselab {
namespace {

std::string dbText(float v) {
    char s[24];
    if (v < -99.0f) std::snprintf(s, sizeof s, "-inf");
    else std::snprintf(s, sizeof s, "%.1f", static_cast<double>(v));
    return s;
}

// peak bars (L R) with RMS lines, Pmax / Rmax numbers
void meterColumn(UiBuilder& b, double x0, double x1, double top, double bot, bool out) {
    b.panel(CRect(x0, top, x1, bot), out ? "OUTPUT  dBFS" : "INPUT  dBFS", col::cyan, 15.0);
    b.label(CRect(x0 + 8, top + 34, x1 - 8, top + 50), out ? "POST-FX  -  PEAK + RMS 300 ms" : "PEAK + RMS 300 ms", 10.5, col::dim);
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 0;
    const double cx = (x0 + x1) / 2, mt = top + 60, mb = bot - 84;
    const int pk = out ? kTOutPkL : kTInPkL, rm = out ? kTOutRmsL : kTInRmsL;
    ms.holdSlot = rm;
    b.meter(pk, CRect(cx - 40, mt, cx - 6, mb), ms);
    ms.holdSlot = rm + 1;
    b.meter(pk + 1, CRect(cx + 6, mt, cx + 40, mb), ms);
    b.meterScale(CRect(cx - 40, mt, cx + 40, mb), ms, {0, -6, -12, -18, -24, -30, -36, -42, -48, -54, -60}, true, 10.5);
    b.label(CRect(cx - 40, mb + 4, cx - 6, mb + 20), "L", 11.0, col::dim);
    b.label(CRect(cx + 6, mb + 4, cx + 40, mb + 20), "R", 11.0, col::dim);
    b.readout(CRect(x0 + 10, bot - 58, x1 - 10, bot - 36), [pk](UiContext& u) {
        return "Pmax " + dbText(std::max(u.tele(pk), u.tele(pk + 1)));
    }, 12.0, col::cyan, false);
    b.readout(CRect(x0 + 10, bot - 34, x1 - 10, bot - 12), [rm](UiContext& u) {
        return "Rmax " + dbText(std::max(u.tele(rm), u.tele(rm + 1)));
    }, 12.0, col::label, false);
}

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("STEREO PHASE LAB", "STEREO WIDTH  -  MONO BASS  -  PHASE", "GONIOMETER  -  CORRELATION  -  INVERT / SWAP / MONO");
    const double top = 246, bot = Y1 - 74;
    meterColumn(b, 120, 300, top, bot, false);
    meterColumn(b, 1378, 1558, top, bot, true);

    // screens
    const double sB = 600;
    b.panel(CRect(312, top, 846, sB), "STEREO FIELD (GONIOMETER)", col::cyan, 15.0);
    hem::stereo::ui::goniometer(b, CRect(328, top + 36, 830, sB - 14), kTGonL, kTGonR, kGonN, "POST-FX  -  M vertical, S horizontal");
    b.panel(CRect(858, top, 1366, sB), "CORRELATION", col::amber, 15.0);
    hem::stereo::ui::correlationBar(b, CRect(876, top + 60, 1348, top + 140), kTCorr);
    b.readout(CRect(1020, top + 156, 1204, top + 192), [](UiContext& u) {
        char s[24];
        std::snprintf(s, sizeof s, "%+.3f", static_cast<double>(u.tele(kTCorr)));
        return std::string(s);
    }, 18.0, col::cyan);
    b.readout(CRect(876, top + 210, 1348, top + 236), [](UiContext& u) {
        const double c = u.tele(kTCorr);
        return std::string(c > 0.9 ? "almost mono" : c > 0.3 ? "healthy stereo" : c > -0.1 ? "very wide: check in mono" : "out of phase: press MONO to hear the loss");
    }, 13.0, col::label, false);

    // knobs
    const double kcy = sB + 128;
    const double bT0 = bot - 60;
    for (int k = 0; k < 4; ++k) b.panel(CRect(312 + k * 266, sB + 12, 312 + k * 266 + 254, bT0 - 12), "", k % 2 ? col::amber : col::cyan);
    KnobStyle kc;
    kc.arc = col::cyan;
    kc.origin = 0.5;
    b.knob(kWidth, 446, kcy, 104, "WIDTH", kc, true, "0%", "200%");
    KnobStyle km;
    km.arc = col::amber;
    b.knob(kMonoBass, 708, kcy, 104, "MONO BASS", km, true, "20", "500");
    KnobStyle kb;
    kb.arc = col::cyan;
    kb.bipolar = true;
    b.knob(kBalance, 970, kcy, 104, "BALANCE", kb, true, "L", "R");
    KnobStyle ko;
    ko.arc = col::amber;
    ko.origin = 0.5;
    b.knob(kOutput, 1232, kcy, 104, "OUTPUT", ko, true, "-24", "+24");

    // switches
    const double bT = bot - 60, bB = bot - 8;
    const double bw = (1366 - 312 - 4 * 14) / 5.0;
    const int sw[5] = {kMonoBassOn, kMono, kInvertL, kInvertR, kSwap};
    const char* nm[5] = {"MONO BASS ENABLE", "MONO", "INVERT L", "INVERT R", "SWAP L/R"};
    for (int k = 0; k < 5; ++k)
        b.toggle(sw[k], CRect(312 + k * (bw + 14), bT, 312 + k * (bw + 14) + bw, bB), nm[k], 14.0, k == 0 ? col::amber : col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::phaselab

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Stereo Phase Lab";
        i.category = "Fx|Spatial";
        const uint32_t p[4] = {0x48454D52, 0x50484C42, 0x7C21E94A, 0x00000001}, c[4] = {0x48454D52, 0x50484C42, 0x7C21E94A, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::phaselab::params();
        i.presets = hem::phaselab::presets();
        i.makeEngine = [] { return std::make_unique<hem::phaselab::PhaseLabEngine>(); };
        i.buildUi = &hem::phaselab::buildUi;
        i.help = {
            "STEREO PHASE LAB  -  see and fix the stereo picture of a track or a whole mix.",
            "WIDTH: 0 % = mono, 100 % = as it is (start), 200 % = twice as wide.",
            "MONO BASS ENABLE + MONO BASS: everything below that frequency goes dead centre (808s, kicks, bass).",
            "BALANCE: lean left or right. OUTPUT: level.",
            "MONO: hear the mix in mono (phone / club check). INVERT L / INVERT R: flip one side's polarity",
            "      (fixes a mic wired backwards). SWAP L/R: exchange the sides.",
            "Goniometer: a vertical line = mono, a wide blob = wide stereo, a flat line = out of phase.",
            "CORRELATION: +1 = mono, 0 = very wide, below 0 = parts cancel in mono (fix it before release).",
            "No delay added. Click this page to close it.",
        };
        using namespace hem::phaselab;
        // a side signal for WIDTH / MONO BASS to act on, the crossover switched in, a little balance
        i.testSetup = {{kWidth, 130.0}, {kMonoBassOn, 1.0}, {kMonoBass, 150.0}, {kBalance, 10.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Stereo Phase Lab", 0x48454D52, 0x50484C42, 0x7C21E94A, 0x00000001, 0x48454D52, 0x50484C42, 0x7C21E94A, 0x00000002,
                 "Fx|Spatial")
