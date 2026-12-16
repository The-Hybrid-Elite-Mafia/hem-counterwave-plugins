// HEM S.I.P.A - plugin definition: ids, faceplate (Plate Vault "S.I.P.A - STEREO IMAGE & PHASE ARCHITECT"), help.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "SipaEngine.h"
#include "StereoUi.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::sipa {
namespace {

void meterPair(UiBuilder& b, double x0, double x1, double top, double bot, int slotL, const char* title) {
    b.panel(CRect(x0, top, x1, bot), title, col::cyan, 14.0);
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 6;
    ms.segments = 24;
    const double cx = (x0 + x1) / 2, mt = top + 40, mb = bot - 40;
    b.meter(slotL, CRect(cx - 30, mt, cx - 4, mb), ms);
    b.meter(slotL + 1, CRect(cx + 4, mt, cx + 30, mb), ms);
    b.readout(CRect(x0 + 6, bot - 34, x1 - 6, bot - 10), [slotL](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "%.1f  %.1f", std::max(-99.0, static_cast<double>(u.tele(slotL))), std::max(-99.0, static_cast<double>(u.tele(slotL + 1))));
        return std::string(s);
    }, 11.0, col::cyan, false);
}

void knob(UiBuilder& b, int p, double cx, double cy, double d, const char* lab, CColor c, bool bip, const char* lo, const char* hi, double origin = -1.0) {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    k.origin = origin;
    b.knob(p, cx, cy, d, lab, k, true, lo, hi);
}

void buildUi(UiBuilder& b) {
    b.height(1300);
    const double Y1 = b.y1();
    b.title("S.I.P.A", "STEREO IMAGE & PHASE ARCHITECT", "WIDEN  -  ALIGN  -  CLARITY  -  DIMENSION");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row A: screens
    const double aT = 298, aB = 600;
    meterPair(b, 120, 220, aT, aB, kTInPkL, "INPUT");
    meterPair(b, 1458, 1558, aT, aB, kTOutPkL, "OUTPUT");

    b.panel(CRect(230, aT, 530, aB), "STEREO FIELD", col::cyan, 14.0);
    // three views: VECTOR / POLAR goniometers and the correlation history
    b.live(CRect(244, aT + 34, 516, aB - 50), [](CDrawContext* c, const CRect& r, UiContext& u) {
        const int v = static_cast<int>(std::lround(u.plain(kFieldView)));
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        const double cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2, rad = std::min(r.getWidth(), r.getHeight()) * 0.44;
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        c->drawLine(CPoint(cx - rad, cy), CPoint(cx + rad, cy));
        c->drawLine(CPoint(cx, cy - rad), CPoint(cx, cy + rad));
        if (v != kVector) c->drawEllipse(CRect(cx - rad, cy - rad, cx + rad, cy + rad), kDrawStroked);
        double pk = 1e-6;
        for (int k = 0; k < kGonN; ++k) pk = std::max(pk, static_cast<double>(std::max(std::fabs(u.tele(kTGonL + k)), std::fabs(u.tele(kTGonR + k)))));
        const double g = std::min(8.0, 0.7071 / pk) * rad;
        c->setFillColor(col::alpha(col::cyan, 210));
        for (int k = 0; k < kGonN; ++k) {
            const double l = u.tele(kTGonL + k), rv = u.tele(kTGonR + k);
            double x = (rv - l) * 0.7071 * g, y = -(l + rv) * 0.7071 * g;
            if (v == kCorrView) { // each dot's own agreement: x = L, y = R scatter (diagonal = mono)
                x = rv * g * 0.7071;
                y = -l * g * 0.7071;
            } else if (v == kPolar) {
                const double a = std::atan2(x, -y), m = std::hypot(x, y);
                x = m * std::sin(a * 0.5);
                y = -m * std::fabs(std::cos(a * 0.5));
            }
            c->drawRect(CRect(cx + x - 1, cy + y - 1, cx + x + 1, cy + y + 1), kDrawFilled);
        }
        plainText(c, CRect(cx - 8, r.top + 2, cx + 8, r.top + 16), "M", 10.0, col::dim, kCenterText, false);
        plainText(c, CRect(r.left + 4, cy - 8, r.left + 16, cy + 8), "L", 10.0, col::dim, kCenterText, false);
        plainText(c, CRect(r.right - 16, cy - 8, r.right - 4, cy + 8), "R", 10.0, col::dim, kCenterText, false);
    }, [](UiContext& u) {
        double k = u.norm(kFieldView) * 1000.0;
        for (int i = 0; i < kGonN; i += 5) k += u.tele(kTGonL + i) * (i + 1) + u.tele(kTGonR + i) * (i + 2);
        return k;
    });
    b.selector(kFieldView, CRect(244, aB - 42, 516, aB - 14), 3, 4.0, 11.0, col::amber);

    b.panel(CRect(540, aT, 840, aB), "PHASE SCOPE", col::amber, 14.0);
    b.live(CRect(554, aT + 34, 826, aB - 76), [](CDrawContext* c, const CRect& r, UiContext& u) {
        const int v = static_cast<int>(std::lround(u.plain(kScopeView)));
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        const double mid = (r.top + r.bottom) / 2, h = r.getHeight() * 0.42;
        double pk = 1e-6;
        for (int k = 0; k < kGonN; ++k) pk = std::max(pk, static_cast<double>(std::max(std::fabs(u.tele(kTGonL + k)), std::fabs(u.tele(kTGonR + k)))));
        const double g = std::min(8.0, 1.0 / pk) * h;
        const auto wave = [&](int slot, const CColor& colr) {
            auto path = owned(c->createGraphicsPath());
            if (!path) return;
            for (int k = 0; k < kGonN; ++k) {
                const CPoint p(r.left + 6 + (r.getWidth() - 12) * k / (static_cast<double>(kGonN) - 1.0), mid - static_cast<double>(u.tele(slot + k)) * g);
                if (k == 0) path->beginSubpath(p);
                else path->addLine(p);
            }
            c->setFrameColor(colr);
            c->setLineWidth(1.6);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        };
        if (v != kRight) wave(kTGonL, col::amber);
        if (v != kLeft) wave(kTGonR, col::cyan);
    }, [](UiContext& u) {
        double k = u.norm(kScopeView) * 1000.0;
        for (int i = 0; i < kGonN; i += 5) k += u.tele(kTGonL + i) * (i + 1) + u.tele(kTGonR + i) * (i + 2);
        return k;
    });
    b.readout(CRect(580, aB - 72, 800, aB - 48), [](UiContext& u) {
        char s[40];
        std::snprintf(s, sizeof s, "PHASE:  %.1f deg", static_cast<double>(u.tele(kTPhaseDeg)));
        return std::string(s);
    }, 12.0, col::amber, false);
    b.selector(kScopeView, CRect(554, aB - 42, 826, aB - 14), 3, 4.0, 11.0, col::amber);

    b.panel(CRect(850, aT, 1150, aB), "STEREO WIDTH", col::cyan, 14.0);
    b.live(CRect(864, aT + 34, 1136, aB - 76), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        const double cx = (r.left + r.right) / 2, cy = r.bottom - 12, rad = std::min(r.getWidth() * 0.46, r.getHeight() - 24);
        const double wnow = std::clamp(static_cast<double>(u.tele(kTWidthNow)), 0.0, 200.0);
        const double half = std::numbers::pi * 0.5 * wnow / 200.0; // 200 % = a full half circle
        auto path = owned(c->createGraphicsPath());
        if (path) {
            path->beginSubpath(CPoint(cx, cy));
            for (int k = 0; k <= 40; ++k) {
                const double a = -half + 2.0 * half * k / 40.0;
                path->addLine(CPoint(cx + rad * std::sin(a), cy - rad * std::cos(a)));
            }
            path->closeSubpath();
            c->setFillColor(col::alpha(col::cyan, 60));
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
            c->setFrameColor(col::amber);
            c->setLineWidth(2.0);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        }
        c->setFrameColor(col::cyan);
        c->drawLine(CPoint(cx, cy), CPoint(cx, cy - rad));
        char s[32];
        std::snprintf(s, sizeof s, "WIDTH: %.0f %%", wnow);
        plainText(c, CRect(r.left, r.top + 4, r.right, r.top + 22), s, 12.0, col::cyan, kCenterText, false);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTWidthNow)); });
    const char* wn[4] = {"NARROW", "NORMAL", "WIDE", "MAX"};
    const double wv[4] = {50.0, 100.0, 150.0, 200.0};
    for (int k = 0; k < 4; ++k) {
        const CRect rr(864 + k * 69, aB - 42, 864 + k * 69 + 65, aB - 14);
        b.select(kWidth, wv[k], rr, wn[k], 11.0, col::amber);
    }
    b.readout(CRect(880, aB - 72, 1120, aB - 48), [](UiContext& u) {
        char s[48];
        std::snprintf(s, sizeof s, "MID %.1f  /  SIDE %.1f dB", std::max(-99.0, static_cast<double>(u.tele(kTMidDb))),
                      std::max(-99.0, static_cast<double>(u.tele(kTSideDb))));
        return std::string(s);
    }, 11.5, col::label, false);

    b.panel(CRect(1160, aT, 1448, aB), "CORRELATION", col::amber, 14.0);
    hem::stereo::ui::correlationBar(b, CRect(1172, aT + 40, 1436, aT + 110), kTCorr);
    b.readout(CRect(1192, aT + 124, 1416, aT + 156), [](UiContext& u) {
        char s[40];
        std::snprintf(s, sizeof s, "CORRELATION: %+.2f", static_cast<double>(u.tele(kTCorr)));
        return std::string(s);
    }, 13.0, col::cyan);
    b.toggle(kMonoCheck, CRect(1192, aB - 70, 1416, aB - 30), "MONO CHECK", 14.0, col::cyan);

    // ================= row B: main knobs | PHASE CONTROL | STEREO MODES
    const double bT = 612, bB = 850, kcy = bT + 104;
    b.panel(CRect(120, bT, 860, bB), "", col::cyan);
    const double sp = 740.0 / 6.0;
    knob(b, kWidth, 120 + sp * 0.5, kcy, 72, "WIDTH", col::cyan, false, "0", "200", 0.5);
    knob(b, kPanLaw, 120 + sp * 1.5, kcy, 72, "PAN LAW", col::cyan, true, "-6", "+6");
    knob(b, kCenterFocus, 120 + sp * 2.5, kcy, 72, "CENTER FOCUS", col::cyan, false, "0", "100");
    knob(b, kDepth, 120 + sp * 3.5, kcy, 72, "DEPTH", col::cyan, false, "0", "100");
    knob(b, kMonoBass, 120 + sp * 4.5, kcy, 72, "MONO BASS", col::amber, false, "OFF", "300");
    knob(b, kOutput, 120 + sp * 5.5, kcy, 72, "OUTPUT", col::amber, false, "-24", "+24", 0.5);

    b.panel(CRect(872, bT, 1200, bB), "PHASE CONTROL", col::amber, 14.0);
    b.selector(kPhaseMode, CRect(890, bT + 40, 1020, bB - 18), 1, 6.0, 12.0, col::amber);
    knob(b, kPhaseRotate, 1110, kcy + 4, 72, "PHASE ROTATE", col::amber, true, "-180", "+180");

    b.panel(CRect(1212, bT, 1558, bB), "STEREO MODES", col::cyan, 14.0);
    b.selector(kStereoMode, CRect(1230, bT + 40, 1366, bB - 18), 1, 6.0, 12.0, col::cyan);
    knob(b, kMsBalance, 1462, kcy + 4, 72, "MID / SIDE BALANCE", col::cyan, true, "-100", "+100");

    // ================= row C
    const double cT = 862, cB = Y1 - 74, ccy = cT + 100;
    b.panel(CRect(120, cT, 440, cB), "", col::cyan);
    knob(b, kHarmonicWidth, 200, ccy, 66, "HARMONIC WIDTH", col::cyan, false, "0", "100");
    knob(b, kAir, 360, ccy, 66, "AIR ENHANCE", col::cyan, false, "0", "100");
    b.panel(CRect(452, cT, 772, cB), "FILTER SIDE", col::amber, 14.0);
    knob(b, kHpfSide, 532, ccy + 6, 60, "HPF SIDE", col::amber, false, "OFF", "1K");
    knob(b, kLpfSide, 692, ccy + 6, 60, "LPF SIDE", col::amber, false, "1K", "OFF");
    b.panel(CRect(784, cT, 1004, cB), "", col::amber);
    b.label(CRect(796, cT + 30, 992, cT + 56), "HYBRID ELITE MAFIA", 15.0, col::amber, kCenterText, true);
    b.label(CRect(796, cT + 58, 992, cT + 78), "STUDIO PLUGINS", 12.0, col::label);
    b.toggle(kBypass, CRect(824, cB - 70, 964, cB - 26), "BYPASS", 15.0, col::amber);
    b.panel(CRect(1016, cT, 1336, cB), "", col::cyan);
    knob(b, kDynWidth, 1096, ccy, 66, "DYNAMIC WIDTH", col::cyan, false, "0", "100");
    knob(b, kOutTrim, 1256, ccy, 66, "OUTPUT TRIM", col::amber, false, "-24", "+24", 0.5);
    meterPair(b, 1348, 1558, cT, cB, kTOutPkL, "OUTPUT METER");

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::sipa

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM S.I.P.A";
        i.category = "Fx|Spatial";
        const uint32_t p[4] = {0x48454D52, 0x53495041, 0x2B95D7E1, 0x00000001}, c[4] = {0x48454D52, 0x53495041, 0x2B95D7E1, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::sipa::params();
        i.presets = hem::sipa::presets();
        i.makeEngine = [] { return std::make_unique<hem::sipa::SipaEngine>(); };
        i.buildUi = &hem::sipa::buildUi;
        i.help = {
            "S.I.P.A  -  Stereo Image & Phase Architect: makes a mix bigger, cleaner, wider and more real, mono-safe.",
            "Everything starts neutral (WIDTH 100 % = the stereo as it is).",
            "WIDTH: 0 = mono .. 200 %. NARROW / NORMAL / WIDE / MAX under the fan jump to 50 / 100 / 150 / 200 %.",
            "PAN LAW: how loud the centre gets as you widen (-3 dB keeps the loudness even, + pushes the centre up).",
            "CENTER FOCUS: keeps the middle (lead vocal, snare, 200 Hz-5 kHz) in the centre while you widen.",
            "DEPTH: a short echo on the sides only: front-to-back space that disappears in mono (no mono damage).",
            "MONO BASS: everything below it sits dead centre (OFF at the bottom). HARMONIC WIDTH: adds sparkle on the",
            "      sides made from the top end (mono-safe). AIR ENHANCE: opens the top (10 kHz shelf).",
            "FILTER SIDE: HPF / LPF on the sides only. DYNAMIC WIDTH: evens the width out (narrow parts open, wide calm).",
            "PHASE CONTROL: NORMAL, INVERT L / R, SWAP L/R. PHASE ROTATE: turns the right channel's phase against the",
            "      left (fixes two mics that fight). STEREO MODES: STEREO, MID / SIDE, SIDE ONLY, MONO + MID / SIDE BALANCE.",
            "Screens: STEREO FIELD (VECTOR / POLAR / CORRELATION), PHASE SCOPE (LEFT / BOTH / RIGHT), width fan,",
            "      CORRELATION (+1 mono, below 0 = parts cancel in mono). MONO CHECK: hear it in mono. No delay added.",
            "Click this page to close it.",
        };
        using namespace hem::sipa;
        // every control audible: some of each effect on, side filters in range, width away from 100 so PAN LAW acts
        i.testSetup = {{kWidth, 130.0}, {kPanLaw, -2.0}, {kCenterFocus, 40.0}, {kDepth, 30.0}, {kMonoBass, 100.0}, {kPhaseRotate, 30.0},
                       {kMsBalance, 10.0}, {kHarmonicWidth, 40.0}, {kAir, 40.0}, {kHpfSide, 60.0}, {kLpfSide, 12000.0}, {kDynWidth, 40.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM S.I.P.A", 0x48454D52, 0x53495041, 0x2B95D7E1, 0x00000001, 0x48454D52, 0x53495041, 0x2B95D7E1, 0x00000002, "Fx|Spatial")
