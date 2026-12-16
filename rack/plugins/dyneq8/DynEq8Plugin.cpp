// HEM Dynamic EQ 8 - plugin definition: ids, faceplate (Plate Vault "HEM DYNAMIC EQ 8"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq8Engine.h"
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::dyneq8 {
namespace {

const CColor kBandCol[8] = {{235, 60, 50, 255}, {255, 120, 30, 255}, {255, 180, 30, 255}, {220, 220, 40, 255},
                            {60, 210, 90, 255}, {0, 200, 230, 255}, {40, 140, 255, 255}, {170, 90, 240, 255}};

double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
double curveDb(UiContext& u, double f, bool live) {
    if (u.plain(kBypass) > 0.5) return 0.0;
    double db = u.plain(kInput) + u.plain(kOutput);
    for (int b = 0; b < 8; ++b) {
        if (u.plain(bandOn(b)) < 0.5) continue;
        hem::eqs::BandSpec s;
        s.shape = hem::eqs::kBell;
        s.f = u.plain(bandFreq(b));
        s.q = u.plain(bandQ(b));
        s.g = u.plain(bandGain(b)) + (live ? u.tele(kTDyn0 + b) : 0.0);
        db += hem::eqs::bandDb(hem::eqs::design(s, rate(u)), f, rate(u));
    }
    return db;
}

void meterColumn(UiBuilder& b, double x0, double x1, double top, double bot, bool out) {
    b.panel(CRect(x0, top, x1, bot), out ? "OUTPUT" : "INPUT", col::cyan, 17.0);
    MeterStyle ms;
    ms.dbMin = -48;
    ms.dbMax = 0;
    ms.segments = 26;
    ms.holdSlot = out ? kTOutHold : kTInHold;
    const double mx = x0 + 22, mt = top + 46, mb = top + 330;
    b.meter(out ? kTOutL : kTInL, CRect(mx, mt, mx + 16, mb), ms);
    b.meter(out ? kTOutR : kTInR, CRect(mx + 20, mt, mx + 36, mb), ms);
    b.meterScale(CRect(mx, mt, mx + 36, mb), ms, {0, -3, -6, -9, -12, -18, -24, -30, -36, -42, -48}, true, 11.0);
    b.readout(CRect(x0 + 8, mb + 8, x1 - 8, mb + 34), [out](UiContext& c) { return hem::eqs::ui::fmtDb(c.tele(out ? kTOutHold : kTInHold)); }, 12.0);
    FaderStyle fs;
    fs.glow = col::cyan;
    fs.zeroFrac = 24.0 / 36.0;
    const double cx = (x0 + x1) / 2;
    b.fader(out ? kOutput : kInput, CRect(cx - 22, mb + 48, cx + 22, bot - (out ? 150 : 48)), fs);
    b.valueBox(out ? kOutput : kInput, CRect(x0 + 10, bot - (out ? 144 : 42), x1 - 10, bot - (out ? 116 : 14)), 12.5);
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("HEM DYNAMIC EQ 8", "8-BAND DYNAMIC EQUALIZER", "PER-BAND THRESHOLD + RATIO  -  PEAK / RMS / EXTERNAL KEY");

    const double top = 246, bot = Y1 - 74;
    b.toolBar(CRect(262, top, 1416, top + 40));
    meterColumn(b, 120, 250, top, bot, false);
    meterColumn(b, 1428, 1558, top, bot, true);
    b.toggle(kActive, CRect(1440, bot - 104, 1546, bot - 64), "ACTIVE", 14.0, col::cyan);
    b.toggle(kBypass, CRect(1440, bot - 54, 1546, bot - 14), "BYPASS", 14.0, col::amber);

    hem::eqs::ui::GraphConfig g;
    g.dbTop = 18.0;
    g.dbBottom = -18.0;
    g.marks = {18, 15, 12, 9, 6, 3, 0, -3, -6, -9, -12, -15, -18};
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return curveDb(u, f, false); };
    g.live = [](UiContext& u, double f) { return u.plain(kActive) > 0.5 ? curveDb(u, f, true) : -1000.0; };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        for (int k = 0; k < 8; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = u.plain(bandFreq(k));
            n.db = u.plain(bandGain(k)) + u.tele(kTDyn0 + k);
            n.col = kBandCol[k];
            n.fParam = bandFreq(k);
            n.gParam = bandGain(k);
            n.qParam = bandQ(k);
            n.label = std::to_string(k + 1);
            n.on = u.plain(bandOn(k)) > 0.5;
            v.push_back(n);
        }
        return v;
    };
    g.key = [](UiContext& u) {
        double k = hem::eqs::ui::paramKey(u);
        for (int i = 0; i < 8; ++i) k += std::round(u.tele(kTDyn0 + i) * 20.0) * (i + 3);
        return k;
    };
    b.add(new hem::eqs::ui::EqGraph(CRect(262, top + 50, 1416, top + 360), b.ctx, g));

    // ================= eight band strips
    const double sT = top + 372, sB = bot - 66;
    const double bw = (1416.0 - 262.0 - 7 * 6.0) / 8.0;
    for (int i = 0; i < 8; ++i) {
        const double x0 = 262 + i * (bw + 6), x1 = x0 + bw;
        const CColor kc = kBandCol[i];
        b.panel(CRect(x0, sT, x1, sB), "", kc);
        b.power(bandOn(i), x0 + 24, sT + 22, 26, col::cyan);
        b.label(CRect(x0 + 40, sT + 8, x1 - 6, sT + 36), "B" + std::to_string(i + 1), 18.0, kc);
        const int ps[5] = {bandFreq(i), bandGain(i), bandQ(i), bandThr(i), bandRatio(i)};
        const char* names[5] = {"FREQ", "GAIN", "Q", "THRESH", "RATIO"};
        const double rowH = (sB - sT - 46) / 5.0;
        for (int k = 0; k < 5; ++k) {
            const double cy = sT + 46 + rowH * (k + 0.5);
            KnobStyle ks;
            ks.arc = k == 1 ? col::amber : kc;
            ks.bipolar = k == 1;
            ks.ticks = false;
            b.knob(ps[k], x0 + 28, cy + 4, 34, "", ks, false, "", "");
            b.label(CRect(x0 + 50, cy - 22, x1 - 4, cy - 4), names[k], 12.0, col::label);
            b.valueBox(ps[k], CRect(x0 + 50, cy - 2, x1 - 6, cy + 22), 11.5);
        }
    }

    // ================= globals: MODE  DETECT  ATTACK  RELEASE  KNEE
    const double gT = sB + 8, gB = bot;
    b.panel(CRect(262, gT, 1416, gB), "", col::cyan);
    const double gy = (gT + gB) / 2;
    b.label(CRect(272, gy - 12, 340, gy + 12), "MODE:", 14.0, col::label);
    b.stepper(kMode, CRect(342, gy - 17, 512, gy + 17), 13.0);
    b.label(CRect(524, gy - 12, 606, gy + 12), "DETECT:", 14.0, col::label);
    b.stepper(kDetect, CRect(608, gy - 17, 762, gy + 17), 13.0);
    b.live(CRect(766, gy - 8, 782, gy + 8), [](CDrawContext* c, const CRect& r, UiContext& u) {
        hem::rack::skin::led(c, u, r, col::amber, u.tele(kTKey) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTKey)); });
    KnobStyle gk;
    gk.arc = col::cyan;
    gk.ticks = false;
    const auto gknob = [&](int p, double x, const char* name) {
        b.label(CRect(x, gy - 12, x + 86, gy + 12), name, 14.0, col::label);
        b.knob(p, x + 106, gy, 36, "", gk, false, "", "");
        b.valueBox(p, CRect(x + 128, gy - 14, x + 210, gy + 14), 12.0);
    };
    gknob(kAttack, 790, "ATTACK:");
    gknob(kRelease, 1000, "RELEASE:");
    gknob(kKnee, 1200, "KNEE:");

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::dyneq8

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Dynamic EQ 8";
        i.category = "Fx|EQ|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x44455138, 0x8E40F372, 0x00000001}, c[4] = {0x48454D52, 0x44455138, 0x8E40F372, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::dyneq8::params();
        i.presets = hem::dyneq8::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::dyneq8::DynEq8Engine>(); };
        i.buildUi = &hem::dyneq8::buildUi;
        i.help = {
            "DYNAMIC EQ 8  -  eight EQ bands, each with its own threshold and ratio.",
            "A band only works while its range is louder than its THRESH (starts at 0 = never). RATIO = how hard.",
            "B1-B8: power = band on / off, FREQ = where, GAIN = a fixed boost / cut (starts at 0), Q = how wide.",
            "MODE: DOWNWARD = the band cuts while too loud (tames harsh / boomy spots). UPWARD = it lifts (max 6 dB).",
            "DETECT: PEAK (fast, follows hits), RMS (smooth, follows the body), EXT KEY (listens to the side-chain:",
            "      route a vocal to the side-chain and the band ducks only while the singer sings; the dot lights).",
            "ATTACK / RELEASE: how fast the bands grab and let go. KNEE: 0 = hard, up to 12 dB = a gentle start.",
            "INPUT / OUTPUT faders: level in and out (meters show peak, held numbers below).",
            "ACTIVE: off = the GAIN knobs only (plain EQ). BYPASS: hear the dry sound.",
            "UNDO / REDO / SIZE / HELP on top. Screen: drag a dot for FREQ + GAIN, wheel for Q, double-click = GAIN 0.",
            "Click this page to close it.",
        };
        using namespace hem::dyneq8;
        // every band armed on the test signal and lifted 6 dB, so all FREQ / Q / THRESH / RATIO / ON move the sound
        i.testSetup = {{kAttack, 5.0}, {kRelease, 50.0}, {kKnee, 6.0}};
        for (int k = 0; k < 8; ++k) {
            i.testSetup.push_back({bandGain(k), 6.0});
            i.testSetup.push_back({bandThr(k), -30.0 + 2.0 * k});
            i.testSetup.push_back({bandRatio(k), 4.0});
        }
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Dynamic EQ 8", 0x48454D52, 0x44455138, 0x8E40F372, 0x00000001, 0x48454D52, 0x44455138, 0x8E40F372, 0x00000002, "Fx|EQ|Dynamics")
