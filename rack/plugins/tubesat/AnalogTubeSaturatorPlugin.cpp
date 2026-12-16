// HEM Analog Tube Saturator - plugin definition: ids, faceplate and help page (Plate Vault "HEM ANALOG TUBE SATURATOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "TubeSaturatorEngine.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::tubesat {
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

// a glass tube: envelope, plate, and a filament / glow that follows a telemetry slot
void tube(UiBuilder& b, const CRect& r, int slot, const std::string& caption) {
    b.live(r, [slot, caption](CDrawContext* c, const CRect& q, UiContext& u) {
        const double v = std::clamp(static_cast<double>(u.tele(slot)), 0.0, 1.0) * (u.plain(kPower) > 0.5 ? 1.0 : 0.0);
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect env(q.left + q.getWidth() * 0.18, q.top + 4, q.right - q.getWidth() * 0.18, q.bottom - 30);
        recess(c, CRect(env.left - 10, env.bottom - 8, env.right + 10, env.bottom + 6), 4.0);    // socket
        // glow behind the glass
        const CPoint ce(env.getCenter().x, env.top + env.getHeight() * 0.58);
        for (int i = 7; i >= 1; --i) {
            const double rr = env.getWidth() * (0.18 + 0.09 * i);
            c->setFillColor(CColor(255, 120, 30, static_cast<uint8_t>(std::clamp((10.0 + 200.0 * v) * (8 - i) / 7.0 * (0.15 + 0.85 * v), 0.0, 255.0))));
            c->drawEllipse(CRect(ce.x - rr, ce.y - rr * 1.3, ce.x + rr, ce.y + rr * 1.3), kDrawFilled);
        }
        // glass envelope with a rounded top
        auto* path = c->createGraphicsPath();
        if (path) {
            const double w = env.getWidth();
            path->addRoundRect(env, w * 0.48);
            c->setFillColor(CColor(160, 190, 210, 28));
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
            c->setFrameColor(CColor(190, 215, 230, 120));
            c->setLineWidth(1.6);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            path->forget();
        }
        // plate (grey box) and the glowing filament
        const CRect plate(ce.x - env.getWidth() * 0.22, ce.y - env.getHeight() * 0.24, ce.x + env.getWidth() * 0.22, ce.y + env.getHeight() * 0.22);
        c->setFillColor(CColor(70, 74, 82, 230));
        c->drawRect(plate, kDrawFilled);
        c->setFrameColor(CColor(255, static_cast<uint8_t>(110 + 120 * v), static_cast<uint8_t>(30 + 110 * v), static_cast<uint8_t>(90 + 165 * v)));
        c->setLineWidth(2.0);
        c->drawLine(CPoint(ce.x, plate.top + 6), CPoint(ce.x, plate.bottom - 6));
        // highlight on the glass
        c->setFrameColor(CColor(255, 255, 255, 60));
        c->setLineWidth(2.0);
        c->drawLine(CPoint(env.left + env.getWidth() * 0.2, env.top + env.getHeight() * 0.25), CPoint(env.left + env.getWidth() * 0.2, env.bottom - env.getHeight() * 0.2));
        plainText(c, CRect(q.left, q.bottom - 24, q.right, q.bottom - 4), caption, 12.0, col::label, kCenterText, true);
    }, [slot](UiContext& u) { return std::round(u.tele(slot) * 60.0) + (u.plain(kPower) > 0.5 ? 1000.0 : 0.0); });
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("ANALOG TUBE SATURATOR", "WARM TUBE HARMONICS", "12AX7 / 12AU7 / ECC83  -  OD / DIST / FUZZ  -  4x OVERSAMPLED");

    // ================= row T: POWER | BYPASS | TUBE TYPE | MODE
    const double tT = 246, tB = 312;
    b.panel(CRect(120, tT, 1558, tB), "", col::cyan);
    b.power(kPower, 160, (tT + tB) / 2, 34, col::amber);
    b.label(CRect(184, tT + 20, 250, tT + 46), "POWER", 13.0, col::label, kLeftText);
    b.toggle(kBypass, CRect(262, tT + 14, 382, tB - 14), "BYPASS", 14.0, col::amber);
    b.label(CRect(420, tT + 20, 540, tT + 46), "TUBE TYPE", 13.0, col::dim, kRightText);
    b.select(kTubeType, k12AX7, CRect(550, tT + 14, 650, tB - 14), "12AX7", 14.0, col::amber);
    b.select(kTubeType, k12AU7, CRect(658, tT + 14, 758, tB - 14), "12AU7", 14.0, col::amber);
    b.select(kTubeType, kECC83, CRect(766, tT + 14, 866, tB - 14), "ECC83", 14.0, col::amber);
    b.label(CRect(1020, tT + 20, 1110, tT + 46), "MODE", 13.0, col::dim, kRightText);
    b.select(kMode, kOd, CRect(1120, tT + 14, 1220, tB - 14), "OD", 14.0, col::cyan);
    b.select(kMode, kDist, CRect(1228, tT + 14, 1328, tB - 14), "DIST", 14.0, col::amber);
    b.select(kMode, kFuzz, CRect(1336, tT + 14, 1436, tB - 14), "FUZZ", 14.0, col::amber);
    b.readout(CRect(1444, tT + 20, 1550, tB - 20), [](UiContext& c) {
        char s[24];
        std::snprintf(s, sizeof s, "+%.0f dB", static_cast<double>(c.tele(kTDriveDb)));
        return std::string(s);
    }, 12.5, col::amber, false);

    // ================= row A: IN | VU L | three tubes | VU R | OUT
    const double aT = 324, aB = 612;
    ledMeters(b, CRect(120, aT, 216, aB), false);
    b.panel(CRect(228, aT, 568, aB), "VU L", col::cyan, 16.0);
    vu(b, kTVuL, CRect(238, aT + 40, 558, aT + 232));
    b.panel(CRect(580, aT, 1098, aB), "TUBES", col::amber, 16.0);
    tube(b, CRect(600, aT + 34, 750, aT + 240), kTGlow1, "V1  INPUT");
    tube(b, CRect(764, aT + 34, 914, aT + 240), kTGlow2, "V2  SATURATION");
    tube(b, CRect(928, aT + 34, 1078, aT + 240), kTGlow3, "V3  OUTPUT");
    b.readout(CRect(600, aT + 246, 1078, aT + 276), [](UiContext& c) {
        if (c.plain(kPower) < 0.5) return std::string("POWER OFF  -  signal passes untouched");
        if (c.plain(kBypass) > 0.5) return std::string("BYPASS  -  listening to the dry signal");
        static const char* tt[3] = {"12AX7", "12AU7", "ECC83"};
        static const char* md[3] = {"OVERDRIVE", "DISTORTION", "FUZZ"};
        char s[96];
        std::snprintf(s, sizeof s, "%s  -  %s  -  drive %.1f  -  saturation %.0f%%", tt[std::clamp(static_cast<int>(std::lround(c.plain(kTubeType))), 0, 2)],
                      md[std::clamp(static_cast<int>(std::lround(c.plain(kMode))), 0, 2)], c.plain(kDrive), c.plain(kSaturation));
        return std::string(s);
    }, 13.5, col::amber, true);
    b.panel(CRect(1110, aT, 1450, aB), "VU R", col::cyan, 16.0);
    vu(b, kTVuR, CRect(1120, aT + 40, 1440, aT + 232));
    ledMeters(b, CRect(1462, aT, 1558, aB), true);

    // ================= row B: INPUT DRIVE SATURATION TONE MIX OUTPUT
    const double bT = 624, bB = 830;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    const double cy = 726, d = 104;
    const double step = (1558.0 - 120.0) / 6.0;
    const auto cx = [&](int i) { return 120.0 + step * (i + 0.5); };
    KnobStyle bi;
    bi.bipolar = true;
    bi.arc = col::cyan;
    KnobStyle am;
    am.arc = col::amber;
    b.knob(kInput, cx(0), cy, d, "INPUT", bi, true, "-24", "+24");
    b.knob(kDrive, cx(1), cy, d, "DRIVE", am, true, "0", "10");
    b.knob(kSaturation, cx(2), cy, d, "SATURATION", am, true, "0", "100");
    KnobStyle tn;
    tn.bipolar = true;
    tn.arc = col::amber;
    b.knob(kTone, cx(3), cy, d, "TONE", tn, true, "DARK", "BRIGHT");
    b.knob(kMix, cx(4), cy, d, "MIX", am, true, "0%", "100%");
    b.knob(kOutput, cx(5), cy, d, "OUTPUT", bi, true, "-24", "+24");

    // ================= row C: FILTER (HPF / LPF) | waveform scope
    const double cT = 842, cB = 1022;
    b.panel(CRect(120, cT, 600, cB), "FILTER", col::cyan, 15.0);
    KnobStyle fk;
    fk.arc = col::cyan;
    b.knob(kHpf, 250, cT + 92, 78, "HPF", fk, true, "OFF", "1k");
    b.knob(kLpf, 470, cT + 92, 78, "LPF", fk, true, "1k", "OFF");
    b.panel(CRect(612, cT, 1558, cB), "WAVEFORM", col::amber, 15.0);
    b.live(CRect(630, cT + 34, 1540, cB - 12), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        const double mid = r.getCenter().y, h = r.getHeight() * 0.45;
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        for (int g = 1; g < 8; ++g) c->drawLine(CPoint(r.left + r.getWidth() * g / 8.0, r.top + 4), CPoint(r.left + r.getWidth() * g / 8.0, r.bottom - 4));
        c->drawLine(CPoint(r.left + 4, mid), CPoint(r.right - 4, mid));
        c->drawLine(CPoint(r.left + 4, mid - h), CPoint(r.right - 4, mid - h));
        c->drawLine(CPoint(r.left + 4, mid + h), CPoint(r.right - 4, mid + h));
        auto* path = c->createGraphicsPath();
        if (!path) return;
        for (int k = 0; k < kScopeN; ++k) {
            const double x = r.left + 6 + (r.getWidth() - 12) * k / (static_cast<double>(kScopeN) - 1.0);
            const double y = mid - h * std::clamp(static_cast<double>(u.tele(kTScope + k)), -1.0, 1.0);
            if (k == 0) path->beginSubpath(CPoint(x, y));
            else path->addLine(CPoint(x, y));
        }
        c->setFrameColor(col::alpha(col::cyan, 60));
        c->setLineWidth(6.0);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        c->setFrameColor(col::cyan);
        c->setLineWidth(2.0);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        path->forget();
        plainText(c, CRect(r.right - 90, r.top + 6, r.right - 10, r.top + 22), "0 dBFS", 11.0, col::dim, kRightText, false);
    }, [](UiContext& u) {
        double k = 0;
        for (int i = 0; i < kScopeN; i += 8) k += u.tele(kTScope + i) * (i + 1);
        return std::round(k * 1000.0);
    });

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::tubesat

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Analog Tube Saturator";
        i.category = "Fx|Distortion";
        const uint32_t p[4] = {0x48454D52, 0x54534154, 0x46B8C2E1, 0x00000001}, c[4] = {0x48454D52, 0x54534154, 0x46B8C2E1, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::tubesat::params();
        i.presets = hem::tubesat::presets();
        i.makeEngine = [] { return std::make_unique<hem::tubesat::TubeSaturatorEngine>(); };
        i.buildUi = &hem::tubesat::buildUi;
        i.help = {
            "ANALOG TUBE SATURATOR  -  warm tube harmonics, grit and fuzz: 808s, bass, banjo, slide, harmonica, vocals.",
            "INPUT: level into the tubes. DRIVE 0-10: how hard they are pushed (up to +36 dB into the tube).",
            "SATURATION 0-100: the tube's bias: more = more even (2nd) harmonics, the warm 'tube' sound.",
            "TONE: tilt EQ around 800 Hz, DARK (left) to BRIGHT (right). MIX: blend with the clean sound.",
            "OUTPUT: final level. More DRIVE lifts quiet parts; loud parts top out at the same level in every MODE.",
            "TUBE TYPE: 12AX7 = classic high gain. 12AU7 = rounder, more headroom. ECC83 = asymmetric, creamier.",
            "MODE: OD = overdrive. DIST = harder clipping. FUZZ = rectifier-style fuzz (very gritty).",
            "FILTER: HPF cuts lows before the tubes (tighter, OFF at the left end); LPF smooths fizz (OFF at the right end).",
            "POWER: the whole unit on / off. BYPASS: compare with the dry sound (the tubes keep running).",
            "VU L / R: output average level (0 VU = -18 dBFS). WAVEFORM: what leaves the plugin. Everything is",
            "4x oversampled (48 samples of latency, reported to the host). Click this page to close it.",
        };
        using namespace hem::tubesat;
        // some drive so TUBE TYPE / MODE / SATURATION are heard on the generic test signal
        i.testSetup = {{kDrive, 4.0}, {kMix, 70.0}};
        i.testSkip = {};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Analog Tube Saturator", 0x48454D52, 0x54534154, 0x46B8C2E1, 0x00000001, 0x48454D52, 0x54534154, 0x46B8C2E1, 0x00000002,
                 "Fx|Distortion")
