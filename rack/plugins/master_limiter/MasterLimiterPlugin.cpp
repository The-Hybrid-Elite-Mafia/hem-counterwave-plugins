// HEM Master Limiter - plugin definition: ids and faceplate (Plate Vault "HEM Elite Rack - Master Limiter").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterLimiterEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::mlim {
namespace {

std::string fmtDb(float db, const char* unit = "dB") {
    if (db < -99.0f) return std::string("-inf ") + unit;
    char b[24];
    std::snprintf(b, sizeof b, "%.1f %s", static_cast<double>(db), unit);
    return b;
}

void buildUi(UiBuilder& b) {
    b.height(1190);
    const double Y1 = b.y1();
    b.title("MASTER LIMITER", "TRUE PEAK  -  LOOKAHEAD  -  UP TO 8x OVERSAMPLING", "BRICKWALL  -  TRANSPARENT  -  LOUD");

    // ---- level meters left / right
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 0;
    ms.segments = 30;
    const double mTop = 250, mBot = 905;
    for (int side = 0; side < 2; ++side) {
        const double x0 = side == 0 ? 120 : 1448, x1 = x0 + 110;
        b.panel(CRect(x0, mTop, x1, mBot), side == 0 ? "IN" : "OUT", col::cyan, 20.0);
        ms.holdSlot = side == 0 ? kTInHold : kTOutHold;
        const CRect m(x0 + 22, mTop + 50, x0 + 42, mBot - 62);
        b.meter(side == 0 ? kTInL : kTOutL, m, ms);
        b.meter(side == 0 ? kTInR : kTOutR, CRect(m.right + 4, m.top, m.right + 24, m.bottom), ms);
        b.meterScale(CRect(m.left, m.top, m.right + 24, m.bottom), ms, {0, -3, -6, -10, -14, -18, -24, -30, -36, -42, -48, -60}, true, 12.0);
        b.readout(CRect(x0 + 10, mBot - 52, x1 - 10, mBot - 16), [side](UiContext& c) { return fmtDb(c.tele(side == 0 ? kTInHold : kTOutHold)); }, 15.0);
    }

    // ---- VU needles
    NeedleStyle vu;
    vu.title = "INPUT  dB";
    b.needle(kTInVu, CRect(250, 250, 740, 470), vu);
    vu.title = "OUTPUT  dB";
    b.needle(kTOutVu, CRect(936, 250, 1426, 470), vu);
    b.paint(CRect(748, 250, 928, 470), [](CDrawContext* c, const CRect& r) {
        recess(c, CRect(r.left + 30, r.top + 70, r.right - 30, r.bottom - 10), 8.0);
    });
    b.readout(CRect(788, 330, 888, 362), [](UiContext& c) { return fmtDb(c.tele(kTGr)); }, 17.0, col::amber, false);
    b.label(CRect(768, 365, 908, 390), "REDUCTION", 13.0, col::dim);
    b.readout(CRect(788, 400, 888, 430), [](UiContext& c) {
        const int lat = static_cast<int>(c.tele(Telemetry::kLatencySlot));
        char s[32];
        std::snprintf(s, sizeof s, "%d smp", lat);
        return std::string(s);
    }, 13.0, col::dim, false);
    b.label(CRect(768, 428, 908, 450), "LATENCY", 12.0, col::dim);

    // ---- main knobs
    b.panel(CRect(250, 485, 1426, 735), "");
    const double ky = 610, kd = 104;
    KnobStyle ks;
    b.knob(kThreshold, 360, ky, kd, "THRESHOLD", ks, true, "-40", "0");
    b.knob(kCeiling, 595, ky, kd, "CEILING", ks, true, "-6", "0");
    b.knob(kRelease, 838, ky, kd, "RELEASE", ks, true, "25", "2k");
    b.knob(kLookahead, 1080, ky, kd, "LOOKAHEAD", ks, true, "0.1", "10");
    KnobStyle kc;
    kc.tickCount = 5;
    kc.arc = col::cyan;
    b.knob(kCharacter, 1316, ky, 92, "", kc, false);
    b.stepLabels(kCharacter, 1316, ky, 64, 12.5);
    b.label(CRect(1236, ky + 70, 1396, ky + 96), "CHARACTER", 16.0);

    // ---- row 3: true peak / ISP, input gain, GR meter, output gain, dither
    const double r3 = 748, r3b = 905;
    b.panel(CRect(250, r3, 470, r3b), "DETECTION");
    b.label(CRect(262, r3 + 40, 360, r3 + 62), "TRUE PEAK", 13.0);
    b.toggle(kTruePeak, CRect(270, r3 + 68, 352, r3 + 104), "ON", 15.0, col::amber);
    b.label(CRect(362, r3 + 40, 460, r3 + 62), "ISP METER", 13.0);
    b.toggle(kIsp, CRect(370, r3 + 68, 452, r3 + 104), "ON", 15.0, col::cyan);
    b.label(CRect(258, r3 + 112, 462, r3 + 148), "TP = limit inter-sample peaks", 11.5, col::dim);

    KnobStyle kb;
    kb.bipolar = true;
    b.panel(CRect(480, r3, 640, r3b), "");
    b.knob(kInGain, 560, r3 + 70, 70, "INPUT GAIN", kb, false, "-12", "+12");
    b.valueBox(kInGain, CRect(515, r3 + 116, 605, r3 + 144), 15.0);

    b.panel(CRect(650, r3, 1026, r3b), "GAIN REDUCTION (dB)", col::cyan, 16.0);
    MeterStyle gr;
    gr.reduction = true;
    gr.horizontal = true;
    gr.dbMax = 20.0;
    gr.segments = 20;
    b.meter(kTGr, CRect(670, r3 + 50, 1006, r3 + 92), gr);
    b.paint(CRect(670, r3 + 96, 1006, r3 + 118), [](CDrawContext* c, const CRect& r) {
        for (int d = 0; d <= 20; d += 2) {
            const double x = r.left + 3 + (r.getWidth() - 6) * d / 20.0;
            plainText(c, CRect(x - 16, r.top, x + 16, r.bottom), d == 20 ? "20+" : std::to_string(d), 13.0, col::label, kCenterText, false);
        }
    });
    b.readout(CRect(760, r3 + 120, 916, r3 + 150), [](UiContext& c) { return "max " + fmtDb(c.tele(kTGrMax)); }, 13.0, col::dim, false);

    b.panel(CRect(1036, r3, 1196, r3b), "");
    b.knob(kOutGain, 1116, r3 + 70, 70, "OUTPUT GAIN", kb, false, "-12", "+12");
    b.valueBox(kOutGain, CRect(1071, r3 + 116, 1161, r3 + 144), 15.0);

    b.panel(CRect(1206, r3, 1426, r3b), "DITHER");
    b.toggle(kDither, CRect(1222, r3 + 56, 1304, r3 + 92), "ON", 15.0, col::cyan);
    b.label(CRect(1314, r3 + 36, 1414, r3 + 56), "BIT DEPTH", 13.0);
    b.stepper(kBitDepth, CRect(1318, r3 + 60, 1412, r3 + 100), 20.0);
    b.label(CRect(1216, r3 + 108, 1418, r3 + 146), "TPDF, for 16/20/24-bit masters", 11.5, col::dim);

    // ---- bottom: modes
    const double r4 = 918, r4b = Y1 - 14;
    const double w = (1558.0 - 120.0 - 30.0) / 4.0;
    const struct { int p; const char* t; CColor k; } rows[4] = {
        {kMode, "LIMITER MODE", col::amber}, {kOversampling, "OVERSAMPLING", col::amber}, {kReleaseMode, "RELEASE MODE", col::amber}, {kLink, "LINK", col::amber}};
    for (int i = 0; i < 4; ++i) {
        const double x0 = 120 + i * (w + 10);
        b.panel(CRect(x0, r4, x0 + w, r4b), rows[i].t, col::cyan, 16.0);
        const int n = static_cast<int>(b.ctx.info().params[static_cast<std::size_t>(rows[i].p)].items.size());
        b.selector(rows[i].p, CRect(x0 + 14, r4 + 52, x0 + w - 14, r4b - 16), n, 8.0, n > 3 ? 15.0 : 13.0, rows[i].k);
    }
}

} // namespace
} // namespace hem::mlim

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Master Limiter";
        i.category = "Fx|Dynamics|Mastering";
        const uint32_t p[4] = {0x48454D52, 0x4D4C494D, 0x3A11C0DE, 0x00000001}, c[4] = {0x48454D52, 0x4D4C494D, 0x3A11C0DE, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::mlim::params();
        i.presets = hem::mlim::presets();
        i.makeEngine = [] { return std::make_unique<hem::mlim::MasterLimiterEngine>(); };
        i.buildUi = &hem::mlim::buildUi;
        // drive it 4 dB so the limiter works on and off (a signal that is limited all the time comes out the same at any
        // drive: the gain follows it exactly)
        i.testSetup = {{hem::mlim::kThreshold, -4.0}};
        // proven by the engine tests instead: TRUE PEAK acts only on inter-sample overs at 1x/2x
        // (mlim_true_peak_catches_intersample_overs); DITHER / BIT DEPTH work at the -96 dB level, below this test's
        // -60 dB "audible" line (mlim_gains_dither_and_meters)
        i.testSkip = {hem::mlim::kTruePeak, hem::mlim::kDither, hem::mlim::kBitDepth};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Master Limiter", 0x48454D52, 0x4D4C494D, 0x3A11C0DE, 0x00000001, 0x48454D52, 0x4D4C494D, 0x3A11C0DE, 0x00000002,
                 "Fx|Dynamics|Mastering")
