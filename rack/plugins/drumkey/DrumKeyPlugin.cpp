// HEM DrumKey - plugin definition: ids, faceplate (Plate Vault "HEM DRUMKEY"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DrumKeyEngine.h"
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::drumkey {
namespace {

std::string noteName(double hz) {
    if (hz <= 0.0) return "--";
    static const char* n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int m = static_cast<int>(std::lround(69.0 + 12.0 * std::log2(hz / 440.0)));
    return std::string(n[((m % 12) + 12) % 12]) + std::to_string(m / 12 - 1);
}

void ioMeters(UiBuilder& b, double x0, double T, double B, bool out) {
    b.panel(CRect(x0, T, x0 + 440, B), out ? "OUTPUT" : "INPUT", col::cyan, 16.0);
    MeterStyle m;
    m.dbMin = -60.0;
    m.dbMax = 6.0;
    m.segments = 30;
    const CRect l(x0 + 150, T + 40, x0 + 176, B - 56);
    b.meter(out ? kTOutL : kTInL, l, m);
    b.meter(out ? kTOutR : kTInR, CRect(l.right + 6, l.top, l.right + 32, l.bottom), m);
    b.meterScale(CRect(l.left, l.top, l.right + 32, l.bottom), m, {6, 0, -12, -24, -36, -48, -60}, true, 11.5);
    b.readout(CRect(x0 + 110, B - 48, x0 + 270, B - 18), [out](UiContext& u) {
        char s[32];
        const float v = std::max(u.tele(out ? kTOutL : kTInL), u.tele(out ? kTOutR : kTInR));
        std::snprintf(s, sizeof s, v < -99.0f ? "-inf dB" : "%.1f dB", static_cast<double>(v));
        return std::string(s);
    }, 14.0, col::cyan, true);
    b.label(CRect(x0 + 310, T + 40, x0 + 420, T + 58), "PEAK", 12.0, col::label);
    const int slot = out ? kTOutClip : kTInClip;
    b.live(CRect(x0 + 350, T + 62, x0 + 380, T + 92), [slot](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(slot) > 0.5f);
    }, [slot](UiContext& u) { return static_cast<double>(u.tele(slot)); });
    b.action(out ? 2 : 1, CRect(x0 + 320, T + 104, x0 + 410, T + 150), "CLIP RESET", 11.5, CColor(255, 80, 80, 255));
}

void buildUi(UiBuilder& b) {
    b.height(1330);
    const double Y1 = b.y1();
    b.title("HEM DRUMKEY", "PERCUSSION RETUNING", "RETUNE THE BODY  -  KEEP THE ATTACK");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= FORMANT FOCUS screen + MONITOR + FOCUS readout
    const double T = 298, B = 620;
    hem::eqs::ui::GraphConfig g;
    g.dbTop = 24.0;
    g.dbBottom = -60.0;
    g.marks = {24, 12, 0, -12, -24, -36, -48, -60};
    g.title = "FORMANT FOCUS  -  drag the two handles around the drum's tone";
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return f >= u.plain(kFocusLo) && f <= u.plain(kFocusHi) ? 0.0 + u.plain(kTrim) : -60.0; };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v(2);
        v[0].f = u.plain(kFocusLo);
        v[0].fParam = kFocusLo;
        v[0].col = col::amber;
        v[0].label = "";
        v[1].f = u.plain(kFocusHi);
        v[1].fParam = kFocusHi;
        v[1].col = col::amber;
        v[1].label = "";
        for (auto& n : v) n.db = u.plain(kTrim);
        return v;
    };
    g.key = [](UiContext& u) { return u.plain(kFocusLo) * 7.0 + u.plain(kFocusHi) + u.plain(kTrim) * 31.0; };
    b.add(new hem::eqs::ui::EqGraph(CRect(120, T, 1330, B), b.ctx, g));
    b.readout(CRect(880, T + 6, 1320, T + 28), [](UiContext& u) {
        char s[64];
        std::snprintf(s, sizeof s, "RANGE:  %.0f - %.0f Hz", u.plain(kFocusLo), u.plain(kFocusHi));
        return std::string(s);
    }, 13.0, col::label, false);
    b.panel(CRect(1342, T, 1558, B), "", col::cyan, 15.0);
    b.label(CRect(1352, T + 10, 1548, T + 30), "MONITOR", 14.0, col::label);
    b.toggle(kMonitor, CRect(1380, T + 36, 1520, T + 86), "LISTEN", 14.0, col::cyan);
    b.label(CRect(1352, T + 110, 1548, T + 130), "FOCUS", 14.0, col::label);
    b.readout(CRect(1366, T + 136, 1534, T + 196), [](UiContext& u) {
        const double hz = u.tele(kTHz);
        char s[64];
        if (hz <= 0.0) return std::string("--");
        std::snprintf(s, sizeof s, "%.0f Hz  %s", hz, noteName(hz).c_str());
        return std::string(s);
    }, 17.0, col::amber, true);
    b.label(CRect(1352, T + 206, 1450, T + 224), "low", 11.0, col::dim, kLeftText);
    b.valueBox(kFocusLo, CRect(1356, T + 226, 1450, T + 254), 12.0, col::amber);
    b.label(CRect(1456, T + 206, 1548, T + 224), "high", 11.0, col::dim, kLeftText);
    b.valueBox(kFocusHi, CRect(1456, T + 226, 1548, T + 254), 12.0, col::amber);

    // ================= THRESHOLD | DETECTION | FORMANT SHIFT | SPEED | PROCESSED TRIM | FULL OUTPUT
    const double T2 = 632, B2 = 960, cy = T2 + 150;
    KnobStyle kc;
    kc.arc = col::cyan;
    b.panel(CRect(120, T2, 370, B2), "THRESHOLD", col::cyan, 17.0);
    b.knob(kThreshold, 245, cy, 120, "", kc, true, "-70", "0 dBFS");
    b.panel(CRect(382, T2, 530, B2), "DETECTION", col::cyan, 15.0);
    b.live(CRect(410, T2 + 44, 450, B2 - 40), [](CDrawContext* c, const CRect& r, UiContext& u) {
        recess(c, r, 4.0);
        const int n = 16, lit = static_cast<int>(std::lround(u.tele(kTDetect) * n));
        const double h = (r.getHeight() - 8) / n;
        for (int k = 0; k < n; ++k) {
            const CRect s(r.left + 5, r.bottom - 4 - (k + 1) * h + 2, r.right - 5, r.bottom - 4 - k * h);
            c->setFillColor(k < lit ? (k >= 12 ? col::amber : col::cyan) : CColor(30, 36, 44, 255));
            c->drawRect(s, kDrawFilled);
        }
    }, [](UiContext& u) { return std::round(u.tele(kTDetect) * 16.0); });
    b.label(CRect(456, T2 + 44, 528, T2 + 62), "STRONG", 11.0, col::label, kLeftText);
    b.label(CRect(456, B2 - 58, 528, B2 - 40), "WEAK", 11.0, col::label, kLeftText);
    b.panel(CRect(542, T2, 952, B2), "FORMANT SHIFT", col::amber, 18.0);
    {
        KnobStyle k;
        k.arc = col::amber;
        k.bipolar = true;
        b.knob(kShift, 747, cy, 180, "", k, true, "-1200 cents", "+1200 cents");
    }
    b.panel(CRect(964, T2, 1158, B2), "SPEED", col::cyan, 17.0);
    b.knob(kSpeed, 1061, cy, 104, "", kc, true, "15 ms", "50 ms");
    b.panel(CRect(1170, T2, 1364, B2), "PROCESSED TRIM", col::cyan, 14.0);
    {
        KnobStyle k;
        k.arc = col::cyan;
        k.bipolar = true;
        b.knob(kTrim, 1267, cy, 104, "", k, true, "-6 dB", "+6 dB");
    }
    b.panel(CRect(1376, T2, 1558, B2), "FULL OUTPUT", col::cyan, 15.0);
    {
        KnobStyle k;
        k.arc = col::cyan;
        k.origin = 24.0 / 36.0;
        b.knob(kOutput, 1467, cy, 100, "", k, true, "-24", "+12");
    }

    // ================= INPUT meters | MODE | OUTPUT meters | MASTER BYPASS
    const double T3 = 972, B3 = Y1 - 74;
    ioMeters(b, 120, T3, B3, false);
    b.panel(CRect(572, T3, 860, B3), "MODE", col::cyan, 16.0);
    b.selector(kMode, CRect(600, T3 + 44, 832, T3 + 136), 1, 10.0, 14.0, col::cyan);
    b.readout(CRect(584, B3 - 40, 848, B3 - 14), [](UiContext& u) {
        return std::string(std::lround(u.plain(kMode)) == kLowLatency ? "about 5 ms delay" : "about 21 ms delay (cleanest)");
    }, 11.5, col::dim, false);
    ioMeters(b, 872, T3, B3, true);
    b.panel(CRect(1324, T3, 1558, B3), "MASTER BYPASS", col::cyan, 15.0);
    b.toggle(kBypass, CRect(1350, T3 + 60, 1532, T3 + 130), "MASTER BYPASS", 14.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::drumkey

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM DrumKey";
        i.category = "Fx|Pitch Shift";
        const uint32_t p[4] = {0x48454D52, 0x44524B59, 0x2B78C0E4, 0x00000001}, c[4] = {0x48454D52, 0x44524B59, 0x2B78C0E4, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::drumkey::params();
        i.presets = hem::drumkey::presets();
        i.makeEngine = [] { return std::make_unique<hem::drumkey::DrumKeyEngine>(); };
        i.buildUi = &hem::drumkey::buildUi;
        i.help = {
            "DRUMKEY  -  retunes the tone of drums (kick, snare body, toms, 808s) while the attack stays as it was.",
            "Starts neutral: FORMANT SHIFT 0 = no change.",
            "1. Press MONITOR (LISTEN) and drag the two amber handles until you hear just the drum's tone (the 'boom').",
            "   FOCUS shows the pitch it finds there, with the note name.",
            "2. Turn FORMANT SHIFT: +100 cents = up a semitone, +1200 = up an octave, -200 = down a whole tone.",
            "3. THRESHOLD: lower it until DETECTION lights on every hit. SPEED: how fast the retune fades in and out.",
            "PROCESSED TRIM: the retuned band's level. FULL OUTPUT: the whole output.",
            "MODE: QUALITY (cleanest, 21 ms delay) or LOW LATENCY (5 ms, for playing live). The DAW lines the delay up.",
            "Meters: input and output; the PEAK lamps light over 0 dBFS, CLIP RESET clears them. MASTER BYPASS = untouched.",
        };
        using namespace hem::drumkey;
        i.testSetup = {{kShift, 300.0}, {kThreshold, -50.0}};
        // SPEED only shapes the fade at each hit's start / end: drumkey_speed_and_gate
        i.testSkip = {kSpeed};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM DrumKey", 0x48454D52, 0x44524B59, 0x2B78C0E4, 0x00000001, 0x48454D52, 0x44524B59, 0x2B78C0E4, 0x00000002, "Fx|Pitch Shift")
