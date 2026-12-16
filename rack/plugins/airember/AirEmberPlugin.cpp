// HEM AirEmber - plugin definition: ids, faceplate (Plate Vault "HEM AIREMBER"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AirEmberEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::airember {
namespace {

void vu(UiBuilder& b, int slot, const CRect& r, const char* title) {
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 6.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -5, -3, 0, 3, 6};
    v.title = title;
    b.needle(slot, r, v);
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("HEM AIREMBER", "HARMONIC PRESENCE ENHANCEMENT", "EXCITE  -  BLEND  -  VINTAGE NOISE & HUM");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row 1: INPUT | EXCITATION MIX | OUTPUT
    const double r1T = 298, r1B = 566, cy = r1T + 140;
    const auto big = [&](int p, double x0, double x1, const char* title, const char* sub, CColor c, bool bip, const char* lo, const char* hi) {
        b.panel(CRect(x0, r1T, x1, r1B), title, c, 17.0);
        b.label(CRect(x0, r1T + 34, x1, r1T + 52), sub, 12.0, col::label);
        KnobStyle k;
        k.arc = c;
        k.bipolar = bip;
        b.knob(p, (x0 + x1) / 2, cy, 132, "", k, true, lo, hi);
    };
    big(kInput, 120, 560, "INPUT", "GAIN (dB)", col::cyan, true, "-18", "+18");
    big(kAmount, 572, 1106, "EXCITATION MIX", "AMOUNT (0 - 10)", col::amber, false, "0", "10");
    big(kOutput, 1118, 1558, "OUTPUT", "GAIN (dB)", col::cyan, true, "-18", "+18");

    // ================= row 2: INPUT VU | VU SOURCE / CALIBRATION / CLIP | OUTPUT VU
    const double r2T = 578, r2B = 800;
    b.panel(CRect(120, r2T, 560, r2B), "INPUT", col::cyan, 15.0);
    vu(b, kTVuIn, CRect(150, r2T + 36, 530, r2B - 14), "VU");
    b.panel(CRect(1118, r2T, 1558, r2B), "OUTPUT", col::cyan, 15.0);
    vu(b, kTVuSrc, CRect(1148, r2T + 36, 1528, r2B - 14), "VU");
    b.panel(CRect(572, r2T, 1106, r2B), "VU SOURCE", col::cyan, 15.0);
    b.selector(kVuSource, CRect(600, r2T + 40, 1078, r2T + 74), 3, 8.0, 13.0, col::cyan);
    b.label(CRect(600, r2T + 90, 820, r2T + 108), "CALIBRATION  (0 VU = -18 dBFS +)", 11.0, col::label, kLeftText);
    b.stepper(kCalibration, CRect(600, r2T + 114, 800, r2T + 148), 13.0);
    b.label(CRect(880, r2T + 90, 1078, r2T + 108), "CLIP", 12.0, col::label);
    b.live(CRect(950, r2T + 112, 1008, r2T + 146), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, CRect(r.left + 12, r.top + 2, r.left + 44, r.top + 32), CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    {
        auto* rs = new Button(CRect(920, r2T + 156, 1038, r2T + 188), b.ctx, Button::Mode::Local, -1, 0, "CLIP RESET", 11.5, col::cyan);
        UiContext* c = &b.ctx;
        rs->onPress = [c] { c->action(1); };
        b.add(rs);
    }
    b.readout(CRect(600, r2T + 160, 900, r2T + 190), [](UiContext& u) {
        const char* n[3] = {"INPUT", "EXCITATION", "OUTPUT"};
        char s[64];
        std::snprintf(s, sizeof s, "RIGHT METER: %s", n[std::clamp(static_cast<int>(std::lround(u.plain(kVuSource))), 0, 2)]);
        return std::string(s);
    }, 11.0, col::label, false);

    // ================= row 3: ROUTING MODE | NOISE LEVEL | NOISE | HUM | MASTER BYPASS
    const double r3T = 812, r3B = Y1 - 74;
    b.panel(CRect(120, r3T, 660, r3B), "ROUTING MODE", col::cyan, 15.0);
    b.selector(kRouting, CRect(144, r3T + 70, 636, r3T + 126), 4, 10.0, 13.0, col::cyan);
    b.label(CRect(502, r3T + 132, 636, r3T + 150), "AUX", 11.0, col::dim);
    b.readout(CRect(144, r3B - 50, 636, r3B - 22), [](UiContext& u) {
        const char* d[4] = {"dry + excitation above 3 kHz", "warm even harmonics above 1.5 kHz", "bright odd harmonics above 5 kHz",
                            "excitation only (aux return)"};
        return std::string(d[std::clamp(static_cast<int>(std::lround(u.plain(kRouting))), 0, 3)]);
    }, 11.5, col::label, false);
    b.panel(CRect(672, r3T, 912, r3B), "NOISE LEVEL", col::amber, 15.0);
    {
        KnobStyle k;
        k.arc = col::amber;
        b.knob(kNoiseLevel, 792, r3T + 96, 64, "", k, true, "0", "10");
    }
    b.panel(CRect(924, r3T, 1100, r3B), "NOISE", col::amber, 15.0);
    b.toggle(kNoiseOn, CRect(952, r3T + 80, 1072, r3T + 122), "ON", 14.0, col::amber);
    b.panel(CRect(1112, r3T, 1300, r3B), "HUM", col::amber, 15.0);
    b.selector(kHum, CRect(1140, r3T + 40, 1272, r3B - 16), 1, 8.0, 12.5, col::amber);
    b.panel(CRect(1312, r3T, 1558, r3B), "MASTER BYPASS", col::cyan, 15.0);
    b.toggle(kBypass, CRect(1340, r3T + 60, 1530, r3T + 140), "MASTER BYPASS", 14.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::airember

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM AirEmber";
        i.category = "Fx|Distortion";
        const uint32_t p[4] = {0x48454D52, 0x41454D42, 0x6D2F18C3, 0x00000001}, c[4] = {0x48454D52, 0x41454D42, 0x6D2F18C3, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::airember::params();
        i.presets = hem::airember::presets();
        i.makeEngine = [] { return std::make_unique<hem::airember::AirEmberEngine>(); };
        i.buildUi = &hem::airember::buildUi;
        i.help = {
            "AIREMBER  -  adds harmonic sparkle and presence to the top end (an 'exciter'). Starts neutral: nothing changes.",
            "EXCITATION MIX 0-10: how much of the new harmonics is added. 3-5 is a nice start on a vocal.",
            "INPUT / OUTPUT: level in and out. ROUTING MODE:",
            "      TONE PASS = classic presence above 3 kHz,  BLEND A = warm and smooth (from 1.5 kHz),",
            "      BLEND B = bright air (from 5 kHz),  EFFECT ONLY = just the harmonics, for an aux / send return.",
            "VU meters: left = input, right = what VU SOURCE picks. CALIBRATION moves where 0 VU sits (-18 dBFS + this).",
            "CLIP lights if the output went over 0 dBFS; CLIP RESET clears it.",
            "NOISE ON + NOISE LEVEL adds vintage tape hiss. HUM 50 / 60 Hz adds old-gear mains hum (also set by NOISE LEVEL).",
            "MASTER BYPASS = the untouched sound. No delay added. Click this page to close it.",
        };
        using namespace hem::airember;
        i.testSetup = {{kAmount, 6.0}, {kNoiseLevel, 7.0}, {kNoiseOn, 1.0}, {kHum, kHum50}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM AirEmber", 0x48454D52, 0x41454D42, 0x6D2F18C3, 0x00000001, 0x48454D52, 0x41454D42, 0x6D2F18C3, 0x00000002, "Fx|Distortion")
