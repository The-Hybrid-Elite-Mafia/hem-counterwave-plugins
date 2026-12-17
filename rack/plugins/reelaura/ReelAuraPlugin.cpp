// HEM ReelAura - plugin definition: ids, faceplate (Plate Vault "HEM REELAURA"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "ReelAuraEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::reelaura {
namespace {

KnobStyle ks(CColor c, bool bip = false) {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    return k;
}

void faderPair(UiBuilder& b, double l, double T, double B, const char* title, int pl, int pr) {
    b.panel(CRect(l, T, l + 200, B), title, col::cyan, 16.0);
    FaderStyle fs;
    fs.glow = col::cyan;
    fs.zeroFrac = 0.5;
    for (int c = 0; c < 2; ++c) {
        const double x = l + 34 + c * 92;
        b.label(CRect(x - 10, T + 38, x + 50, T + 56), c == 0 ? "L" : "R", 13.0, col::label);
        b.fader(c == 0 ? pl : pr, CRect(x, T + 60, x + 40, B - 112), fs);
        b.valueBox(c == 0 ? pl : pr, CRect(x - 12, B - 104, x + 52, B - 78), 12.0, col::cyan);
    }
    b.toggle(kInvLink, CRect(l + 20, B - 64, l + 180, B - 26), "INVERSE LINK", 12.0, col::cyan);
}

void buildUi(UiBuilder& b) {
    b.height(1440);
    const double Y1 = b.y1();
    b.title("HEM REELAURA", "TAPE COLOR & DELAY", "TAPE  -  CHARACTER  -  ECHO");
    b.toolBar(CRect(262, 246, 1416, 286));
    const double T = 298;

    // ================= TAPE
    b.label(CRect(130, T, 600, T + 34), "TAPE   -  TAPE COLOR & CHARACTER ENGINE", 18.0, col::cyan, kLeftText, true);
    const double TT = T + 40, TB = TT + 560;
    faderPair(b, 120, TT, TB, "INPUT", kInL, kInR);
    faderPair(b, 1358, TT, TB, "OUTPUT", kOutL, kOutR);

    // character / speed / bias
    b.panel(CRect(332, TT, 620, TT + 290), "TAPE CHARACTER", col::cyan, 15.0);
    b.selector(kCharacter, CRect(350, TT + 44, 602, TT + 92), 3, 10.0, 18.0, col::cyan);
    b.knob(kSpeed, 430, TT + 190, 100, "SPEED (IPS)", ks(col::cyan), true, "7.5", "15");
    b.label(CRect(510, TT + 104, 602, TT + 122), "BIAS", 12.0, col::label);
    b.selector(kBias, CRect(522, TT + 128, 592, TT + 262), 1, 8.0, 13.0, col::cyan);

    // VUs + track select + calibration
    b.panel(CRect(632, TT, 1346, TT + 290), "", col::cyan, 15.0);
    {
        NeedleStyle v;
        v.dbMin = -20.0;
        v.dbMax = 3.0;
        v.redFrom = 0.0;
        v.marks = {-20, -10, -7, -5, -3, 0, 3};
        v.title = "VU";
        b.label(CRect(650, TT + 10, 880, TT + 30), "TRACK A  (L)", 13.0, col::label);
        b.needle(kTVuA, CRect(650, TT + 34, 880, TT + 170), v);
        b.label(CRect(1098, TT + 10, 1328, TT + 30), "TRACK B  (R)", 13.0, col::label);
        b.needle(kTVuB, CRect(1098, TT + 34, 1328, TT + 170), v);
    }
    b.label(CRect(892, TT + 10, 1086, TT + 30), "TRACK SELECT", 13.0, col::label);
    b.selector(kTrack, CRect(894, TT + 36, 1084, TT + 78), 3, 6.0, 12.0, col::cyan);
    b.label(CRect(892, TT + 92, 1086, TT + 110), "CALIBRATION", 11.0, col::label);
    b.valueBox(kCal, CRect(930, TT + 114, 1050, TT + 142), 13.0, col::cyan);
    b.live(CRect(980, TT + 156, 1000, TT + 176), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    b.action(1, CRect(920, TT + 184, 1060, TT + 216), "CLIP RESET", 12.0, CColor(255, 80, 80, 255));
    b.label(CRect(660, TT + 196, 880, TT + 214), "VU SOURCE", 11.0, col::label);
    b.selector(kVuSource, CRect(670, TT + 220, 870, TT + 256), 2, 8.0, 12.0, col::cyan);
    // the reels
    b.live(CRect(1110, TT + 186, 1320, TT + 278), [](CDrawContext* c, const CRect& r, UiContext& u) {
        const double a = static_cast<double>(u.tele(kTReel)) * 3.14159265 / 180.0;
        for (int k = 0; k < 2; ++k) {
            const double cx = r.left + 52 + k * 106, cy = r.top + r.getHeight() / 2, rad = 40;
            c->setFillColor(CColor(28, 32, 40, 255));
            c->setFrameColor(CColor(150, 160, 175, 255));
            c->setLineWidth(2.0);
            c->drawEllipse(CRect(cx - rad, cy - rad, cx + rad, cy + rad), kDrawFilledAndStroked);
            c->setFrameColor(CColor(0, 240, 255, 220));
            for (int s = 0; s < 3; ++s) {
                const double t = a + s * 2.0943951;
                c->drawLine(CPoint(cx + 8 * std::cos(t), cy + 8 * std::sin(t)), CPoint(cx + (rad - 6) * std::cos(t), cy + (rad - 6) * std::sin(t)));
            }
            c->setFillColor(CColor(255, 140, 0, 255));
            c->drawEllipse(CRect(cx - 6, cy - 6, cx + 6, cy + 6), kDrawFilled);
        }
    }, [](UiContext& u) { return std::round(static_cast<double>(u.tele(kTReel)) / 3.0); });

    // wow / flutter / noise / saturation
    const double R = TT + 302;
    b.panel(CRect(332, R, 1346, TB), "", col::cyan, 15.0);
    const double ky = R + 130;
    b.knob(kWowDepth, 395, ky, 76, "WOW DEPTH", ks(col::cyan), true, "0", "100");
    b.knob(kWowRate, 505, ky, 76, "WOW RATE", ks(col::cyan), true, "0.1", "10");
    b.knob(kFlutDepth, 628, ky, 76, "FLUTTER DEPTH", ks(col::cyan), true, "0", "100");
    b.knob(kFlutRate, 762, ky, 76, "FLUTTER RATE", ks(col::cyan), true, "0.1", "20");
    b.label(CRect(840, R + 30, 920, R + 48), "NOISE", 12.0, col::label);
    b.select(kNoiseOn, 0.0, CRect(846, R + 70, 914, R + 104), "OFF", 12.0, col::cyan);
    b.select(kNoiseOn, 1.0, CRect(846, R + 112, 914, R + 146), "ON", 12.0, col::amber);
    b.knob(kNoiseLevel, 1010, ky, 76, "NOISE LEVEL", ks(col::amber), true, "0", "100");
    b.knob(kSaturation, 1210, ky - 4, 110, "SATURATION", ks(col::amber), true, "0", "100");

    // ================= DELAY
    const double D = TB + 16;
    b.label(CRect(130, D, 600, D + 34), "DELAY   -  TAPE DELAY ENGINE", 18.0, col::cyan, kLeftText, true);
    const double DT = D + 40, DB = Y1 - 74;
    b.panel(CRect(120, DT, 280, DB), "TYPE", col::cyan, 14.0);
    b.selector(kDlType, CRect(136, DT + 40, 264, DT + 170), 1, 8.0, 12.0, col::cyan);
    b.panel(CRect(292, DT, 470, DB), "ROUTING", col::cyan, 14.0);
    b.selector(kRouting, CRect(306, DT + 40, 456, DT + 120), 1, 8.0, 12.0, col::cyan);
    b.panel(CRect(482, DT, 1000, DB), "", col::cyan, 14.0);
    b.knob(kTimeL, 580, DT + 110, 100, "LEFT TIME (ms)", ks(col::cyan), true, "1", "2000");
    b.toggle(kSyncL, CRect(660, DT + 60, 724, DT + 100), "SYNC", 12.0, col::amber);
    b.toggle(kLink, CRect(708, DT + 112, 774, DT + 152), "LINK", 12.0, col::cyan);
    b.toggle(kSyncR, CRect(758, DT + 60, 822, DT + 100), "SYNC", 12.0, col::amber);
    b.knob(kTimeR, 900, DT + 110, 100, "RIGHT TIME (ms)", ks(col::cyan), true, "1", "2000");
    auto noteText = [](int slotIdx, int slotTime) {
        return [slotIdx, slotTime](UiContext& u) {
            const int k = static_cast<int>(std::lround(u.tele(slotIdx)));
            char s[48];
            if (k >= 0 && k < static_cast<int>(kSyncNames.size())) std::snprintf(s, sizeof s, "SYNC %s = %.0f ms", kSyncNames[static_cast<std::size_t>(k)], static_cast<double>(u.tele(slotTime)));
            else std::snprintf(s, sizeof s, "%.0f ms", static_cast<double>(u.tele(slotTime)));
            return std::string(s);
        };
    };
    b.readout(CRect(500, DT + 196, 700, DT + 218), noteText(kTSyncL, kTTimeL), 11.0, col::amber, false);
    b.readout(CRect(790, DT + 196, 990, DT + 218), noteText(kTSyncR, kTTimeR), 11.0, col::amber, false);
    b.panel(CRect(1012, DT, 1558, DB), "", col::cyan, 14.0);
    b.knob(kLevelL, 1080, DT + 110, 84, "LEFT LEVEL", ks(col::cyan), true, "-INF", "+12");
    b.knob(kLevelR, 1210, DT + 110, 84, "RIGHT LEVEL", ks(col::amber), true, "-INF", "+12");
    b.knob(kDlHp, 1340, DT + 110, 84, "HP FILTER", ks(col::cyan), true, "20", "20k");
    b.knob(kDlLp, 1470, DT + 110, 84, "LP FILTER", ks(col::cyan), true, "20", "20k");
    b.toggle(kBypass, CRect(136, DB - 56, 456, DB - 14), "MASTER BYPASS", 14.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
    b.ctx.onUserEdit = [](UiContext& u, int p, double old) {
        std::vector<double> v(u.info().params.size());
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = u.plain(static_cast<int>(i));
        for (const auto& [i, x] : linkedMoves(v, p, old)) u.setPlain(i, x);
    };
}

} // namespace
} // namespace hem::reelaura

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ReelAura";
        i.category = "Fx|Distortion";
        const uint32_t p[4] = {0x48454D52, 0x5245454C, 0x6F21D8A3, 0x00000001}, c[4] = {0x48454D52, 0x5245454C, 0x6F21D8A3, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::reelaura::params();
        i.presets = hem::reelaura::presets();
        i.makeEngine = [] { return std::make_unique<hem::reelaura::ReelAuraEngine>(); };
        i.buildUi = &hem::reelaura::buildUi;
        i.help = {
            "REELAURA  -  a tape machine (colour, saturation, wow, flutter, hiss) with a tape echo after it.",
            "Starts clean: SATURATION 0, no wow / flutter / noise, echo levels at -INF. The tape's own tone is still there.",
            "INPUT faders drive the tape; OUTPUT faders set the level after. INVERSE LINK moves them against each other.",
            "TAPE CHARACTER: A = modern and clean, B = classic and warm, C = vintage, thick and gritty.",
            "SPEED: 15 IPS = tight lows and open highs; 7.5 IPS = bigger low bump, softer top. BIAS +3 / +5 = cleaner, duller.",
            "SATURATION: how hard the tape is hit. WOW = slow pitch drift, FLUTTER = fast shimmer. NOISE ON adds hiss.",
            "TRACK SELECT: A = left track only, B = right only, A+B = stereo. VUs show each track (INPUT or OUTPUT).",
            "CALIBRATION moves the VUs' 0 mark (0 VU = -18 dBFS + calibration). CLIP lamp = over 0 dBFS (CLIP RESET).",
            "DELAY: SLAP = one echo, FEEDBACK = repeats, PING PONG = repeats bounce. Turn up LEFT / RIGHT LEVEL to hear it.",
            "SYNC locks a time to the nearest note at the song tempo; LINK makes the right side follow the left.",
            "ROUTING: INSERT = tape + echo; SEND - RETURN = echo only (for an effects return track).",
        };
        using namespace hem::reelaura;
        i.testSetup = {{kSaturation, 60.0}, {kWowDepth, 40.0}, {kFlutDepth, 40.0}, {kNoiseOn, 1.0}, {kNoiseLevel, 60.0}, {kInL, 2.0},
                       {kInR, -2.0}, {kOutL, -3.0}, {kOutR, -1.0}, {kLevelL, -6.0}, {kLevelR, -8.0}, {kTimeL, 90.0}, {kTimeR, 140.0},
                       {kDlHp, 150.0}, {kDlLp, 8000.0}, {kDlType, kFeedback}, {kCharacter, kCharB}, {kSpeed, 11.0}};
        // INVERSE LINK only moves faders in the editor (reelaura_inverse_link); CALIBRATION and VU SOURCE are meter-only
        i.testSkip = {kInvLink};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ReelAura", 0x48454D52, 0x5245454C, 0x6F21D8A3, 0x00000001, 0x48454D52, 0x5245454C, 0x6F21D8A3, 0x00000002, "Fx|Distortion")
