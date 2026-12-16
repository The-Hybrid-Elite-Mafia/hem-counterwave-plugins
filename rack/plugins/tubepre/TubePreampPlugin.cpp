// HEM Tube Preamp - plugin definition: ids, faceplate (Plate Vault "TUBE PREAMP"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "TubePreampEngine.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::tubepre {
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

// a glass preamp tube whose filament and glow follow a telemetry slot
void tube(UiBuilder& b, const CRect& r, int slot, const std::string& caption) {
    b.live(r, [slot, caption](CDrawContext* c, const CRect& q, UiContext& u) {
        const double v = std::clamp(static_cast<double>(u.tele(slot)), 0.0, 1.0);
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, q, 10.0);
        const CRect env(q.left + q.getWidth() * 0.25, q.top + 14, q.right - q.getWidth() * 0.25, q.bottom - 40);
        recess(c, CRect(env.left - 12, env.bottom - 8, env.right + 12, env.bottom + 8), 4.0);
        const CPoint ce(env.getCenter().x, env.top + env.getHeight() * 0.58);
        for (int i = 7; i >= 1; --i) {
            const double rr = env.getWidth() * (0.18 + 0.09 * i);
            c->setFillColor(CColor(255, 120, 30, static_cast<uint8_t>(std::clamp((25.0 + 200.0 * v) * (8 - i) / 7.0 * (0.3 + 0.7 * v), 0.0, 255.0))));
            c->drawEllipse(CRect(ce.x - rr, ce.y - rr * 1.3, ce.x + rr, ce.y + rr * 1.3), kDrawFilled);
        }
        auto* path = c->createGraphicsPath();
        if (path) {
            path->addRoundRect(env, env.getWidth() * 0.48);
            c->setFillColor(CColor(160, 190, 210, 28));
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
            c->setFrameColor(CColor(190, 215, 230, 120));
            c->setLineWidth(1.6);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            path->forget();
        }
        // two plates and glowing filaments (a twin triode)
        for (int k = -1; k <= 1; k += 2) {
            const double px = ce.x + k * env.getWidth() * 0.15;
            const CRect plate(px - env.getWidth() * 0.11, ce.y - env.getHeight() * 0.22, px + env.getWidth() * 0.11, ce.y + env.getHeight() * 0.2);
            c->setFillColor(CColor(70, 74, 82, 230));
            c->drawRect(plate, kDrawFilled);
            c->setFrameColor(CColor(255, static_cast<uint8_t>(130 + 110 * v), static_cast<uint8_t>(40 + 120 * v), static_cast<uint8_t>(120 + 135 * v)));
            c->setLineWidth(2.0);
            c->drawLine(CPoint(px, plate.top + 6), CPoint(px, plate.bottom - 6));
        }
        c->setFrameColor(CColor(255, 255, 255, 60));
        c->setLineWidth(2.0);
        c->drawLine(CPoint(env.left + env.getWidth() * 0.2, env.top + env.getHeight() * 0.25), CPoint(env.left + env.getWidth() * 0.2, env.bottom - env.getHeight() * 0.2));
        plainText(c, CRect(q.left, q.bottom - 30, q.right, q.bottom - 8), caption, 12.5, col::label, kCenterText, true);
    }, [slot](UiContext& u) { return std::round(u.tele(slot) * 60.0); });
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("TUBE PREAMP", "VACUUM TUBE GAIN STAGE", "12AX7 / 12AU7 / 6L6  -  CLEAN / WARM / VINTAGE  -  3-BAND TONE + PRESENCE");

    // ================= row A: IN | tube | VU DRIVE | tube | OUT
    const double aT = 246, aB = 560;
    ledMeters(b, CRect(120, aT, 214, aB), false);
    tube(b, CRect(228, aT, 470, aB), kTGlow1, "V1  DRIVE STAGE");
    b.panel(CRect(484, aT, 1194, aB), "VU  DRIVE", col::amber, 16.0);
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 3.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3};
    v.title = "VU  DRIVE";
    b.needle(kTVuDrive, CRect(560, aT + 40, 1118, aB - 50), v);
    b.readout(CRect(560, aB - 44, 1118, aB - 14), [](UiContext& c) {
        char s[96];
        std::snprintf(s, sizeof s, "level into the tube %+.1f VU   -   drive %.1f   -   %s / %s", static_cast<double>(c.tele(kTVuDrive)), c.plain(kDrive),
                      c.text(kTube).c_str(), c.text(kCharacter).c_str());
        return std::string(s);
    }, 13.0, col::amber, false);
    tube(b, CRect(1208, aT, 1450, aB), kTGlow2, "V2  OUTPUT STAGE");
    ledMeters(b, CRect(1464, aT, 1558, aB), true);

    // ================= row B: GAIN | BASS | MID | TREBLE | OUTPUT
    const double bT = 572, bB = 800;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    const double step = (1558.0 - 120.0) / 5.0, by = bT + 112, bd = 104;
    const auto bx = [&](int k) { return 120.0 + step * (k + 0.5); };
    KnobStyle gk;
    gk.arc = col::amber;
    gk.origin = 20.0 / 60.0;
    b.knob(kGain, bx(0), by, bd, "GAIN", gk, true, "-20", "+40");
    KnobStyle tk;
    tk.arc = col::cyan;
    tk.bipolar = true;
    KnobStyle fk;
    fk.arc = col::amber;
    fk.ticks = false;
    const int tone[3] = {kBass, kMid, kTreble}, freq[3] = {kBassFreq, kMidFreq, kTrebleFreq};
    const char* names[3] = {"BASS", "MID", "TREBLE"};
    const char* flo[3] = {"30", "250", "4K"};
    const char* fhi[3] = {"400", "8K", "16K"};
    for (int k = 0; k < 3; ++k) {
        const double cx = bx(k + 1) - 42;
        b.knob(tone[k], cx, by, 96, names[k], tk, true, "-12", "+12");
        b.knob(freq[k], cx + 104, by - 6, 48, "Hz", fk, false, flo[k], fhi[k]);
        b.valueBox(freq[k], CRect(cx + 64, by + 26, cx + 144, by + 52), 12.0);
    }
    KnobStyle ok;
    ok.arc = col::amber;
    ok.origin = 12.0 / 36.0;
    b.knob(kOutput, bx(4), by, bd, "OUTPUT", ok, true, "-12", "+24");

    // ================= row C: TUBE STAGE | DRIVE | CHARACTER | PRESENCE | HPF / LPF
    const double cT = 812, cB = Y1 - 74;
    b.panel(CRect(120, cT, 430, cB), "TUBE STAGE", col::cyan, 16.0);
    const char* tubes[3] = {"12AX7", "12AU7", "6L6"};
    for (int k = 0; k < 3; ++k) b.select(kTube, k, CRect(140 + k * 96, cT + 76, 226 + k * 96, cT + 124), tubes[k], 15.0, col::amber);
    b.label(CRect(130, cT + 140, 420, cT + 190), "preamp triodes / power tube", 12.0, col::dim);
    KnobStyle dk;
    dk.arc = col::amber;
    b.panel(CRect(442, cT, 680, cB), "", col::amber);
    b.knob(kDrive, 561, cT + 104, 100, "DRIVE", dk, true, "0", "10");
    b.panel(CRect(692, cT, 1020, cB), "CHARACTER", col::amber, 16.0);
    const char* ch[3] = {"CLEAN", "WARM", "VINTAGE"};
    for (int k = 0; k < 3; ++k) b.select(kCharacter, k, CRect(712 + k * 102, cT + 76, 806 + k * 102, cT + 124), ch[k], 14.0, k == 0 ? col::cyan : col::amber);
    b.label(CRect(702, cT + 140, 1010, cT + 190), "bias, roll-off and output transformer", 12.0, col::dim);
    b.panel(CRect(1032, cT, 1270, cB), "", col::cyan);
    KnobStyle pk;
    pk.arc = col::cyan;
    b.knob(kPresence, 1151, cT + 104, 100, "PRESENCE", pk, true, "0", "10");
    b.panel(CRect(1282, cT, 1558, cB), "", col::cyan);
    b.knob(kHpf, 1352, cT + 104, 70, "HPF", pk, true, "OFF", "160");
    b.knob(kLpf, 1488, cT + 104, 70, "LPF", pk, true, "5K", "OFF");

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::tubepre

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Tube Preamp";
        i.category = "Fx|Distortion";
        const uint32_t p[4] = {0x48454D52, 0x54505245, 0x27C8D04B, 0x00000001}, c[4] = {0x48454D52, 0x54505245, 0x27C8D04B, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::tubepre::params();
        i.presets = hem::tubepre::presets();
        i.makeEngine = [] { return std::make_unique<hem::tubepre::TubePreampEngine>(); };
        i.buildUi = &hem::tubepre::buildUi;
        i.help = {
            "TUBE PREAMP  -  a vacuum tube gain stage with a 3-band tone stack.",
            "GAIN: how hard the signal goes in (-20 .. +40 dB). OUTPUT: the level out (turn it down when GAIN is up).",
            "DRIVE 0-10: how hard the tube works. 0 = clean wire; up = warmth, then grit. It adds tone, not volume.",
            "TUBE STAGE: 12AX7 (classic warm triode), 12AU7 (rounder, more headroom), 6L6 (power tube, fuller, odd",
            "      harmonics). CHARACTER: CLEAN, WARM (softer top) or VINTAGE (old transformer: low bump, rolled top).",
            "BASS / MID / TREBLE: boost or cut (starts at 0). The small knob next to each picks its frequency.",
            "PRESENCE: a lift around 4.5 kHz for bite and clarity. HPF / LPF: trim the lows and highs (OFF at the end).",
            "VU DRIVE shows how hot the signal hits the tube (aim around 0 VU). The tubes glow with the drive.",
            "Starts transparent: everything at 0 / CLEAN does nothing until you turn something.",
            "Click this page to close it.",
        };
        using namespace hem::tubepre;
        // the tube must work so TUBE STAGE / CHARACTER are heard; tone knobs up so their FREQ knobs are heard
        i.testSetup = {{kDrive, 5.0}, {kGain, 6.0}, {kBass, 6.0}, {kMid, 6.0}, {kTreble, 6.0}, {kPresence, 3.0}, {kHpf, 60.0}, {kLpf, 10000.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Tube Preamp", 0x48454D52, 0x54505245, 0x27C8D04B, 0x00000001, 0x48454D52, 0x54505245, 0x27C8D04B, 0x00000002, "Fx|Distortion")
