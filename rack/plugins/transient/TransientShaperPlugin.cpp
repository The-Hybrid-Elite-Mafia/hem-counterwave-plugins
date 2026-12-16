// HEM Transient Shaper - plugin definition: ids and faceplate (Plate Vault "HEM Elite Rack - Transient Shaper").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TransientEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::trans {
namespace {

std::string fmtDb(float db) {
    if (db < -99.0f) return "-inf dB";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("TRANSIENT SHAPER", "ATTACK  -  SUSTAIN  -  LEVEL-INDEPENDENT", "INTERNAL / SIDE-CHAIN DETECTION  -  DETECTOR HPF");

    // ---- IN / OUT meters (full height of rows A + B)
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 0;
    ms.segments = 30;
    const double mTop = 250, mBot = 752;
    for (int s = 0; s < 2; ++s) {
        const double x0 = s == 0 ? 120 : 1438, x1 = x0 + 120;
        b.panel(CRect(x0, mTop, x1, mBot), s == 0 ? "IN" : "OUT", col::cyan, 20.0);
        ms.holdSlot = s == 0 ? kTInHold : kTOutHold;
        const CRect m(x0 + 20, mTop + 50, x0 + 38, mBot - 50);
        b.meter(s == 0 ? kTInL : kTOutL, m, ms);
        b.meter(s == 0 ? kTInR : kTOutR, CRect(m.right + 4, m.top, m.right + 22, m.bottom), ms);
        b.meterScale(CRect(m.left, m.top, m.right + 22, m.bottom), ms, {0, -3, -6, -9, -12, -18, -24, -30, -36, -42, -48, -60}, true, 12.0);
        b.readout(CRect(x0 + 8, mBot - 42, x1 - 8, mBot - 12), [s](UiContext& c) { return fmtDb(c.tele(s == 0 ? kTInHold : kTOutHold)); }, 13.0);
    }

    // ---- VU needles
    NeedleStyle vu;
    vu.dbMin = -20.0;
    vu.dbMax = 3.0;
    vu.redFrom = 0.0;
    vu.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    vu.title = "VU   INPUT";
    b.needle(kTInVu, CRect(262, 250, 786, 480), vu);
    vu.title = "VU   OUTPUT";
    b.needle(kTOutVu, CRect(890, 250, 1416, 480), vu);
    b.paint(CRect(792, 250, 884, 480), [](CDrawContext* c, const CRect& r) { recess(c, CRect(r.left + 4, r.top + 70, r.right - 4, r.bottom - 50), 8.0); });
    b.label(CRect(792, 330, 884, 350), "SHAPE", 12.0, col::dim);
    b.readout(CRect(796, 352, 880, 384), [](UiContext& c) {
        char s[24];
        std::snprintf(s, sizeof s, "%+.1f", static_cast<double>(c.tele(kTGain)));
        return std::string(s);
    }, 17.0, col::amber, false);
    b.label(CRect(792, 384, 884, 402), "dB", 12.0, col::dim);

    // ---- the five knobs
    b.panel(CRect(250, 492, 1426, 752), "");
    const double ky = 612, kd = 112;
    KnobStyle bi;
    bi.bipolar = true;
    KnobStyle ks;
    const double xs[5] = {367, 602, 837, 1072, 1307};
    b.knob(kAttack, xs[0], ky, kd, "ATTACK", bi, true, "-40", "+40");
    b.knob(kSustain, xs[1], ky, kd, "SUSTAIN", bi, true, "-40", "+40");
    b.knob(kSensitivity, xs[2], ky, kd, "SENSITIVITY", ks, true, "0", "100");
    KnobStyle wd = bi; // 100 % (unchanged) is straight up
    wd.arc = col::cyan;
    b.knob(kWidth, xs[3], ky, kd, "WIDTH", wd, true, "0", "200");
    b.knob(kMix, xs[4], ky, kd, "MIX", ks, true, "0", "100");

    // ---- mode / transient response / detection
    const double r3 = 764, r3b = 900;
    b.panel(CRect(120, r3, 520, r3b), "MODE", col::cyan, 17.0);
    b.selector(kMode, CRect(140, r3 + 60, 500, r3 + 108), 3, 12.0, 15.0, col::cyan);

    b.panel(CRect(530, r3, 1060, r3b), "TRANSIENT RESPONSE", col::cyan, 17.0);
    b.live(CRect(550, r3 + 48, 1040, r3 + 96), [](CDrawContext* c, const CRect& r, UiContext& u) {
        recess(c, r, 4.0);
        const CRect in = CRect(r).inset(6, 6);
        const int seg = 40;
        const double w = in.getWidth() / seg;
        const double g = u.tele(kTGain), h = u.tele(kTGainHold);
        for (int i = 0; i < seg; ++i) {
            const double lo = -40.0 + 80.0 * i / seg, hi = -40.0 + 80.0 * (i + 1) / seg;
            const bool neg = hi <= 0.0;
            const bool lit = neg ? (g < 0.0 && g <= hi) : (g > 0.0 && g >= lo);
            const CColor k = neg ? col::cyan : col::amber;
            c->setFillColor(lit ? k : col::alpha(k, 28));
            c->drawRect(CRect(in.left + i * w + 1, in.top, in.left + (i + 1) * w - 1, in.bottom), kDrawFilled);
        }
        const double hx = in.left + in.getWidth() * (std::clamp(h, -40.0, 40.0) + 40.0) / 80.0;
        c->setFillColor(col::label);
        c->drawRect(CRect(hx - 1.5, in.top - 2, hx + 1.5, in.bottom + 2), kDrawFilled);
        c->setFillColor(CColor(220, 226, 236, 200));
        c->drawRect(CRect(in.getCenter().x - 1, in.top - 4, in.getCenter().x + 1, in.bottom + 4), kDrawFilled);
    }, [](UiContext& u) { return std::round(u.tele(kTGain) * 4.0) * 1000.0 + std::round(u.tele(kTGainHold) * 4.0); });
    b.paint(CRect(532, r3 + 98, 1058, r3 + 132), [](CDrawContext* c, const CRect& r) {
        const CRect in(556, r.top, 1034, r.bottom); // the meter's segment area
        for (int d = -40; d <= 40; d += 10) {
            const double x = in.left + in.getWidth() * (d + 40) / 80.0;
            plainText(c, CRect(x - 20, r.top, x + 20, r.top + 16), d > 0 ? "+" + std::to_string(d) : std::to_string(d), 12.0, col::label, kCenterText, false);
        }
        plainText(c, CRect(r.left, r.top + 16, r.right, r.bottom), "dB", 12.0, col::dim, kCenterText, false);
    });

    b.panel(CRect(1070, r3, 1558, r3b), "DETECTION", col::cyan, 17.0);
    b.select(kDetection, kInt, CRect(1088, r3 + 60, 1168, r3 + 104), "INT", 15.0, col::cyan);
    b.select(kDetection, kExt, CRect(1178, r3 + 60, 1258, r3 + 104), "EXT", 15.0, col::cyan);
    b.toggle(kHpf, CRect(1268, r3 + 60, 1348, r3 + 104), "HPF", 15.0, col::amber);
    KnobStyle hk;
    hk.tickCount = 6;
    b.knob(kHpfFreq, 1440, r3 + 82, 58, "", hk, false, "20", "400");
    b.label(CRect(1380, r3 + 116, 1500, r3 + 134), "HPF FREQ (Hz)", 11.5, col::label);
    b.valueBox(kHpfFreq, CRect(1480, r3 + 66, 1550, r3 + 92), 12.5);
    b.readout(CRect(1090, r3 + 108, 1350, r3 + 132), [](UiContext& c) {
        if (c.plain(kDetection) < 0.5) return std::string("detector: this track");
        return c.tele(kTExtActive) > 0.5f ? std::string("detector: side-chain") : std::string("EXT: no side-chain signal");
    }, 11.5, col::dim, false);

    // ---- studio bar
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
}

} // namespace
} // namespace hem::trans

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Transient Shaper";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x54524E53, 0x7A3E9C14, 0x00000001}, c[4] = {0x48454D52, 0x54524E53, 0x7A3E9C14, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::trans::params();
        i.presets = hem::trans::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::trans::TransientEngine>(); };
        i.buildUi = &hem::trans::buildUi;
        using namespace hem::trans;
        // shape something so SENSITIVITY / MODE / HPF have an effect to change
        i.testSetup = {{kAttack, 12.0}, {kSustain, -12.0}, {kHpf, 1.0}};
        // proven by the engine tests instead (trans_external_detection): EXT listens to the side-chain, which the
        // generic test leaves silent, so EXT falls back to the track itself = the same sound as INT
        i.testSkip = {kDetection};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Transient Shaper", 0x48454D52, 0x54524E53, 0x7A3E9C14, 0x00000001, 0x48454D52, 0x54524E53, 0x7A3E9C14, 0x00000002,
                 "Fx|Dynamics")
