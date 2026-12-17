// HEM HitContour - plugin definition: ids, faceplate (Plate Vault "HEM HITCONTOUR"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HitContourEngine.h"
#include "RackFactory.h"
#include "RackUi.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::hitcontour {
namespace {

void screen(UiBuilder& b, const CRect& rect) {
    b.live(rect, [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        CRect p = r;
        p.inset(12, 12);
        p.bottom -= 18; // time scale
        const double dbMin = -60.0;
        const auto yOf = [&](double db) { return p.bottom - (std::clamp(db, dbMin, 0.0) - dbMin) / -dbMin * p.getHeight(); };
        // grid
        c->setLineWidth(1.0);
        for (double db : {-48.0, -36.0, -24.0, -12.0, 0.0}) {
            c->setFrameColor(CColor(40, 46, 58, 255));
            c->drawLine(CPoint(p.left, yOf(db)), CPoint(p.right, yOf(db)));
            char s[8];
            std::snprintf(s, sizeof s, "%.0f", db);
            plainText(c, CRect(p.left + 2, yOf(db) - 12, p.left + 40, yOf(db)), s, 9.0, col::dim, kLeftText, false);
        }
        const double colW = p.getWidth() / (static_cast<double>(kHistN) - 1.0);
        // input (filled, dim) and output (cyan line)
        const auto trace = [&](int base, CColor fill, CColor line) {
            auto path = owned(c->createGraphicsPath());
            if (!path) return;
            path->beginSubpath(CPoint(p.left, p.bottom));
            for (int k = 0; k < kHistN; ++k) path->addLine(CPoint(p.left + k * colW, yOf(u.tele(base + k))));
            path->addLine(CPoint(p.right, p.bottom));
            path->closeSubpath();
            if (fill.alpha) {
                c->setFillColor(fill);
                c->drawGraphicsPath(path, CDrawContext::kPathFilled);
            }
            auto l = owned(c->createGraphicsPath());
            if (!l) return;
            for (int k = 0; k < kHistN; ++k) {
                const CPoint pt(p.left + k * colW, yOf(u.tele(base + k)));
                if (k == 0) l->beginSubpath(pt);
                else l->addLine(pt);
            }
            c->setFrameColor(line);
            c->setLineWidth(1.6);
            c->drawGraphicsPath(l, CDrawContext::kPathStroked);
        };
        trace(kTHistIn, CColor(120, 130, 150, 60), CColor(140, 150, 170, 160));
        trace(kTHistOut, CColor(0, 240, 255, 40), col::cyan);
        // sensitivity lines (attack = amber dashes, sustain = cyan dashes)
        const auto sensLine = [&](double db, CColor cc) {
            c->setFrameColor(cc);
            c->setLineWidth(1.0);
            for (double x = p.left; x < p.right; x += 14) c->drawLine(CPoint(x, yOf(db)), CPoint(std::min(x + 7, p.right), yOf(db)));
        };
        sensLine(gateDb(u.plain(kAtkSens)), col::amber);
        sensLine(gateDb(u.plain(kSusSens)), CColor(0, 240, 255, 150));
        // gain change curve (amber), centred, +-18 dB over the screen's middle half
        const double mid = (p.top + p.bottom) / 2;
        auto gpath = owned(c->createGraphicsPath());
        if (gpath) {
            for (int k = 0; k < kHistN; ++k) {
                const double v = std::clamp(static_cast<double>(u.tele(kTHistGain + k)), -kMaxDb, kMaxDb);
                const CPoint pt(p.left + k * colW, mid - v / kMaxDb * p.getHeight() * 0.25);
                if (k == 0) gpath->beginSubpath(pt);
                else gpath->addLine(pt);
            }
            c->setFrameColor(col::amber);
            c->setLineWidth(2.2);
            c->drawGraphicsPath(gpath, CDrawContext::kPathStroked);
        }
        // time scale: 5 ms per column -> 1.6 s across
        const double total = static_cast<double>(kHistN) * 5.0;
        for (int k = 0; k <= 8; ++k) {
            const double x = p.left + p.getWidth() * k / 8.0;
            char s[16];
            std::snprintf(s, sizeof s, "-%.0f ms", total * (8 - k) / 8.0);
            plainText(c, CRect(x - 40, p.bottom + 2, x + 40, p.bottom + 16), k == 8 ? "now" : s, 9.0, col::dim, kCenterText, false);
        }
        // legend
        plainText(c, CRect(p.right - 380, p.top, p.right, p.top + 14), "INPUT   OUTPUT   GAIN CHANGE   - - SENSITIVITY", 10.0, col::label, kRightText,
                  false);
    }, [](UiContext& u) {
        double k = u.plain(kAtkSens) * 7.0 + u.plain(kSusSens) * 13.0;
        for (int i = 0; i < kHistN; i += 5) k += u.tele(kTHistOut + i) * (i + 1) + u.tele(kTHistGain + i) * 3.0;
        return k;
    });
}

void buildUi(UiBuilder& b) {
    b.height(1330);
    const double Y1 = b.y1();
    b.title("HEM HITCONTOUR", "TRANSIENT DESIGNER", "ATTACK  -  SUSTAIN  -  GUARD");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kab = ka, kcb = kc;
    kab.bipolar = true;
    kcb.bipolar = true;
    const double T = 298, B = Y1 - 74;

    // ================= screen + guard meter
    b.panel(CRect(120, T, 1350, T + 360), "CONTOUR SCREEN", col::cyan, 16.0);
    screen(b, CRect(136, T + 36, 1334, T + 346));
    b.panel(CRect(1362, T, 1558, T + 360), "GUARD METER", col::amber, 14.0);
    {
        MeterStyle m;
        m.dbMin = -48.0;
        m.dbMax = 3.0;
        b.meter(kTOutDb, CRect(1392, T + 50, 1420, T + 330), m);
        MeterStyle r;
        r.dbMin = 0.0;
        r.dbMax = 12.0;
        r.reduction = true;
        b.meter(kTGuardRed, CRect(1500, T + 50, 1528, T + 330), r);
        b.meterScale(CRect(1392, T + 50, 1420, T + 330), m, {0, -6, -12, -24, -36, -48}, true, 10.0);
        b.label(CRect(1370, T + 332, 1440, T + 350), "OUT", 10.0, col::label);
        b.label(CRect(1470, T + 332, 1558, T + 350), "GR", 10.0, col::label);
    }

    // ================= ATTACK / SUSTAIN
    const double R = T + 372;
    const auto section = [&](double x0, double x1, const char* name, CColor cc, int amt, int sens, int shape, int dur, const KnobStyle& kb,
                             const KnobStyle& k, const char* dMin, const char* dMax) {
        b.panel(CRect(x0, R, x1, B), name, cc, 18.0);
        const double cx = (x0 + x1) / 2;
        b.knob(amt, cx - 150, R + 170, 170, "AMOUNT", kb, true, "-100", "+100");
        b.knob(sens, cx + 140, R + 120, 90, "SENSITIVITY", k, true, "0", "100");
        b.knob(dur, cx + 140, R + 290, 90, "DURATION", k, true, dMin, dMax);
        b.label(CRect(x0 + 20, R + 330, x1 - 20, R + 348), "SHAPE", 12.0, col::label);
        b.selector(shape, CRect(x0 + 30, R + 352, x1 - 30, R + 390), 3, 6.0, 12.0, cc);
    };
    section(120, 640, "ATTACK", col::amber, kAtkAmount, kAtkSens, kAtkShape, kAtkDuration, kab, ka, "0.5", "500");
    section(652, 1172, "SUSTAIN", col::cyan, kSusAmount, kSusSens, kSusShape, kSusDuration, kcb, kc, "30", "1000");

    // ================= OUTPUT
    b.panel(CRect(1184, R, 1558, B), "OUTPUT", col::cyan, 18.0);
    b.knob(kMix, 1280, R + 110, 96, "MIX", kc, true, "0", "100");
    b.knob(kOutput, 1462, R + 110, 96, "OUTPUT", kcb, true, "-24", "+24");
    b.label(CRect(1200, R + 200, 1542, R + 218), "GUARD", 12.0, col::label);
    b.selector(kGuard, CRect(1204, R + 222, 1538, R + 258), 3, 6.0, 12.0, col::amber);
    b.label(CRect(1200, R + 272, 1360, R + 290), "OVER", 11.0, col::label);
    b.readout(CRect(1200, R + 292, 1360, R + 320), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%d", static_cast<int>(u.tele(kTOvers)));
        return std::string(s);
    }, 15.0, CColor(255, 90, 90, 255), true);
    b.label(CRect(1382, R + 272, 1542, R + 290), "REDUCTION", 11.0, col::label);
    b.readout(CRect(1382, R + 292, 1542, R + 320), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTMaxRed)));
        return std::string(s);
    }, 15.0, col::amber, true);
    b.action(1, CRect(1310, R + 330, 1430, R + 362), "RESET", 12.0, CColor(255, 90, 90, 255));
    b.toggle(kBypass, CRect(1210, B - 54, 1532, B - 14), "MASTER BYPASS", 13.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::hitcontour

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM HitContour";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x48434E54, 0x2E94B07A, 0x00000001}, c[4] = {0x48454D52, 0x48434E54, 0x2E94B07A, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::hitcontour::params();
        i.presets = hem::hitcontour::presets();
        i.makeEngine = [] { return std::make_unique<hem::hitcontour::HitContourEngine>(); };
        i.buildUi = &hem::hitcontour::buildUi;
        i.help = {
            "HITCONTOUR  -  a transient designer: make the start of each hit punchier or softer, and the tail longer or shorter.",
            "Starts neutral: both AMOUNTs at 0 = nothing changes.",
            "ATTACK AMOUNT: + = more punch / snap, - = softer hits. SUSTAIN AMOUNT: + = longer tails / more room, - = tighter.",
            "SENSITIVITY: how quiet a hit can be and still get shaped (the dashed lines on the screen show the level).",
            "SHAPE: ATTACK NEEDLE = thin spike, NAIL = normal, BLUNT = wide. SUSTAIN LINEAR, NONLINEAR (only the deep tail), SOFT.",
            "DURATION: how long the attack (0.5-500 ms) or sustain (30-1000 ms) region lasts.",
            "MIX blends with the untouched sound. OUTPUT sets the level.",
            "GUARD keeps the output safe: CLIP = soft clip at 0 dBFS, LIMIT = clean limiter at -0.3 dBFS, OFF = nothing.",
            "OVER counts the times the level went over 0 dBFS; REDUCTION = the guard's biggest grab (RESET clears).",
            "Screen: grey = input, cyan = output, amber line = the gain change, over the last 1.6 seconds.",
        };
        using namespace hem::hitcontour;
        i.testSetup = {{kAtkAmount, 50.0}, {kSusAmount, 40.0}, {kOutput, -2.0}, {kGuard, kGuardLimit}, {kMix, 80.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM HitContour", 0x48454D52, 0x48434E54, 0x2E94B07A, 0x00000001, 0x48454D52, 0x48434E54, 0x2E94B07A, 0x00000002, "Fx|Dynamics")
