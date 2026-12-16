// HEM EQ 6-Band - plugin definition: ids, faceplate (Plate Vault "EQ 6-BAND" on the blank crown frame), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Eq6BandEngine.h"
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::eq6 {
namespace {

const CColor kBandCol[6] = {{235, 60, 50, 255}, {255, 140, 0, 255}, {240, 210, 30, 255}, {40, 200, 80, 255}, {30, 150, 255, 255}, {170, 90, 240, 255}};

Settings fromCtx(UiContext& u) {
    Settings s;
    for (int b = 0; b < 6; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        s.type[i] = static_cast<int>(std::lround(u.plain(bandType(b))));
        s.f[i] = u.plain(bandFreq(b));
        s.g[i] = u.plain(bandGain(b));
        s.q[i] = u.plain(bandQ(b));
    }
    s.hpOn = u.plain(kHpOn) > 0.5;
    s.hpF = u.plain(kHpFreq);
    s.hpSlope = static_cast<int>(std::lround(u.plain(kHpSlope)));
    s.lpOn = u.plain(kLpOn) > 0.5;
    s.lpF = u.plain(kLpFreq);
    s.lpSlope = static_cast<int>(std::lround(u.plain(kLpSlope)));
    s.mode = static_cast<int>(std::lround(u.plain(kMode)));
    s.shelf = static_cast<int>(std::lround(u.plain(kShelfSlope)));
    return s;
}
double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
double curveDb(UiContext& u, double f, bool live) {
    if (u.plain(kPower) < 0.5) return 0.0;
    const Settings s = fromCtx(u);
    std::array<double, 6> eff = s.g;
    if (live)
        for (int b = 0; b < 6; ++b) eff[static_cast<std::size_t>(b)] = u.tele(kTEff0 + b);
    const auto sp = specs(s, eff);
    double db = 0.0;
    for (const auto& x : sp) db += hem::eqs::bandDb(hem::eqs::design(x, rate(u)), f, rate(u));
    return db;
}

void buildUi(UiBuilder& b) {
    b.height(1280);
    const double Y1 = b.y1();
    b.title("EQ 6-BAND", "SIX-BAND PRECISION EQUALIZER", "PARAMETRIC / GRAPHIC / DYNAMIC / LINEAR PHASE  -  HPF / LPF  -  A/B");

    // ================= row A: EQ power + A/B/COPY/PASTE/RESET | the curve
    const double aT = 246, aB = 640;
    b.panel(CRect(120, aT, 300, aB), "EQ", col::amber, 18.0);
    b.power(kPower, 210, aT + 78, 58, col::cyan);
    b.label(CRect(130, aT + 112, 290, aT + 134), "POWER", 13.0, col::label);
    hem::eqs::ui::abButtons(b, CRect(136, aT + 150, 206, aT + 196), CRect(214, aT + 150, 284, aT + 196), 18.0);
    hem::eqs::ui::copyPaste(b, CRect(136, aT + 212, 284, aT + 254), CRect(136, aT + 266, 284, aT + 308));
    hem::eqs::ui::resetButton(b, CRect(136, aT + 320, 284, aT + 362));

    hem::eqs::ui::GraphConfig g;
    g.title = "EQ 6-BAND  -  FREQUENCY RESPONSE";
    g.dbTop = 18.0;
    g.dbBottom = -24.0;
    g.marks = {18, 12, 6, 0, -6, -12, -18, -24};
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return curveDb(u, f, false); };
    g.live = [](UiContext& u, double f) { return std::lround(u.plain(kMode)) == kDynamic ? curveDb(u, f, true) : -1000.0; };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        for (int k = 0; k < 6; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = u.plain(bandFreq(k));
            n.db = u.plain(bandGain(k));
            n.col = kBandCol[k];
            n.fParam = bandFreq(k);
            n.gParam = bandGain(k);
            n.qParam = bandQ(k);
            n.label = std::to_string(k + 1);
            n.on = u.plain(kPower) > 0.5;
            v.push_back(n);
        }
        return v;
    };
    g.key = [](UiContext& u) {
        double k = hem::eqs::ui::paramKey(u);
        for (int i = 0; i < 6; ++i) k += u.tele(kTEff0 + i) * (i + 3);
        return k;
    };
    b.add(new hem::eqs::ui::EqGraph(CRect(312, aT, 1558, aB), b.ctx, g));

    // ================= row B: HPF | six bands | LPF
    const double bT = 652, bB = 1010;
    const auto filterPanel = [&](double x0, double x1, const char* name, int on, int freq, int slope, const char* lo, const char* hi) {
        b.panel(CRect(x0, bT, x1, bB), name, col::cyan, 18.0);
        const double cx = (x0 + x1) / 2;
        KnobStyle ks;
        ks.arc = col::cyan;
        b.knob(freq, cx, bT + 145, 84, "FREQ", ks, true, lo, hi);
        b.toggle(on, CRect(x0 + 22, bT + 246, x1 - 22, bT + 284), "ON / OFF", 14.0, col::amber);
        b.label(CRect(x0 + 10, bT + 292, x1 - 10, bT + 310), "SLOPE", 12.5, col::label);
        b.stepper(slope, CRect(x0 + 12, bT + 312, x1 - 12, bT + 346), 13.0);
    };
    filterPanel(120, 300, "HPF", kHpOn, kHpFreq, kHpSlope, "20", "1K");
    filterPanel(1378, 1558, "LPF", kLpOn, kLpFreq, kLpSlope, "1K", "20K");
    const double bw = (1366.0 - 312.0 - 5 * 10.0) / 6.0;
    static const char* kMin[6] = {"20", "60", "200", "500", "2K", "5K"};
    static const char* kMax[6] = {"200", "500", "2K", "5K", "10K", "20K"};
    for (int i = 0; i < 6; ++i) {
        const double x0 = 312 + i * (bw + 10), x1 = x0 + bw, cx = (x0 + x1) / 2;
        const CColor kc = kBandCol[i];
        b.panel(CRect(x0, bT, x1, bB), "", col::cyan);
        b.paint(CRect(x0 + 10, bT + 10, x1 - 10, bT + 42), [i, kc](CDrawContext* c, const CRect& r) {
            c->setDrawMode(kAntiAliasing | kNonIntegralMode);
            c->setFillColor(col::alpha(kc, 40));
            c->drawRect(r, kDrawFilled);
            const CRect badge(r.left + 4, r.top + 4, r.left + 28, r.bottom - 4);
            c->setFillColor(kc);
            c->drawRect(badge, kDrawFilled);
            plainText(c, badge, std::to_string(i + 1), 16.0, CColor(12, 12, 16, 255));
            glowText(c, CRect(badge.right + 8, r.top, r.right, r.bottom), "BAND " + std::to_string(i + 1), 16.0, kc, kLeftText);
        });
        b.stepper(bandType(i), CRect(x0 + 8, bT + 50, x1 - 8, bT + 82), 12.5);
        KnobStyle kf;
        kf.arc = kc;
        b.knob(bandFreq(i), cx, bT + 160, 70, "FREQ", kf, true, kMin[i], kMax[i]);
        KnobStyle kg;
        kg.arc = kc;
        kg.bipolar = true;
        const double sy = bT + 288, sd = 46;
        b.knob(bandGain(i), x0 + bw * 0.28, sy, sd, "GAIN", kg, false, "-18", "+18");
        b.knob(bandQ(i), x0 + bw * 0.72, sy, sd, "Q", kf, false, "0.1", "10");
        b.valueBox(bandGain(i), CRect(x0 + bw * 0.28 - 38, sy + 32, x0 + bw * 0.28 + 38, sy + 58), 12.5);
        b.valueBox(bandQ(i), CRect(x0 + bw * 0.72 - 34, sy + 32, x0 + bw * 0.72 + 34, sy + 58), 12.5);
    }

    // ================= row C: MODE | SLOPE
    const double cT = 1022, cB = 1100;
    b.panel(CRect(120, cT, 900, cB), "", col::cyan);
    b.label(CRect(130, cT + 8, 230, cB - 8), "MODE", 17.0, col::cyan);
    b.selector(kMode, CRect(240, cT + 16, 890, cB - 16), 4, 8.0, 14.0, col::cyan);
    b.panel(CRect(910, cT, 1558, cB), "", col::amber);
    b.label(CRect(920, cT + 8, 1060, cB - 8), "SHELF SLOPE", 15.0, col::amber);
    b.selector(kShelfSlope, CRect(1068, cT + 16, 1548, cB - 16), 4, 8.0, 14.0, col::amber);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::eq6

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM EQ 6-Band";
        i.category = "Fx|EQ";
        const uint32_t p[4] = {0x48454D52, 0x45513642, 0x3C71A9D4, 0x00000001}, c[4] = {0x48454D52, 0x45513642, 0x3C71A9D4, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::eq6::params();
        i.presets = hem::eq6::presets();
        i.makeEngine = [] { return std::make_unique<hem::eq6::Eq6BandEngine>(); };
        i.buildUi = &hem::eq6::buildUi;
        i.help = {
            "EQ 6-BAND  -  six bands of tone shaping plus high-pass and low-pass filters.",
            "EQ (power): the whole EQ on / off. A / B: two complete settings to compare. COPY / PASTE: copy this EQ",
            "      and paste it into another copy of the plugin. RESET: everything back to the start.",
            "BAND 1-6: the button on top picks the shape (BELL, LOW SHELF, HIGH SHELF, NOTCH). FREQ picks where,",
            "      GAIN how much (+ boost, - cut, 0 = nothing), Q how wide (low Q = wide and gentle, high Q = narrow).",
            "      Every band starts at 0 dB, so the EQ does nothing until you move a GAIN.",
            "The screen: drag a numbered dot to move FREQ and GAIN together, roll the mouse wheel on it for Q,",
            "      double-click it to put the GAIN back to 0. The blue fill is the live sound (spectrum).",
            "HPF / LPF: cut the lows (HPF) or the highs (LPF). Press ON / OFF, set FREQ, pick the SLOPE (6-24 dB/Oct).",
            "MODE: PARAMETRIC = exact. GRAPHIC = wide for small moves, narrow for big ones (musical). DYNAMIC = each",
            "      band only works when its range is loud (a cut that only bites on the harsh notes). LINEAR = no phase",
            "      shift at all (mastering; adds about 50 ms delay that your DAW makes up for).",
            "SHELF SLOPE: how steep the shelves are (6 dB gentle .. 24 dB steep).",
            "Click this page to close it.",
        };
        using namespace hem::eq6;
        // every band up 6 dB and both filters on at 12 dB/oct, so each FREQ / Q / TYPE / filter control is audible
        for (int k = 0; k < 6; ++k) i.testSetup.push_back({bandGain(k), 6.0});
        i.testSetup.push_back({kHpOn, 1});
        i.testSetup.push_back({kHpSlope, 1});
        i.testSetup.push_back({kHpFreq, 60});
        i.testSetup.push_back({kLpOn, 1});
        i.testSetup.push_back({kLpSlope, 1});
        i.testSetup.push_back({kLpFreq, 12000});
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM EQ 6-Band", 0x48454D52, 0x45513642, 0x3C71A9D4, 0x00000001, 0x48454D52, 0x45513642, 0x3C71A9D4, 0x00000002, "Fx|EQ")
