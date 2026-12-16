// HEM BassBeacon - plugin definition: ids, faceplate (Plate Vault "HEM BASSBEACON"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BassBeaconEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::bassbeacon {
namespace {

void faderScale(UiBuilder& b, const CRect& f, double mn, double mx, const std::vector<std::pair<double, std::string>>& marks) {
    b.paint(CRect(f.right + 4, f.top, f.right + 60, f.bottom), [f, mn, mx, marks](CDrawContext* c, const CRect& r) {
        double at0 = 0.0, at1 = 0.0;
        Fader::travel(f, false, at0, at1);
        for (const auto& [m, t] : marks) {
            const double y = at0 + (m - mn) / (mx - mn) * (at1 - at0);
            c->setFrameColor(CColor(150, 158, 172, 200));
            c->setLineWidth(1.0);
            c->drawLine(CPoint(r.left + 2, y), CPoint(r.left + 12, y));
            plainText(c, CRect(r.left + 16, y - 9, r.right, y + 9), t, 12.5, col::label, kLeftText, false);
        }
    });
}

// horizontal LED bar -60..0 dB with its scale under it
void barMeter(UiBuilder& b, int slot, const CRect& r, bool amber) {
    MeterStyle m;
    m.dbMin = -60.0;
    m.dbMax = 0.0;
    m.horizontal = true;
    m.segments = 40;
    b.meter(slot, r, m);
    b.paint(CRect(r.left, r.bottom + 4, r.right, r.bottom + 24), [r](CDrawContext* c, const CRect& rr) {
        for (double d : {-60.0, -48.0, -36.0, -24.0, -12.0, -6.0, 0.0}) {
            const double x = r.left + (d + 60.0) / 60.0 * r.getWidth();
            plainText(c, CRect(std::max(x - 22, rr.left), rr.top, std::min(x + 22, rr.right), rr.bottom), std::to_string(static_cast<int>(d)), 12.0, col::label, kCenterText, false);
        }
    });
    (void)amber;
}

void buildUi(UiBuilder& b) {
    b.height(1160);
    const double Y1 = b.y1();
    b.title("HEM BASSBEACON", "HARMONIC BASS REINFORCEMENT", "BASS YOU CAN HEAR ON PHONES AND SMALL SPEAKERS");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row 1: FREQUENCY | INTENSITY | OUTPUT GAIN
    const double T = 298, B = 772;
    b.panel(CRect(120, T, 640, B), "FREQUENCY", col::cyan, 19.0);
    b.valueBox(kFrequency, CRect(300, T + 40, 460, T + 74), 17.0, col::cyan);
    {
        KnobStyle k;
        k.arc = col::cyan;
        b.knob(kFrequency, 380, T + 250, 230, "", k, false, "32", "256");
        b.label(CRect(340, B - 52, 420, B - 30), "Hz", 15.0, col::label);
        b.label(CRect(140, B - 30, 620, B - 10), "harmonics start here: the bass under it is what gets reinforced", 11.0, col::dim);
    }
    b.panel(CRect(652, T, 1050, B), "INTENSITY", col::amber, 19.0);
    b.valueBox(kIntensity, CRect(781, T + 40, 921, T + 74), 17.0, col::amber);
    {
        FaderStyle fs;
        fs.glow = col::amber;
        const CRect f(822, T + 96, 872, B - 40);
        b.fader(kIntensity, f, fs);
        faderScale(b, f, kIntensityOff, 24.0, {{24, "+24"}, {12, "+12"}, {0, "0"}, {-12, "-12"}, {-24, "OFF"}});
    }
    b.panel(CRect(1062, T, 1558, B), "OUTPUT GAIN", col::cyan, 19.0);
    b.valueBox(kOutput, CRect(1240, T + 40, 1380, T + 74), 17.0, col::cyan);
    {
        FaderStyle fs;
        fs.glow = col::cyan;
        const CRect f(1285, T + 96, 1335, B - 150);
        b.fader(kOutput, f, fs);
        faderScale(b, f, kOutputOff, 0.0, {{0, "0"}, {-6, "-6"}, {-12, "-12"}, {-18, "-18"}, {-24, "-24"}, {-30, "-INF"}});
        b.panel(CRect(1150, B - 132, 1470, B - 20), "DRY BASS", col::cyan, 14.0);
        b.selector(kDryBass, CRect(1176, B - 92, 1444, B - 44), 2, 10.0, 15.0, col::cyan);
    }

    // ================= row 2: DRY BASS meter | ADDED HARMONICS meter | OUTPUT PEAK HOLD
    const double T2 = 784, B2 = Y1 - 150;
    b.panel(CRect(120, T2, 720, B2), "DRY BASS", col::cyan, 15.0);
    barMeter(b, kTDry, CRect(150, T2 + 46, 690, T2 + 80), false);
    b.panel(CRect(732, T2, 1332, B2), "ADDED HARMONICS", col::amber, 15.0);
    barMeter(b, kTHarm, CRect(762, T2 + 46, 1302, T2 + 80), true);
    b.panel(CRect(1344, T2, 1558, B2), "OUTPUT PEAK HOLD", col::cyan, 13.0);
    b.readout(CRect(1364, T2 + 40, 1538, T2 + 74), [](UiContext& u) {
        const float h = u.tele(kTHold);
        char s[32];
        if (h < -200.0f) std::snprintf(s, sizeof s, "-INF dB");
        else std::snprintf(s, sizeof s, "%+.1f dB", h);
        return std::string(s);
    }, 16.0, col::cyan, true);
    b.live(CRect(1364, T2 + 84, 1392, T2 + 112), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    {
        auto* rs = new Button(CRect(1400, T2 + 82, 1538, T2 + 114), b.ctx, Button::Mode::Local, -1, 0, "CLIP RESET", 12.0, col::cyan);
        UiContext* c = &b.ctx;
        rs->onPress = [c] { c->action(1); };
        b.add(rs);
    }

    // ================= MASTER BYPASS
    b.toggle(kBypass, CRect(720, B2 + 14, 958, B2 + 68), "MASTER BYPASS", 15.0, col::cyan);
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::bassbeacon

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM BassBeacon";
        i.category = "Fx|EQ";
        const uint32_t p[4] = {0x48454D52, 0x4242434E, 0x3C91E5A7, 0x00000001}, c[4] = {0x48454D52, 0x4242434E, 0x3C91E5A7, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::bassbeacon::params();
        i.presets = hem::bassbeacon::presets();
        i.makeEngine = [] { return std::make_unique<hem::bassbeacon::BassBeaconEngine>(); };
        i.buildUi = &hem::bassbeacon::buildUi;
        i.help = {
            "BASSBEACON  -  makes bass and 808s heard on phones, laptops and small speakers by adding their harmonics.",
            "Starts neutral: INTENSITY at the bottom (OFF) adds nothing.",
            "FREQUENCY: the bass under this is reinforced (80 Hz suits most 808s; 100-120 Hz for bass guitar).",
            "INTENSITY: how loud the added harmonics are. 0 dB = as loud as the bass itself; -6 to +4 is the usual range.",
            "DRY BASS IN = keep the real bass and add the harmonics. OUT = take the deep bass away (clears room in a mix,",
            "      or tests how it sounds on a phone): the harmonics alone carry it.",
            "OUTPUT GAIN: level out (bring it down a little when INTENSITY is up).",
            "Meters: DRY BASS = the bass band, ADDED HARMONICS = what is added. OUTPUT PEAK HOLD = loudest peak so far;",
            "      the red lamp lights over 0 dBFS. CLIP RESET clears both. MASTER BYPASS = the untouched sound. No delay.",
        };
        using namespace hem::bassbeacon;
        i.testSetup = {{kIntensity, 0.0}, {kOutput, -3.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM BassBeacon", 0x48454D52, 0x4242434E, 0x3C91E5A7, 0x00000001, 0x48454D52, 0x4242434E, 0x3C91E5A7, 0x00000002, "Fx|EQ")
