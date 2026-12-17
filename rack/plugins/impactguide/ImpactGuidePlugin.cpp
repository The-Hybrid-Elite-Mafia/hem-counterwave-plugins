// HEM ImpactGuide - plugin definition: ids, faceplate (Plate Vault "HEM IMPACTGUIDE"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EqGraphUi.h"
#include "ImpactGuideEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::impactguide {
namespace {

double grAtUi(UiContext& u, double f) {
    // display points are log spaced 20 Hz .. 20 kHz: interpolate
    const double pt = std::clamp(std::log(f / 20.0) / std::log(1000.0) * (dsp::Analyzer::kPoints - 1), 0.0, dsp::Analyzer::kPoints - 1.0);
    const int i = std::min(static_cast<int>(pt), dsp::Analyzer::kPoints - 2);
    const double fr = pt - i;
    return -(u.tele(kTGr + i) * (1.0 - fr) + u.tele(kTGr + i + 1) * fr);
}

void vu(UiBuilder& b, double x, double top, double bottom, int vuSlot, int pkSlot, int clipSlot, const char* name) {
    MeterStyle m;
    m.dbMin = -20.0;
    m.dbMax = 3.0;
    m.segments = 23;
    b.meter(vuSlot, CRect(x, top + 34, x + 26, bottom - 64), m);
    b.meterScale(CRect(x, top + 34, x + 26, bottom - 64), m, {3, 0, -3, -6, -10, -20}, true, 10.0);
    b.label(CRect(x - 30, top + 10, x + 60, top + 28), name, 11.0, col::label);
    b.readout(CRect(x - 30, bottom - 58, x + 66, bottom - 34), [pkSlot](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%.1f", std::max(-99.0, static_cast<double>(u.tele(pkSlot))));
        return std::string(s);
    }, 11.0, col::cyan, true);
    b.live(CRect(x + 4, bottom - 28, x + 22, bottom - 10), [clipSlot](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(clipSlot) > 0.5f);
    }, [clipSlot](UiContext& u) { return static_cast<double>(u.tele(clipSlot)); });
}

void buildUi(UiBuilder& b) {
    b.height(1500);
    const double Y1 = b.y1();
    b.title("HEM IMPACTGUIDE", "ADAPTIVE SPECTRAL DYNAMICS", "FINDS AND CALMS HARSH PEAKS  -  FRAME BY FRAME");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc;
    kcb.bipolar = true;
    const double T = 298, B = Y1 - 74;

    // ================= screens
    {
        eqs::ui::GraphConfig g;
        g.title = "INPUT SPECTRUM";
        g.dbTop = 0.0;
        g.dbBottom = -90.0;
        g.marks = {0, -18, -36, -54, -72, -90};
        g.spectrum = kTSpec;
        b.add(new eqs::ui::EqGraph(CRect(120, T, 834, T + 330), b.ctx, g));
    }
    {
        eqs::ui::GraphConfig g;
        g.title = "GAIN REDUCTION";
        g.dbTop = 0.0;
        g.dbBottom = -36.0;
        g.marks = {0, -6, -12, -18, -24, -30, -36};
        g.live = [](UiContext& u, double f) { return grAtUi(u, f); };
        g.key = [](UiContext& u) {
            double k = 0.0;
            for (int i = 0; i < dsp::Analyzer::kPoints; i += 4) k += u.tele(kTGr + i) * (i + 1);
            return k;
        };
        b.add(new eqs::ui::EqGraph(CRect(844, T, 1558, T + 330), b.ctx, g));
    }

    // ================= THRESHOLD
    const double R = T + 342, R2 = T + 690;
    b.panel(CRect(120, R, 400, R2 - 12), "THRESHOLD", col::amber, 16.0);
    b.knob(kThreshold, 260, R + 140, 150, "", ka, true, "-36", "NONE");
    b.readout(CRect(150, R + 290, 370, R + 320), [](UiContext& u) {
        const double t = u.plain(kThreshold);
        char s[40];
        if (t >= -0.05) std::snprintf(s, sizeof s, "NO PROCESSING");
        else std::snprintf(s, sizeof s, "%.1f dB", t);
        return std::string(s);
    }, 14.0, col::amber, true);

    // ================= FOCUS BAND
    b.panel(CRect(412, R, 1050, R2 - 12), "FOCUS BAND", col::cyan, 16.0);
    {
        eqs::ui::GraphConfig g;
        g.dbTop = 12.0;
        g.dbBottom = -12.0;
        g.marks = {12, 6, 0, -6, -12};
        g.curve = [](UiContext& u, double f) {
            return focusDb(f, u.plain(kFocusFreq), u.plain(kFocusGain), static_cast<int>(std::lround(u.plain(kFocusShape))));
        };
        g.nodes = [](UiContext& u) {
            eqs::ui::GraphNode n;
            n.f = u.plain(kFocusFreq);
            n.db = u.plain(kFocusGain);
            n.fParam = kFocusFreq;
            n.gParam = kFocusGain;
            n.col = col::amber;
            n.label = "F";
            return std::vector<eqs::ui::GraphNode>{n};
        };
        g.key = [](UiContext& u) { return eqs::ui::paramKey(u); };
        b.add(new eqs::ui::EqGraph(CRect(426, R + 30, 1036, R + 196), b.ctx, g));
    }
    b.knob(kFocusFreq, 540, R + 268, 64, "FREQUENCY", kc, true, "20", "20k");
    b.knob(kFocusGain, 700, R + 268, 64, "GAIN", kcb, true, "-12", "+12");
    b.selector(kFocusShape, CRect(790, R + 248, 1030, R + 282), 3, 4.0, 11.0, col::cyan, {"BELL", "LO SHELF", "HI SHELF"});
    b.label(CRect(790, R + 288, 1030, R + 304), "drag F: up = cut more there,", 9.5, col::dim);
    b.label(CRect(790, R + 304, 1030, R + 320), "down = leave it alone", 9.5, col::dim);

    // ================= TILT / SPEED / KNEE
    b.panel(CRect(1062, R, 1558, R2 - 12), "RESPONSE", col::cyan, 16.0);
    b.knob(kTilt, 1170, R + 120, 100, "TILT", kcb, true, "DARK", "BRIGHT");
    b.knob(kSpeed, 1440, R + 120, 100, "SPEED", kc, true, "SLOW", "FAST");
    b.readout(CRect(1380, R + 218, 1500, R + 242), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%.0f ms", speedMs(u.plain(kSpeed)));
        return std::string(s);
    }, 12.0, col::cyan, false);
    b.label(CRect(1080, R + 256, 1540, R + 274), "KNEE", 12.0, col::label);
    b.selector(kKnee, CRect(1100, R + 280, 1520, R + 316), 3, 6.0, 12.0, col::cyan);

    // ================= OUTPUT
    b.panel(CRect(120, R2, 1050, B), "OUTPUT", col::cyan, 16.0);
    b.knob(kMix, 250, R2 + 120, 100, "WET / DRY", kc, true, "DRY", "WET");
    b.knob(kOutput, 450, R2 + 120, 100, "OUTPUT GAIN", kcb, true, "-24", "+24");
    b.toggle(kAutoGain, CRect(560, R2 + 60, 760, R2 + 96), "AUTO GAIN", 12.0, col::cyan);
    b.readout(CRect(560, R2 + 100, 760, R2 + 124), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "+%.1f dB", static_cast<double>(u.tele(kTAuto)));
        return std::string(s);
    }, 11.0, col::dim, false);
    b.action(2, CRect(560, R2 + 140, 760, R2 + 176), "LEVEL MATCH", 12.0, col::amber);
    b.label(CRect(790, R2 + 40, 1030, R2 + 58), "MODE", 12.0, col::label);
    b.selector(kMode, CRect(800, R2 + 62, 1020, R2 + 142), 1, 6.0, 12.0, col::amber);
    b.readout(CRect(800, R2 + 148, 1020, R2 + 172), [](UiContext& u) {
        char s[40];
        const double fs = std::max(8000.0, static_cast<double>(u.tele(hem::rack::Telemetry::kRateSlot)));
        std::snprintf(s, sizeof s, "latency %.1f ms", fftSize(static_cast<int>(std::lround(u.plain(kMode)))) / fs * 1000.0);
        return std::string(s);
    }, 11.0, col::dim, false);
    b.label(CRect(140, R2 + 230, 1030, R2 + 250), "MAX REDUCTION NOW", 11.0, col::label);
    b.readout(CRect(440, R2 + 256, 730, R2 + 288), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTMaxGr)));
        return std::string(s);
    }, 15.0, col::amber, true);

    b.panel(CRect(1062, R2, 1558, B), "METERS", col::cyan, 16.0);
    vu(b, 1130, R2 + 30, B - 10, kTVuIn, kTPkIn, kTClipIn, "INPUT");
    vu(b, 1270, R2 + 30, B - 10, kTVuOut, kTPkOut, kTClipOut, "OUTPUT");
    b.action(1, CRect(1380, R2 + 60, 1530, R2 + 94), "RESET PEAKS", 11.0, CColor(255, 90, 90, 255));
    b.toggle(kBypass, CRect(1380, B - 56, 1540, B - 16), "BYPASS", 13.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::impactguide

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ImpactGuide";
        i.category = "Fx|EQ|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x494D4744, 0x0B7D52A9, 0x00000001}, c[4] = {0x48454D52, 0x494D4744, 0x0B7D52A9, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::impactguide::params();
        i.presets = hem::impactguide::presets();
        i.makeEngine = [] { return std::make_unique<hem::impactguide::ImpactGuideEngine>(); };
        i.buildUi = &hem::impactguide::buildUi;
        i.help = {
            "IMPACTGUIDE  -  finds harsh, ringing frequencies moment by moment and turns only those down.",
            "Starts with THRESHOLD at NONE = no processing. Turn THRESHOLD left: how deep it may cut (down to -36 dB).",
            "GAIN REDUCTION screen shows what is being cut right now, at every frequency.",
            "FOCUS BAND: drag the F dot. Up (+) = listen harder there (cut more), down (-) = leave that area alone.",
            "SHAPE: BELL around the frequency, LO SHELF everything below it, HI SHELF everything above it.",
            "TILT: DARK = cut highs more easily, BRIGHT = keep the highs. SPEED: SLOW = smooth, FAST = catches quick peaks.",
            "KNEE: HARD = exact, SOFT = gentler start. WET / DRY blends with the original.",
            "AUTO GAIN puts back the level lost; LEVEL MATCH sets OUTPUT GAIN once so before / after are equally loud.",
            "MODE: QUALITY (43 ms latency, finest) or LOW LATENCY (11 ms, for live playing).",
        };
        using namespace hem::impactguide;
        i.testSetup = {{kThreshold, -24.0}, {kFocusGain, 6.0}, {kTilt, 30.0}, {kMix, 80.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ImpactGuide", 0x48454D52, 0x494D4744, 0x0B7D52A9, 0x00000001, 0x48454D52, 0x494D4744, 0x0B7D52A9, 0x00000002, "Fx|EQ|Dynamics")
