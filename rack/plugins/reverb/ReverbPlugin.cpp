// HEM Reverb - plugin definition: ids, faceplate and help page (Plate Vault "HEM REVERB").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "ReverbEngine.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::reverb {
namespace {

std::string fmtDb(float v) {
    char s[24];
    if (v < -99.0f) return "-inf";
    std::snprintf(s, sizeof s, "%.1f dB", static_cast<double>(v));
    return s;
}

void ledMeters(UiBuilder& b, const CRect& r, bool out) {
    b.panel(r, out ? "OUT" : "IN", col::cyan, 18.0);
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 6;
    ms.segments = 33;
    ms.holdSlot = out ? kTOutHold : kTInHold;
    const double x0 = r.left + 16;
    const CRect m(x0, r.top + 44, x0 + 16, r.bottom - 46);
    b.meter(out ? kTOutL : kTInL, m, ms);
    b.meter(out ? kTOutR : kTInR, CRect(m.right + 3, m.top, m.right + 19, m.bottom), ms);
    b.meterScale(CRect(m.left, m.top, m.right + 19, m.bottom), ms, {6, 0, -6, -12, -18, -24, -30, -36, -48, -60}, true, 11.5);
    b.readout(CRect(r.left + 6, r.bottom - 38, r.right - 6, r.bottom - 10), [out](UiContext& c) { return fmtDb(c.tele(out ? kTOutHold : kTInHold)); }, 12.0);
}

void vu(UiBuilder& b, int slot, const CRect& r) {
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 3.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    v.title = "VU";
    b.needle(slot, r, v);
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("REVERB", "ALGORITHMIC SPACE DESIGNER", "HALL / PLATE / ROOM / CHAMBER / SPRING  -  FREEZE  -  LOW / HIGH CUT");

    // ================= row T: ALGORITHM display + buttons | FREEZE | BYPASS
    const double tT = 246, tB = 312;
    b.panel(CRect(120, tT, 1558, tB), "", col::cyan);
    {
        UiContext* ctx = &b.ctx;
        auto* prev = new Button(CRect(136, tT + 14, 176, tB - 14), b.ctx, Button::Mode::Local, -1, 0, "<", 18.0, col::cyan);
        prev->onPress = [ctx] { ctx->set(kAlgorithm, std::max(0.0, ctx->norm(kAlgorithm) - 0.25)); };
        auto* next = new Button(CRect(364, tT + 14, 404, tB - 14), b.ctx, Button::Mode::Local, -1, 0, ">", 18.0, col::cyan);
        next->onPress = [ctx] { ctx->set(kAlgorithm, std::min(1.0, ctx->norm(kAlgorithm) + 0.25)); };
        b.add(prev);
        b.add(next);
    }
    b.paint(CRect(182, tT + 12, 358, tB - 12), [](CDrawContext* c, const CRect& r) { recess(c, r, 6.0); });
    b.readout(CRect(186, tT + 14, 354, tB - 14), [](UiContext& c) { return c.info().params[kAlgorithm].format(c.plain(kAlgorithm)); }, 22.0, col::cyan, false);
    const char* al[5] = {"HALL", "PLATE", "ROOM", "CHAMBER", "SPRING"};
    for (int a = 0; a < 5; ++a)
        b.select(kAlgorithm, a, CRect(424 + a * 124, tT + 14, 424 + a * 124 + 116, tB - 14), al[a], 14.0, a == 0 ? col::cyan : col::amber);
    b.toggle(kFreeze, CRect(1100, tT + 14, 1260, tB - 14), "FREEZE", 15.0, col::cyan);
    b.toggle(kBypass, CRect(1280, tT + 14, 1440, tB - 14), "BYPASS", 15.0, col::amber);
    b.readout(CRect(1450, tT + 20, 1550, tB - 20), [](UiContext& c) { return c.plain(kFreeze) > 0.5 ? std::string("HOLD") : std::string(""); }, 13.0, col::cyan, false);

    // ================= row A: IN | VU INPUT | decay picture | VU OUTPUT | OUT
    const double aT = 324, aB = 612;
    ledMeters(b, CRect(120, aT, 216, aB), false);
    b.panel(CRect(228, aT, 528, aB), "VU INPUT", col::cyan, 16.0);
    vu(b, kTVuIn, CRect(238, aT + 40, 518, aT + 208));
    b.panel(CRect(540, aT, 1138, aB), "SPACE", col::amber, 16.0);
    b.live(CRect(556, aT + 36, 1122, aT + 236), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        // time axis: 0 .. max(1.5 x decay, 1 s); level axis 0 .. -60 dB
        const double rt = u.plain(kFreeze) > 0.5 ? 1e9 : u.plain(kDecay), pre = u.plain(kPreDelay) / 1000.0;
        const double span = std::clamp(1.4 * std::min(rt, 10.0) + pre, 0.6, 15.0);
        const double x0 = r.left + 14, x1 = r.right - 14, y0 = r.top + 16, y1 = r.bottom - 22;
        const auto X = [&](double t) { return x0 + (x1 - x0) * std::clamp(t / span, 0.0, 1.0); };
        const auto Y = [&](double db) { return y0 + (y1 - y0) * std::clamp(-db / 60.0, 0.0, 1.0); };
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        for (int g = 1; g < 4; ++g) c->drawLine(CPoint(x0, Y(-20.0 * g)), CPoint(x1, Y(-20.0 * g)));
        // dry hit
        c->setFrameColor(col::label);
        c->setLineWidth(3.0);
        c->drawLine(CPoint(X(0), Y(0)), CPoint(X(0), y1));
        // early reflections
        const double er = u.plain(kEarly) / 100.0, sf = u.plain(kSize) / 2.0;
        if (er > 0.0) {
            c->setFrameColor(col::amber);
            c->setLineWidth(2.0);
            for (int k = 0; k < 8; ++k) {
                const double t = pre + (0.004 + 0.009 * k) * sf;
                c->drawLine(CPoint(X(t), Y(20.0 * std::log10(er * (0.8 - 0.07 * k)))), CPoint(X(t), y1));
            }
        }
        // the tail: -60 dB at pre + RT
        auto* path = c->createGraphicsPath();
        if (path) {
            path->beginSubpath(CPoint(X(pre), y1));
            for (int k = 0; k <= 80; ++k) {
                const double t = pre + span * k / 80.0;
                path->addLine(CPoint(X(t), Y(-6.0 - 60.0 * (t - pre) / rt)));
            }
            path->addLine(CPoint(x1, y1));
            path->closeSubpath();
            c->setFillColor(col::alpha(col::cyan, 50));
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
            c->setFrameColor(col::cyan);
            c->setLineWidth(2.0);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            path->forget();
        }
        char s[96];
        if (u.plain(kFreeze) > 0.5) std::snprintf(s, sizeof s, "FROZEN  -  the tail holds");
        else std::snprintf(s, sizeof s, "pre %.0f ms  -  decay %.2f s to -60 dB", pre * 1000.0, rt);
        plainText(c, CRect(r.left + 10, r.bottom - 20, r.right - 10, r.bottom - 4), s, 12.0, col::dim, kRightText, false);
    }, [](UiContext& u) {
        return u.plain(kDecay) * 1000.0 + u.plain(kPreDelay) * 7.0 + u.plain(kEarly) * 13.0 + u.plain(kSize) * 17.0 + u.plain(kFreeze) * 1e6;
    });
    b.readout(CRect(556, aT + 246, 1122, aT + 276), [](UiContext& c) {
        char s[96];
        std::snprintf(s, sizeof s, "tail level %s   -   VU in %+.1f   VU out %+.1f", fmtDb(c.tele(kTTail)).c_str(), static_cast<double>(c.tele(kTVuIn)),
                      static_cast<double>(c.tele(kTVuOut)));
        return std::string(s);
    }, 13.5, col::amber, true);
    b.panel(CRect(1150, aT, 1450, aB), "VU OUTPUT", col::amber, 16.0);
    vu(b, kTVuOut, CRect(1160, aT + 40, 1440, aT + 208));
    ledMeters(b, CRect(1462, aT, 1558, aB), true);

    // ================= row B: PRE-DELAY SIZE DECAY DAMPING DIFFUSION
    const double bT = 624, bB = 820;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    const double by = 722, bd = 104;
    const double bstep = (1558.0 - 120.0) / 5.0;
    const auto bx = [&](int i) { return 120.0 + bstep * (i + 0.5); };
    KnobStyle cy;
    cy.arc = col::cyan;
    KnobStyle am;
    am.arc = col::amber;
    b.knob(kPreDelay, bx(0), by, bd, "PRE-DELAY", cy, true, "0", "200 ms");
    b.knob(kSize, bx(1), by, bd, "SIZE", am, true, "0.5", "10");
    b.knob(kDecay, bx(2), by, bd, "DECAY", am, true, "0.2 s", "10 s");
    b.knob(kDamping, bx(3), by, bd, "DAMPING", cy, true, "1k", "20k");
    b.knob(kDiffusion, bx(4), by, bd, "DIFFUSION", cy, true, "0", "100%");

    // ================= row C: EARLY MODULATION LOW CUT HIGH CUT WIDTH MIX OUTPUT
    const double cT = 832, cB = 1022;
    b.panel(CRect(120, cT, 1558, cB), "", col::cyan);
    const double ccy = 930, cd = 92;
    const double cstep = (1558.0 - 120.0) / 7.0;
    const auto cx = [&](int i) { return 120.0 + cstep * (i + 0.5); };
    b.knob(kEarly, cx(0), ccy, cd, "EARLY REFL.", am, true, "0", "100%");
    b.knob(kModulation, cx(1), ccy, cd, "MODULATION", cy, true, "0", "2 Hz");
    b.knob(kLowCut, cx(2), ccy, cd, "LOW CUT", cy, true, "OFF", "1k");
    b.knob(kHighCut, cx(3), ccy, cd, "HIGH CUT", cy, true, "4k", "OFF");
    KnobStyle wk;
    wk.arc = col::cyan;
    wk.origin = 0.5;
    b.knob(kWidth, cx(4), ccy, cd, "WIDTH", wk, true, "MONO", "200%");
    b.knob(kMix, cx(5), ccy, cd, "MIX", am, true, "DRY", "WET");
    KnobStyle ok;
    ok.arc = col::amber;
    ok.bipolar = true;
    b.knob(kOutput, cx(6), ccy, cd, "OUTPUT", ok, true, "-24", "+24");

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::reverb

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Reverb";
        i.category = "Fx|Reverb";
        const uint32_t p[4] = {0x48454D52, 0x52565242, 0x0F5D83A6, 0x00000001}, c[4] = {0x48454D52, 0x52565242, 0x0F5D83A6, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::reverb::params();
        i.presets = hem::reverb::presets();
        i.makeEngine = [] { return std::make_unique<hem::reverb::ReverbEngine>(); };
        i.buildUi = &hem::reverb::buildUi;
        i.help = {
            "REVERB  -  rooms, halls, plates, chambers and springs for vocals, banjo, fiddle, slide, harmonica and drums.",
            "ALGORITHM (< > or the buttons): HALL big and smooth, PLATE bright and dense, ROOM short and close,",
            "      CHAMBER in between, SPRING the boingy amp spring (great on slide guitar and harmonica).",
            "MIX: starts at DRY (0) = no reverb. Turn it up: at 50 % the dry is full and the reverb is full.",
            "PRE-DELAY 0-200 ms: a gap before the reverb (keeps vocals clear). SIZE 0.5-10: how big the space is.",
            "DECAY 0.2-10 s: how long the tail rings (to -60 dB). DAMPING: lower = the highs die sooner (darker tail).",
            "DIFFUSION: how smooth / dense the tail is (low = grainy echoes). EARLY REFL.: the first wall bounces.",
            "MODULATION 0-2 Hz: a slow wobble that keeps long tails from ringing metallic (0 = still).",
            "LOW CUT / HIGH CUT: trim the reverb's lows (less mud) and highs (less hiss). OFF at their ends.",
            "WIDTH: MONO .. 200 % stereo spread of the reverb. OUTPUT: final level. FREEZE: holds the tail forever",
            "      (new sound stops going in). BYPASS: compare with the dry sound. The SPACE picture shows the decay.",
            "Click this page to close it.",
        };
        using namespace hem::reverb;
        // the reverb must be heard: MIX up, a little early reflection so EARLY / SIZE move it from either end
        i.testSetup = {{kMix, 50.0}, {kEarly, 40.0}, {kModulation, 0.5}};
        i.testSkip = {};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Reverb", 0x48454D52, 0x52565242, 0x0F5D83A6, 0x00000001, 0x48454D52, 0x52565242, 0x0F5D83A6, 0x00000002, "Fx|Reverb")
