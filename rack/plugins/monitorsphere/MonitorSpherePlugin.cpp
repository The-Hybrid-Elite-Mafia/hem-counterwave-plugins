// HEM MonitorSphere - plugin definition: ids, faceplate (Plate Vault "HEM MONITORSPHERE"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MonitorSphereEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::monitorsphere {
namespace {

const char* kSpkName[kSpk] = {"L", "R", "C", "LFE", "Ls", "Rs", "Lr", "Rr"};

void roomView(UiBuilder& b, const CRect& rect) {
    b.live(rect, [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 10.0);
        const CPoint ce((r.left + r.right) / 2, (r.top + r.bottom) / 2 + 6);
        const double R = std::min(r.getWidth(), r.getHeight()) * 0.38;
        // rings
        c->setLineWidth(1.0);
        for (double k : {0.5, 1.0}) {
            c->setFrameColor(CColor(40, 70, 90, 150));
            c->drawEllipse(CRect(ce.x - R * k, ce.y - R * k, ce.x + R * k, ce.y + R * k), kDrawStroked);
        }
        // speakers (positions as the listener's head now sees them: up = straight ahead)
        for (int s = 0; s < kSpk; ++s) {
            const bool on = u.tele(kTOn + s) > 0.5f;
            const double az = u.tele(kTAz + s) * std::numbers::pi / 180.0;
            const double rr = s == kLfe ? R * 0.55 : R;
            const CPoint p(ce.x - std::sin(az) * rr, ce.y - std::cos(az) * rr);
            const double lv = std::clamp((u.tele(kTLvl + s) + 60.0) / 60.0, 0.0, 1.0);
            const CColor cc = !on ? CColor(70, 76, 88, 255) : s == kLfe ? col::amber : col::cyan;
            if (on && lv > 0.0) {
                c->setFillColor(col::alpha(cc, static_cast<int>(40 + 120 * lv)));
                c->drawEllipse(CRect(p.x - 22 - 10 * lv, p.y - 22 - 10 * lv, p.x + 22 + 10 * lv, p.y + 22 + 10 * lv), kDrawFilled);
            }
            c->setFillColor(CColor(22, 26, 32, 255));
            c->drawRect(CRect(p.x - 16, p.y - 16, p.x + 16, p.y + 16), kDrawFilled);
            c->setFrameColor(cc);
            c->setLineWidth(2.0);
            c->drawRect(CRect(p.x - 16, p.y - 16, p.x + 16, p.y + 16), kDrawStroked);
            plainText(c, CRect(p.x - 20, p.y - 10, p.x + 20, p.y + 10), kSpkName[s], 12.0, cc, kCenterText, false);
        }
        // the head, facing up, with ears and nose
        c->setFillColor(CColor(36, 42, 52, 255));
        c->drawEllipse(CRect(ce.x - 30, ce.y - 34, ce.x + 30, ce.y + 34), kDrawFilled);
        c->setFrameColor(col::amber);
        c->setLineWidth(2.0);
        c->drawEllipse(CRect(ce.x - 30, ce.y - 34, ce.x + 30, ce.y + 34), kDrawStroked);
        c->setFillColor(col::amber);
        c->drawEllipse(CRect(ce.x - 38, ce.y - 8, ce.x - 28, ce.y + 8), kDrawFilled);
        c->drawEllipse(CRect(ce.x + 28, ce.y - 8, ce.x + 38, ce.y + 8), kDrawFilled);
        c->drawEllipse(CRect(ce.x - 5, ce.y - 42, ce.x + 5, ce.y - 30), kDrawFilled);
        char s[64];
        std::snprintf(s, sizeof s, "yaw %+.0f   pitch %+.0f   roll %+.0f", static_cast<double>(u.tele(kTYaw)), static_cast<double>(u.tele(kTPitch)),
                      static_cast<double>(u.tele(kTRoll)));
        plainText(c, CRect(r.left, r.top + 8, r.right, r.top + 26), s, 12.0, col::label, kCenterText, false);
    }, [](UiContext& u) {
        double k = u.tele(kTYaw) * 3.0 + u.tele(kTPitch) * 5.0 + u.tele(kTRoll) * 7.0;
        for (int s = 0; s < kSpk; ++s) k += u.tele(kTAz + s) * (s + 1) + std::round(u.tele(kTLvl + s)) * 11.0 * (s + 1) + u.tele(kTOn + s) * 13.0;
        return k;
    });
}

void buildUi(UiBuilder& b) {
    b.height(1480);
    const double Y1 = b.y1();
    b.title("HEM MONITORSPHERE", "BINAURAL REFERENCE MONITORING", "SPEAKERS IN YOUR HEADPHONES");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc;
    kcb.bipolar = true;
    const double T = 298, B = Y1 - 124;

    // ================= top strip
    b.panel(CRect(120, T, 1558, T + 74), "", col::cyan, 12.0);
    b.label(CRect(136, T + 8, 260, T + 26), "SCENE", 11.0, col::label);
    b.selector(kScene, CRect(136, T + 30, 330, T + 64), 3, 4.0, 14.0, col::amber);
    b.label(CRect(350, T + 8, 800, T + 26), "MONITOR SYSTEM", 11.0, col::label);
    b.selector(kSystem, CRect(350, T + 30, 800, T + 64), 3, 4.0, 12.0, col::cyan);
    b.label(CRect(820, T + 8, 1400, T + 26), "INPUT FORMAT", 11.0, col::label);
    b.selector(kFormat, CRect(820, T + 30, 1400, T + 64), 4, 4.0, 12.0, col::cyan);
    b.toggle(kBypass, CRect(1414, T + 24, 1546, T + 64), "BYPASS", 12.0, col::cyan);

    // ================= CHANNEL LEVELS
    const double R = T + 86, R2 = T + 720;
    b.panel(CRect(120, R, 400, R2), "CHANNEL LEVELS", col::cyan, 14.0);
    for (int s = 0; s < kSpk; ++s) {
        const double y = R + 40 + s * 74;
        b.label(CRect(130, y + 18, 168, y + 38), kSpkName[s], 13.0, s == kLfe ? col::amber : col::cyan);
        b.knob(kLevel0 + s, 200, y + 30, 46, "", kcb, false, "", "");
        b.valueBox(kLevel0 + s, CRect(228, y + 18, 306, y + 42), 11.0, col::cyan);
        b.toggle(kSolo0 + s, CRect(312, y + 16, 346, y + 44), "S", 12.0, col::amber);
        b.toggle(kMute0 + s, CRect(350, y + 16, 388, y + 44), "M", 12.0, CColor(255, 90, 90, 255));
    }

    // ================= room view + rotation
    b.panel(CRect(412, R, 1110, R2), "LISTENING ROOM", col::cyan, 14.0);
    roomView(b, CRect(426, R + 34, 1096, R2 - 74));
    b.label(CRect(440, R2 - 66, 560, R2 - 48), "ROTATION", 11.0, col::label);
    const auto rot = [&](double x0, const char* t, double step) {
        auto* bt = new Button(CRect(x0, R2 - 44, x0 + 56, R2 - 10), b.ctx, Button::Mode::Local, -1, 0, t, 16.0, col::cyan);
        bt->onPress = [&ctx = b.ctx, step] {
            if (step == 0.0) { ctx.setPlain(kRotation, 0.0); return; }
            double v = ctx.plain(kRotation) + step;
            if (v > 180.0) v -= 360.0;
            if (v < -180.0) v += 360.0;
            ctx.setPlain(kRotation, v);
        };
        b.add(bt);
    };
    rot(560, "<", 15.0);
    b.valueBox(kRotation, CRect(622, R2 - 44, 742, R2 - 10), 14.0, col::cyan);
    rot(748, ">", -15.0);
    {
        auto* rs = new Button(CRect(820, R2 - 44, 920, R2 - 10), b.ctx, Button::Mode::Local, -1, 0, "RESET", 12.0, col::amber);
        rs->onPress = [&ctx = b.ctx] { ctx.setPlain(kRotation, 0.0); };
        b.add(rs);
    }
    b.label(CRect(930, R2 - 44, 1096, R2 - 10), "drag knob or step 15 deg", 9.5, col::dim);

    // ================= HEAD TRACKING + HEAD MODEL
    b.panel(CRect(1122, R, 1558, R + 330), "HEAD TRACKING", col::amber, 14.0);
    b.selector(kTracking, CRect(1140, R + 36, 1290, R + 68), 2, 4.0, 12.0, col::amber);
    b.label(CRect(1300, R + 32, 1540, R + 46), "DEVICE", 10.0, col::label);
    b.selector(kDevice, CRect(1300, R + 48, 1540, R + 140), 1, 3.0, 10.0, col::amber);
    b.action(2, CRect(1140, R + 80, 1290, R + 110), "RESTART", 11.0, col::amber);
    b.action(3, CRect(1140, R + 116, 1290, R + 146), "CENTER CALIBRATE", 10.0, col::amber);
    b.knob(kRate, 1200, R + 216, 60, "RATE", ka, true, "5", "500");
    b.label(CRect(1290, R + 160, 1540, R + 176), "LOCK AXES", 10.0, col::label);
    b.toggle(kLockX, CRect(1300, R + 180, 1374, R + 210), "X", 12.0, col::amber);
    b.toggle(kLockY, CRect(1384, R + 180, 1458, R + 210), "Y", 12.0, col::amber);
    b.toggle(kLockZ, CRect(1468, R + 180, 1540, R + 210), "Z", 12.0, col::amber);
    b.readout(CRect(1290, R + 222, 1546, R + 246), [](UiContext& u) {
        char s[64];
        std::snprintf(s, sizeof s, "tracker %+.0f / %+.0f / %+.0f", u.plain(kTrackYaw), u.plain(kTrackPitch), u.plain(kTrackRoll));
        return std::string(s);
    }, 10.5, col::dim, false);
    b.label(CRect(1140, R + 270, 1546, R + 320), "a head tracker that sends MIDI CCs, or host automation of TRACK YAW / PITCH / ROLL", 9.0, col::dim);

    b.panel(CRect(1122, R + 342, 1558, R2), "HEAD MODEL", col::cyan, 14.0);
    b.knob(kHeadSize, 1200, R + 440, 70, "HEAD SIZE", kc, false, "50", "65");
    b.knob(kEarToEar, 1330, R + 440, 70, "EAR-TO-EAR", kc, false, "20", "40");
    b.readout(CRect(1136, R + 488, 1400, R + 512), [](UiContext& u) {
        const bool in = std::lround(u.plain(kUnits)) == 1;
        const double k = in ? 1.0 / 2.54 : 1.0;
        char s[64];
        std::snprintf(s, sizeof s, "%.1f / %.1f %s  (radius %.1f cm)", u.plain(kHeadSize) * k, u.plain(kEarToEar) * k, in ? "in" : "cm",
                      static_cast<double>(u.tele(kTRadius)));
        return std::string(s);
    }, 11.0, col::cyan, true);
    b.selector(kUnits, CRect(1420, R + 400, 1540, R + 430), 2, 4.0, 11.0, col::cyan);
    b.label(CRect(1136, R + 524, 1400, R + 540), "USER PRESET", 10.0, col::label);
    b.selector(kUserSlot, CRect(1136, R + 544, 1540, R + 572), 4, 3.0, 10.0, col::cyan);
    b.action(4, CRect(1136, R + 580, 1330, R + 610), "SAVE", 11.0, col::cyan);
    b.action(5, CRect(1346, R + 580, 1540, R + 610), "DELETE", 11.0, CColor(255, 90, 90, 255));

    // ================= bottom: room / spread, headphones, output
    const double S = R2 + 12;
    b.panel(CRect(120, S, 770, B), "ROOM  /  SPREAD", col::cyan, 14.0);
    b.knob(kAmbience, 200, S + 110, 74, "AMBIENCE", kc, true, "0", "100");
    b.knob(kCenterTrim, 320, S + 110, 74, "CENTER TRIM", kcb, true, "-12", "+12");
    b.knob(kFrontSpread, 440, S + 110, 74, "FRONT SPREAD", kc, true, "15", "45");
    b.knob(kSideSpread, 560, S + 110, 74, "SIDE SPREAD", kc, true, "60", "120");
    b.knob(kRearSpread, 680, S + 110, 74, "REAR SPREAD", kc, true, "120", "170");

    b.panel(CRect(782, S, 1170, B), "HEADPHONES", col::amber, 14.0);
    b.label(CRect(796, S + 34, 1160, S + 50), "HEADPHONE PROFILE (generic)", 10.0, col::label);
    b.selector(kHpProfile, CRect(796, S + 54, 1156, S + 118), 2, 4.0, 11.0, col::amber);
    b.toggle(kCorrection, CRect(796, S + 130, 920, S + 164), "CORRECTION", 10.5, col::amber);
    b.toggle(kEqOnly, CRect(926, S + 130, 1040, S + 164), "EQ ONLY", 10.5, col::amber);
    b.toggle(kCorrSolo, CRect(1046, S + 130, 1156, S + 164), "SOLO", 10.5, col::amber);

    b.panel(CRect(1182, S, 1558, B), "OUTPUT", col::cyan, 14.0);
    b.knob(kOutL, 1250, S + 100, 60, "GAIN L", kcb, true, "-24", "+12");
    b.knob(kOutR, 1360, S + 100, 60, "GAIN R", kcb, true, "-24", "+12");
    {
        MeterStyle m;
        m.dbMin = -48.0;
        m.dbMax = 3.0;
        b.meter(kTOutL, CRect(1440, S + 40, 1462, S + 170), m);
        b.meter(kTOutR, CRect(1470, S + 40, 1492, S + 170), m);
        b.meterScale(CRect(1470, S + 40, 1492, S + 170), m, {0, -12, -24, -48}, true, 9.0);
    }
    b.action(1, CRect(1200, S + 172, 1420, S + 200), "PEAK RESET", 10.5, CColor(255, 90, 90, 255));

    b.panel(CRect(120, B + 8, 1558, Y1 - 70), "", CColor(255, 90, 90, 255), 10.0);
    b.label(CRect(130, B + 12, 1548, Y1 - 74), "MONITORING ONLY  -  bypass MonitorSphere (or take it off the master) before you export", 12.0,
            CColor(255, 110, 100, 255));
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::monitorsphere

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM MonitorSphere";
        i.category = "Fx|Spatial";
        const uint32_t p[4] = {0x48454D52, 0x4D535048, 0x13C8F65E, 0x00000001}, c[4] = {0x48454D52, 0x4D535048, 0x13C8F65E, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::monitorsphere::params();
        i.presets = hem::monitorsphere::presets();
        i.makeEngine = [] { return std::make_unique<hem::monitorsphere::MonitorSphereEngine>(); };
        i.buildUi = &hem::monitorsphere::buildUi;
        i.midiLearn = true;
        i.help = {
            "MONITORSPHERE  -  hear your mix on headphones as if it played through speakers in a room.",
            "MONITOR SYSTEM: 2.0, 5.1 or 7.1 speakers. INPUT FORMAT: STEREO (normal mixes), MONO, SURROUND (spreads a",
            "stereo mix over the whole layout) or AMBIX (a first-order ambisonic pair: W on the left channel, Y on the right).",
            "Each speaker has a level, S (solo) and M (mute). The room picture shows where every speaker is around your head.",
            "ROTATION turns you in the room. HEAD TRACKING: a tracker that sends MIDI CC 16-18 (or 1-3), or host automation.",
            "CENTER CALIBRATE = 'I'm looking straight ahead now'. RATE smooths the movement. LOCK stops an axis moving.",
            "HEAD SIZE / EAR-TO-EAR: your head (tape measure round the forehead, and from ear to ear round the back).",
            "AMBIENCE adds a small room. SPREAD moves the speakers. HEADPHONE PROFILE + CORRECTION = generic type EQ.",
            "SCENES A / B / C remember three layouts. MONITORING ONLY: bypass it before you export!",
        };
        using namespace hem::monitorsphere;
        i.testSetup = {{kSystem, kSys71}, {kFormat, kFmtSurround}, {kAmbience, 30.0}, {kCorrection, 1.0}, {kRotation, 20.0}, {kLevel0 + kLfe, -3.0}};
        // the tracking controls only act with HEAD TRACKING on and a tracker / automation feeding them, the head-preset
        // slot and scene switches only recall stored settings (all proven in monitorsphere_tracking / _scenes_slots)
        i.testSkip = {kScene, kTracking, kDevice, kTrackYaw, kTrackPitch, kTrackRoll, kRate, kLockX, kLockY, kLockZ, kUserSlot};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM MonitorSphere", 0x48454D52, 0x4D535048, 0x13C8F65E, 0x00000001, 0x48454D52, 0x4D535048, 0x13C8F65E, 0x00000002, "Fx|Spatial")
