// HEM StrikeClamp - plugin definition: ids, faceplate (Plate Vault "HEM STRIKECLAMP"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "StrikeClampEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::strikeclamp {
namespace {

void offOn(UiBuilder& b, int p, double x, double y, double w, CColor c) {
    b.select(p, 0.0, CRect(x, y, x + w, y + 40), "OFF", 13.0, c);
    b.select(p, 1.0, CRect(x + w + 8, y, x + 2 * w + 8, y + 40), "ON", 13.0, c);
}

void buildUi(UiBuilder& b) {
    b.height(1380);
    const double Y1 = b.y1();
    b.title("HEM STRIKECLAMP", "FAST CHARACTER COMPRESSION", "FET  -  FAST  -  AGGRESSIVE");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc, kab = ka;
    kcb.bipolar = kab.bipolar = true;
    KnobStyle k7 = kc;
    k7.tickCount = 7;
    const double T = 298, B = Y1 - 74;

    // ================= INPUT | VU | OUTPUT
    b.panel(CRect(120, T, 460, T + 400), "INPUT", col::cyan, 20.0);
    b.knob(kInput, 290, T + 190, 200, "", kcb, true, "-24", "+24");
    b.panel(CRect(472, T, 1206, T + 400), "", col::cyan, 16.0);
    {
        NeedleStyle v;
        v.dbMin = -20.0;
        v.dbMax = 6.0;
        v.redFrom = 0.0;
        v.marks = {-20, -10, -7, -5, -3, 0, 3, 6};
        v.title = "VU";
        b.needle(kTVu, CRect(500, T + 22, 1178, T + 284), v);
    }
    b.selector(kMeter, CRect(540, T + 312, 940, T + 356), 3, 12.0, 15.0, col::amber, {"IN", "GR", "OUT"});
    b.label(CRect(980, T + 296, 1160, T + 314), "CLIP", 12.0, CColor(255, 80, 80, 255));
    b.live(CRect(1059, T + 318, 1081, T + 340), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    b.label(CRect(980, T + 342, 1160, T + 358), "OVER", 10.0, col::dim);
    b.action(1, CRect(1020, T + 360, 1120, T + 392), "RESET", 12.0, CColor(255, 80, 80, 255));
    b.panel(CRect(1218, T, 1558, T + 400), "OUTPUT", col::amber, 20.0);
    b.knob(kOutput, 1388, T + 190, 200, "", kab, true, "-24", "+24");

    // ================= ATTACK | RATIO | RELEASE | MODEL
    const double M = T + 412;
    b.panel(CRect(120, M, 1558, M + 256), "", col::cyan, 16.0);
    b.knob(kAttack, 300, M + 108, 120, "ATTACK", k7, true, "SLOW", "FAST");
    b.label(CRect(560, M + 18, 1000, M + 40), "RATIO", 15.0, col::label);
    b.selector(kRatio, CRect(520, M + 60, 1040, M + 120), 5, 10.0, 18.0, col::cyan);
    b.readout(CRect(540, M + 140, 1020, M + 168), [](UiContext& u) {
        const int r = static_cast<int>(std::lround(u.plain(kRatio)));
        return std::string(r == kRMax ? "ALL BUTTONS IN: over-compression + grit" : "ratio : 1 above the fixed threshold");
    }, 11.0, col::dim, false);
    b.knob(kRelease, 1150, M + 108, 120, "RELEASE", k7, true, "SLOW", "FAST");
    b.label(CRect(1300, M + 18, 1540, M + 40), "MODEL", 15.0, col::label);
    b.selector(kModel, CRect(1300, M + 70, 1540, M + 120), 2, 8.0, 14.0, col::cyan);
    b.label(CRect(1300, M + 130, 1540, M + 168), "A = gritty   B = clean", 10.5, col::dim);
    b.readout(CRect(160, M + 224, 440, M + 246), [](UiContext& u) {
        char s[48];
        std::snprintf(s, sizeof s, "%.0f us", 1000.0 * attackMs(u.plain(kAttack)));
        return std::string(s);
    }, 12.0, col::cyan, false);
    b.readout(CRect(1010, M + 224, 1290, M + 246), [](UiContext& u) {
        char s[48];
        std::snprintf(s, sizeof s, "%.0f ms", releaseMs(u.plain(kRelease)));
        return std::string(s);
    }, 12.0, col::cyan, false);

    // ================= bottom row
    const double R = M + 268;
    b.panel(CRect(120, R, 340, B), "COMPRESSION", col::cyan, 14.0);
    offOn(b, kCompression, 140, R + 80, 86, col::cyan);
    b.panel(CRect(352, R, 572, B), "AUTO MAKEUP", col::cyan, 14.0);
    offOn(b, kAutoMakeup, 372, R + 80, 86, col::cyan);
    b.readout(CRect(372, R + 140, 552, R + 164), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%+.1f dB", static_cast<double>(u.tele(kTMakeup)));
        return std::string(s);
    }, 12.0, col::dim, false);
    b.panel(CRect(584, R, 850, B), "MIX", col::cyan, 14.0);
    b.knob(kMix, 717, R + 100, 100, "", kc, true, "0", "100");
    b.panel(CRect(862, R, 1128, B), "POST-MIX TRIM", col::cyan, 14.0);
    b.knob(kTrim, 995, R + 100, 100, "", kcb, true, "-18", "+18");
    b.panel(CRect(1140, R, 1360, B), "ANALOG NOISE", col::cyan, 14.0);
    b.selector(kNoise, CRect(1152, R + 80, 1348, R + 120), 3, 6.0, 12.0, col::cyan);
    b.panel(CRect(1372, R, 1558, B), "MASTER BYPASS", col::cyan, 14.0);
    b.toggle(kBypass, CRect(1392, R + 70, 1538, R + 130), "MASTER BYPASS", 12.0, col::cyan);
    b.label(CRect(1372, R + 146, 1558, R + 164), "GAIN REDUCTION", 10.5, col::label);
    b.readout(CRect(1392, R + 168, 1538, R + 194), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTGr)));
        return std::string(s);
    }, 14.0, col::amber, false);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::strikeclamp

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM StrikeClamp";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x53434C50, 0x71A3E05C, 0x00000001}, c[4] = {0x48454D52, 0x53434C50, 0x71A3E05C, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::strikeclamp::params();
        i.presets = hem::strikeclamp::presets();
        i.makeEngine = [] { return std::make_unique<hem::strikeclamp::StrikeClampEngine>(); };
        i.buildUi = &hem::strikeclamp::buildUi;
        i.help = {
            "STRIKECLAMP  -  a fast, punchy FET-style compressor for vocals, drums, 808s and plucked strings.",
            "Starts neutral: INPUT 0 / OUTPUT 0 = nothing under 0 dBFS is touched.",
            "INPUT: drive the sound into the compressor. More INPUT = more squeeze. Watch GR on the VU.",
            "OUTPUT: set the level back after the squeeze (+-24 dB). Or turn AUTO MAKEUP ON to do it for you.",
            "ATTACK / RELEASE: 1 = slow, 7 = fast (attack 800 to 20 microseconds, release 1.1 s to 50 ms).",
            "RATIO 4 / 8 / 12 / 20: how hard it clamps. MAX = all buttons in: wild over-compression with grit.",
            "MODEL: MODE A = gritty colour that grows as it compresses. MODE B = cleaner and smoother.",
            "COMPRESSION OFF takes the gain cell out. MIX blends in the dry sound (parallel). TRIM = final level.",
            "ANALOG NOISE adds faint mains hum (50 / 60 Hz) and hiss. CLIP lamp = output went over 0 dBFS (RESET).",
        };
        using namespace hem::strikeclamp;
        i.testSetup = {{kInput, 12.0}, {kOutput, -6.0}, {kAttack, 5.0}, {kRelease, 5.0}, {kMix, 80.0}, {kTrim, -2.0}};
        // METER is display-only (strikeclamp_vu); AUTO MAKEUP builds up over seconds (strikeclamp_auto_makeup);
        // ANALOG NOISE is deliberately faint, -78 dBFS (strikeclamp_noise)
        i.testSkip = {kAutoMakeup, kNoise};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM StrikeClamp", 0x48454D52, 0x53434C50, 0x71A3E05C, 0x00000001, 0x48454D52, 0x53434C50, 0x71A3E05C, 0x00000002, "Fx|Dynamics")
