// HEM LeadSuite - plugin definition: ids, faceplate (Plate Vault "LEAD SUITE"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EqGraphUi.h"
#include "LeadSuiteEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::lead {
namespace {

const CColor kBandCol[kBands] = {col::amber, col::cyan, col::cyan, col::cyan, col::amber};
const char* kBandName[kBands] = {"LF", "LMF", "MF", "HMF", "HF"};

double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
double curveDb(UiContext& u, double f) {
    double db = 0.0;
    for (int b = 0; b < kBands; ++b) {
        if (u.plain(bandOn(b)) < 0.5 || std::fabs(u.plain(bandGain(b))) < 1e-9) continue;
        hem::eqs::BandSpec s;
        s.shape = b == 0 ? hem::eqs::kLowShelf : b == kBands - 1 ? hem::eqs::kHighShelf : hem::eqs::kBell;
        s.f = u.plain(bandFreq(b));
        s.g = u.plain(bandGain(b));
        s.q = u.plain(bandQ(b));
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
    const double mx = x0 + 22, mt = top + 46, mb = top + 420;
    b.meter(out ? kTOutL : kTInL, CRect(mx, mt, mx + 16, mb), ms);
    b.meter(out ? kTOutR : kTInR, CRect(mx + 20, mt, mx + 36, mb), ms);
    b.meterScale(CRect(mx, mt, mx + 36, mb), ms, {0, -3, -6, -9, -12, -18, -24, -30, -36, -42, -48}, true, 11.0);
    FaderStyle fs;
    fs.glow = col::cyan;
    fs.zeroFrac = 0.5;
    const double cx = (x0 + x1) / 2;
    const double fb = bot - (out ? 120 : 48);
    b.fader(out ? kOutput : kInput, CRect(cx - 22, mb + 24, cx + 22, fb), fs);
    b.valueBox(out ? kOutput : kInput, CRect(x0 + 10, fb + 6, x1 - 10, fb + 34), 12.5);
}

void buildUi(UiBuilder& b) {
    b.height(1300);
    const double Y1 = b.y1();
    b.title("HEM LEAD SUITE", "LEAD VOCAL CHANNEL STRIP", "GATE  -  COMPRESSOR  -  5-BAND EQ  -  DE-ESSER  -  SATURATION");
    const double top = 246, bot = Y1 - 74;
    meterColumn(b, 120, 250, top, bot, false);
    meterColumn(b, 1428, 1558, top, bot, true);
    b.toggle(kBypass, CRect(1440, bot - 54, 1546, bot - 14), "BYPASS", 14.0, col::amber);

    // ================= row 1: GATE | COMPRESSOR
    const double r1T = top, r1B = 560;
    b.panel(CRect(262, r1T, 582, r1B), "GATE", col::cyan, 16.0);
    KnobStyle gk;
    gk.arc = col::cyan;
    b.knob(kGateThr, 382, r1T + 112, 80, "THRESHOLD", gk, true, "OFF", "0");
    b.live(CRect(474, r1T + 70, 568, r1T + 150), [](CDrawContext* c, const CRect& r, UiContext& u) {
        const bool on = u.plain(kGateThr) > kGateOff + 0.01;
        const bool open = !on || u.tele(kTGate) > -6.0f;
        skin::led(c, u, CRect(r.left + 32, r.top + 4, r.left + 62, r.top + 34), on ? col::cyan : col::dim, on && open);
        plainText(c, CRect(r.left, r.top + 40, r.right, r.top + 58), !on ? "OFF" : open ? "OPEN" : "CLOSED", 12.0, on ? col::cyan : col::dim,
                  kCenterText, false);
    }, [](UiContext& u) { return (u.tele(kTGate) > -6.0f ? 1.0 : 0.0) + u.norm(kGateThr) * 3.0; });
    const double gcy = r1T + 248;
    KnobStyle sk;
    sk.arc = col::cyan;
    const auto small = [&](int p, double cx, double cy, const char* lab, CColor c) {
        KnobStyle k = sk;
        k.arc = c;
        b.knob(p, cx, cy, 44, lab, k, false);
        b.valueBox(p, CRect(cx - 40, cy + 32, cx + 40, cy + 54), 12.0);
    };
    small(kGateAttack, 318, gcy, "ATTACK", col::cyan);
    small(kGateHold, 422, gcy, "HOLD", col::cyan);
    small(kGateRelease, 526, gcy, "RELEASE", col::cyan);

    b.panel(CRect(594, r1T, 1416, r1B), "COMPRESSOR", col::amber, 16.0);
    NeedleStyle gr;
    gr.dbMin = 0.0;
    gr.dbMax = 20.0;
    gr.reduction = true;
    gr.marks = {0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20};
    gr.title = "GR";
    b.needle(kTGr, CRect(612, r1T + 40, 912, r1B - 60), gr);
    b.readout(CRect(652, r1B - 52, 872, r1B - 20), [](UiContext& u) {
        char s[48];
        std::snprintf(s, sizeof s, "GR  %.1f dB", static_cast<double>(u.tele(kTGr)));
        return std::string(s);
    }, 14.0, col::amber);
    KnobStyle ck;
    ck.arc = col::amber;
    b.knob(kCompRatio, 1010, r1T + 120, 84, "RATIO", ck, true, "1.1", "12");
    b.knob(kCompThr, 1186, r1T + 120, 84, "THRESHOLD", ck, true, "-60", "0");
    small(kCompAttack, 1010, gcy + 4, "ATTACK", col::amber);
    small(kCompRelease, 1186, gcy + 4, "RELEASE", col::amber);
    b.label(CRect(1292, r1T + 50, 1400, r1T + 70), "KNEE", 13.0, col::label);
    b.selector(kCompKnee, CRect(1300, r1T + 76, 1392, r1T + 160), 1, 6.0, 13.0, col::amber);

    // ================= row 2: EQ graph + 5 bands
    const double r2T = 572, gB = 752, r2B = 950;
    hem::eqs::ui::GraphConfig g;
    g.title = "5-BAND EQ";
    g.dbTop = 15.0;
    g.dbBottom = -15.0;
    g.marks = {15, 10, 5, 0, -5, -10, -15};
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return curveDb(u, f); };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        for (int k = 0; k < kBands; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = u.plain(bandFreq(k));
            n.db = u.plain(bandGain(k));
            n.col = kBandCol[k];
            n.fParam = bandFreq(k);
            n.gParam = bandGain(k);
            n.qParam = bandQ(k);
            n.label = kBandName[k];
            n.on = u.plain(bandOn(k)) > 0.5;
            v.push_back(n);
        }
        return v;
    };
    g.key = [](UiContext& u) { return hem::eqs::ui::paramKey(u); };
    b.add(new hem::eqs::ui::EqGraph(CRect(262, r2T, 1416, gB), b.ctx, g));
    const double bw = (1416 - 262 - 4 * 10) / 5.0;
    for (int k = 0; k < kBands; ++k) {
        const double x0 = 262 + k * (bw + 10), x1 = x0 + bw;
        b.panel(CRect(x0, gB + 10, x1, r2B), "", kBandCol[k]);
        b.label(CRect(x0 + 12, gB + 20, x0 + 80, gB + 46), kBandName[k], 15.0, kBandCol[k], kLeftText, true);
        b.toggle(bandOn(k), CRect(x1 - 74, gB + 18, x1 - 12, gB + 46), "ON", 12.0, kBandCol[k]);
        const double cy = gB + 112, sp = bw / 3.0;
        KnobStyle bk;
        bk.arc = kBandCol[k];
        b.knob(bandFreq(k), x0 + sp * 0.5, cy, 40, "FREQ", bk, false);
        b.valueBox(bandFreq(k), CRect(x0 + sp * 0.5 - 36, cy + 28, x0 + sp * 0.5 + 36, cy + 50), 11.5);
        KnobStyle gk2 = bk;
        gk2.bipolar = true;
        b.knob(bandGain(k), x0 + sp * 1.5, cy, 40, "GAIN", gk2, false);
        b.valueBox(bandGain(k), CRect(x0 + sp * 1.5 - 36, cy + 28, x0 + sp * 1.5 + 36, cy + 50), 11.5);
        b.knob(bandQ(k), x0 + sp * 2.5, cy, 40, k == 0 || k == kBands - 1 ? "SLOPE" : "Q", bk, false);
        b.valueBox(bandQ(k), CRect(x0 + sp * 2.5 - 36, cy + 28, x0 + sp * 2.5 + 36, cy + 50), 11.5);
    }

    // ================= row 3: DE-ESSER | SATURATION
    const double r3T = 962, r3B = bot;
    const double kcy = r3T + 92;
    b.panel(CRect(262, r3T, 830, r3B), "DE-ESSER", col::cyan, 16.0);
    KnobStyle dk;
    dk.arc = col::cyan;
    b.knob(kDsFreq, 352, kcy, 58, "FREQ", dk, true, "6k", "12k");
    b.knob(kDsAmount, 500, kcy, 58, "AMOUNT", dk, true, "0", "100");
    MeterStyle dm;
    dm.dbMin = 0.0;
    dm.dbMax = 20.0;
    dm.reduction = true;
    dm.horizontal = true;
    b.label(CRect(600, r3T + 50, 810, r3T + 70), "REDUCTION", 12.0, col::label, kLeftText);
    b.meter(kTDs, CRect(600, r3T + 76, 810, r3T + 92), dm);
    b.readout(CRect(600, r3T + 102, 810, r3T + 130), [](UiContext& u) {
        char s[40];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTDs)));
        return std::string(s);
    }, 13.0, col::cyan);

    b.panel(CRect(842, r3T, 1416, r3B), "SATURATION", col::amber, 16.0);
    KnobStyle tk;
    tk.arc = col::amber;
    b.knob(kSatDrive, 932, kcy, 58, "DRIVE", tk, true, "0", "100");
    b.selector(kSatMode, CRect(1030, r3T + 50, 1400, r3T + 84), 4, 6.0, 13.0, col::amber);
    b.label(CRect(1030, r3T + 96, 1400, r3T + 114), "ADDED HARMONICS", 12.0, col::label, kLeftText);
    MeterStyle sm;
    sm.dbMin = -60.0;
    sm.dbMax = -6.0;
    sm.horizontal = true;
    b.meter(kTSat, CRect(1030, r3T + 118, 1400, r3T + 134), sm);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::lead

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM LeadSuite";
        i.category = "Fx|Channel Strip";
        const uint32_t p[4] = {0x48454D52, 0x4C454144, 0x3EA7C915, 0x00000001}, c[4] = {0x48454D52, 0x4C454144, 0x3EA7C915, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::lead::params();
        i.presets = hem::lead::presets();
        i.makeEngine = [] { return std::make_unique<hem::lead::LeadSuiteEngine>(); };
        i.buildUi = &hem::lead::buildUi;
        i.help = {
            "LEAD SUITE  -  a whole lead-vocal chain in one plugin, in this order: gate, compressor, EQ, de-esser, saturation.",
            "Everything starts neutral: your vocal passes unchanged until you turn something up.",
            "INPUT / OUTPUT faders: level in and out (+-24 dB). BYPASS: the untouched vocal.",
            "GATE: THRESHOLD all the way down = off. Turn it up until breaths and room noise between lines go quiet.",
            "      ATTACK = how fast it opens, HOLD = how long it stays open after you stop, RELEASE = how fast it closes.",
            "COMPRESSOR: lower THRESHOLD until the GR needle moves 3-6 dB on loud words. RATIO = how hard (2-4 is normal).",
            "      ATTACK (fast = catches the start of words), RELEASE (how fast it lets go), KNEE SOFT (smooth) or HARD.",
            "EQ: LF (low shelf), LMF / MF / HMF (bells), HF (high shelf). ON, FREQ, GAIN, Q (the shelves' SLOPE).",
            "      Drag the dots on the screen too: left / right = FREQ, up / down = GAIN, mouse wheel = Q.",
            "DE-ESSER: FREQ = where the 's' sounds live (6-12 kHz), AMOUNT = how much they get tamed. Watch REDUCTION.",
            "SATURATION: DRIVE adds warmth / grit. TAPE (soft, smooth top), TUBE (warm), ANALOG (gentle), SOLID (edgy).",
            "0.7 ms of delay (made up by your DAW). Click this page to close it.",
        };
        using namespace hem::lead;
        // every control audible on the test signal: compressor threshold inside the signal's peaks (so the knee
        // matters), every EQ band moved, de-esser triggering above 6 kHz, saturation on
        i.testSetup = {{kCompThr, -9.0}, {kCompRatio, 4.0}, {kCompKnee, kHard}, {kDsFreq, 6000.0}, {kDsAmount, 100.0}, {kSatDrive, 40.0}};
        for (int k = 0; k < kBands; ++k) i.testSetup.push_back({bandGain(k), 6.0});
        // the GATE only acts in the gaps between phrases (the generic test signal has none): THRESHOLD, ATTACK, HOLD
        // and RELEASE are proven by test_leadsuite "gate closes, holds and opens"
        i.testSkip = {kGateThr, kGateAttack, kGateHold, kGateRelease};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM LeadSuite", 0x48454D52, 0x4C454144, 0x3EA7C915, 0x00000001, 0x48454D52, 0x4C454144, 0x3EA7C915, 0x00000002,
                 "Fx|Channel Strip")
