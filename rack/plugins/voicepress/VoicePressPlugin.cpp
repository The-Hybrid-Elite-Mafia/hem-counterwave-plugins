// HEM VoicePress - plugin definition: ids, faceplate (Plate Vault "HEM VOICEPRESS"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "VoicePressEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::voicepress {
namespace {

std::string dbText(float v, const char* fmt) {
    char s[32];
    std::snprintf(s, sizeof s, fmt, static_cast<double>(v));
    return s;
}

void stage(UiBuilder& b, int p, double l, double r, double T, double B, const char* title, CColor c, double zeroFrac = 0.0) {
    b.panel(CRect(l, T, r, B), title, c, 22.0);
    const double cx = (l + r) / 2;
    b.valueBox(p, CRect(cx - 80, T + 56, cx + 80, T + 92), 18.0, c);
    FaderStyle fs;
    fs.glow = c;
    fs.zeroFrac = zeroFrac;
    b.fader(p, CRect(cx - 26, T + 110, cx + 26, B - 86), fs);
}

void buildUi(UiBuilder& b) {
    b.height(1280);
    const double Y1 = b.y1();
    b.title("HEM VOICEPRESS", "VOCAL DYNAMICS", "GATE  -  COMPRESS  -  LIMIT");
    b.toolBar(CRect(262, 246, 1416, 286));
    const double T = 298, F = T + 520;

    // ================= three faders
    stage(b, kGate, 120, 590, T, F, "GATE", col::cyan);
    b.label(CRect(120, F - 76, 590, F - 56), "bottom = OFF   -   pauses under this level go quiet", 11.0, col::dim);
    stage(b, kComp, 604, 1074, T, F, "COMPRESSION", col::amber, 1.0); // the squeeze grows down from 0
    b.label(CRect(604, F - 76, 1074, F - 56), "0 = OFF   -   lower = more squeeze (3:1, soft knee)", 11.0, col::dim);
    stage(b, kCeiling, 1088, 1558, T, F, "OUTPUT CEILING", col::cyan);
    b.toggle(kLink, CRect(1203, F - 74, 1443, F - 34), "COMP + CEILING LINK", 13.0, col::cyan);

    // ================= signal path
    const double S = F + 14;
    b.label(CRect(620, S, 1060, S + 20), "SIGNAL PATH", 13.0, col::label);
    b.toggle(kGateOn, CRect(560, S + 26, 720, S + 62), "GATE", 14.0, col::cyan);
    b.label(CRect(722, S + 26, 756, S + 62), ">", 18.0, col::label);
    b.toggle(kCompOn, CRect(758, S + 26, 918, S + 62), "COMPRESS", 14.0, col::amber);
    b.label(CRect(920, S + 26, 954, S + 62), ">", 18.0, col::label);
    b.toggle(kLimitOn, CRect(956, S + 26, 1116, S + 62), "LIMIT", 14.0, col::cyan);
    b.toggle(kBypass, CRect(1300, S + 22, 1540, S + 66), "MASTER BYPASS", 14.0, col::cyan);

    // ================= meter row
    const double R = S + 80, B = Y1 - 74;
    b.panel(CRect(120, R, 440, B), "INPUT LEVEL", col::cyan, 15.0);
    {
        MeterStyle m;
        m.horizontal = true;
        m.dbMin = -60.0;
        m.dbMax = 0.0;
        m.segments = 24;
        m.holdSlot = kTInHold;
        b.meter(kTIn, CRect(140, R + 50, 420, R + 82), m);
        b.meterScale(CRect(140, R + 50, 420, R + 82), m, {-60, -45, -30, -20, -10, 0}, true, 10.0);
    }
    b.action(1, CRect(230, R + 120, 330, R + 152), "RESET", 12.0, col::cyan);

    auto grBlock = [&](double l, double r, const char* title, int slot, CColor c, double size) {
        b.panel(CRect(l, R, r, B), title, c, 15.0);
        b.readout(CRect(l + 40, R + 44, r - 40, R + 80), [slot](UiContext& u) { return dbText(-u.tele(slot), "%.1f dB"); }, size, c, true);
        MeterStyle m;
        m.horizontal = true;
        m.reduction = true;
        m.dbMin = 0.0;
        m.dbMax = 24.0;
        m.segments = 20;
        b.meter(slot, CRect(l + 24, R + 98, r - 24, R + 124), m);
    };
    grBlock(452, 720, "GATE REDUCTION", kTGate, col::cyan, 16.0);
    grBlock(732, 1000, "TOTAL GAIN REDUCTION", kTTotal, col::amber, 20.0);
    grBlock(1012, 1238, "COMP REDUCTION", kTComp, col::amber, 16.0);

    b.panel(CRect(1250, R, 1558, B), "OUTPUT PEAK (STEREO)", col::cyan, 14.0);
    for (int c = 0; c < 2; ++c) {
        const double y = R + 44 + c * 40;
        b.label(CRect(1262, y, 1282, y + 26), c == 0 ? "L" : "R", 13.0, col::label);
        MeterStyle m;
        m.horizontal = true;
        m.dbMin = -60.0;
        m.dbMax = 0.0;
        m.segments = 20;
        m.holdSlot = c == 0 ? kTOutHoldL : kTOutHoldR;
        b.meter(c == 0 ? kTOutL : kTOutR, CRect(1286, y + 2, 1462, y + 24), m);
        const int hs = c == 0 ? kTOutHoldL : kTOutHoldR;
        b.readout(CRect(1466, y, 1550, y + 26), [hs](UiContext& u) { return dbText(std::max(-99.0f, u.tele(hs)), "%.1f dB"); }, 12.0, col::cyan, false);
    }
    b.action(2, CRect(1354, R + 130, 1454, R + 162), "RESET", 12.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::voicepress

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM VoicePress";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x56505253, 0x2C9E714B, 0x00000001}, c[4] = {0x48454D52, 0x56505253, 0x2C9E714B, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::voicepress::params();
        i.presets = hem::voicepress::presets();
        i.makeEngine = [] { return std::make_unique<hem::voicepress::VoicePressEngine>(); };
        i.buildUi = &hem::voicepress::buildUi;
        i.help = {
            "VOICEPRESS  -  three faders for a finished vocal: GATE, then COMPRESSION, then an OUTPUT CEILING.",
            "Starts neutral: GATE at the bottom (OFF), COMPRESSION 0 (off), CEILING -1 dB (only stops overs).",
            "GATE: raise until breaths and room noise between lines go quiet, but every word still comes through.",
            "COMPRESSION: pull down to even the vocal out. -8 is gentle, -12 to -18 is a typical lead, -24 is heavy.",
            "OUTPUT CEILING: the loudest any peak can be. -1 dB is safe for streaming.",
            "COMP + CEILING LINK: brings the pressed vocal back up so its loudest peaks sit on the ceiling.",
            "SIGNAL PATH: click GATE / COMPRESS / LIMIT to switch a stage in or out.",
            "Meters: INPUT LEVEL, how much each stage takes off, TOTAL, and the OUTPUT PEAK (RESET clears the holds).",
        };
        using namespace hem::voicepress;
        i.testSetup = {{kGate, -30.0}, {kComp, -8.0}, {kCeiling, -10.0}};
        // the generic test signal never drops into a pause (a steady 110 Hz tone under everything), so the gate stays
        // open whatever its setting: GATE and GATE IN are proven on phrases with pauses (voicepress_gate,
        // voicepress_signal_path, voicepress_meters)
        i.testSkip = {kGate, kGateOn};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM VoicePress", 0x48454D52, 0x56505253, 0x2C9E714B, 0x00000001, 0x48454D52, 0x56505253, 0x2C9E714B, 0x00000002, "Fx|Dynamics")
