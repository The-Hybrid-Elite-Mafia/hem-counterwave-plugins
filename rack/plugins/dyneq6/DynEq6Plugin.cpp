// HEM Dynamic EQ 6-Band - plugin definition: ids, faceplate (Plate Vault "DYNAMIC EQ", six bands), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq6Engine.h"
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::dyneq6 {
namespace {

const CColor kBandCol[6] = {{0, 200, 255, 255}, {255, 190, 40, 255}, {255, 150, 30, 255}, {255, 120, 40, 255}, {255, 90, 50, 255}, {240, 60, 60, 255}};

double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
// the whole curve at f: static (EQ GAIN only) or live (GAIN + what the dynamics do right now)
double curveDb(UiContext& u, double f, bool live) {
    if (u.plain(kBypass) > 0.5) return 0.0;
    const int mode = static_cast<int>(std::lround(u.plain(kMode)));
    const bool eq = u.plain(kEq) > 0.5, dyn = u.plain(kDyn) > 0.5;
    double db = u.plain(kInput) + u.plain(kOutput);
    for (int b = 0; b < 6; ++b) {
        if (u.plain(bandOn(b)) < 0.5) continue;
        hem::eqs::BandSpec s;
        s.shape = mode == kShelf && b == 0 ? hem::eqs::kLowShelf : (mode == kShelf && b == 5 ? hem::eqs::kHighShelf : hem::eqs::kBell);
        s.f = u.plain(bandFreq(b));
        s.q = u.plain(bandQ(b)) * (mode == kNotch ? 4.0 : 1.0);
        s.g = (eq ? u.plain(bandGain(b)) : 0.0) + (live && dyn ? u.tele(kTDyn0 + b) : 0.0);
        db += hem::eqs::bandDb(hem::eqs::design(s, rate(u)), f, rate(u));
    }
    return db;
}

void vuMeter(UiBuilder& b, int slot, const CRect& r) {
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 3.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    v.title = "dB";
    b.needle(slot, r, v);
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("DYNAMIC EQ", "SIX-BAND DYNAMIC EQUALIZER", "CUTS OR LIFTS ONLY WHEN A RANGE GETS LOUD  -  SOLO  -  UPWARD");

    // ================= row A: INPUT | curve | OUTPUT
    const double aT = 246, aB = 610;
    KnobStyle bi;
    bi.arc = col::cyan;
    bi.bipolar = true;
    b.panel(CRect(120, aT, 330, aB), "INPUT", col::cyan, 17.0);
    vuMeter(b, kTVuIn, CRect(132, aT + 38, 318, aT + 150));
    b.knob(kInput, 225, aT + 250, 96, "", bi, true, "-24", "+24");
    b.panel(CRect(1348, aT, 1558, aB), "OUTPUT", col::cyan, 17.0);
    vuMeter(b, kTVuOut, CRect(1360, aT + 38, 1546, aT + 150));
    b.knob(kOutput, 1453, aT + 250, 96, "", bi, true, "-24", "+24");

    hem::eqs::ui::GraphConfig g;
    g.dbTop = 12.0;
    g.dbBottom = -12.0;
    g.marks = {12, 9, 6, 3, 0, -3, -6, -9, -12};
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return curveDb(u, f, false); };
    g.live = [](UiContext& u, double f) { return u.plain(kDyn) > 0.5 ? curveDb(u, f, true) : -1000.0; };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        for (int k = 0; k < 6; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = u.plain(bandFreq(k));
            n.db = u.plain(bandGain(k)) + (u.plain(kDyn) > 0.5 ? u.tele(kTDyn0 + k) : 0.0);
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
        for (int i = 0; i < 6; ++i) k += std::round(u.tele(kTDyn0 + i) * 20.0) * (i + 3);
        return k;
    };
    b.add(new hem::eqs::ui::EqGraph(CRect(342, aT, 1336, aB), b.ctx, g));

    // ================= row B: DYN / EQ / BYPASS / MODE | six bands | THRESHOLD RATIO ATTACK RELEASE
    const double bT = 622, bB = Y1 - 74;
    b.panel(CRect(120, bT, 300, bB), "", col::amber);
    b.toggle(kDyn, CRect(140, bT + 22, 280, bT + 70), "DYN", 17.0, col::amber);
    b.toggle(kEq, CRect(140, bT + 82, 280, bT + 130), "EQ", 17.0, col::cyan);
    b.toggle(kBypass, CRect(140, bT + 142, 280, bT + 190), "BYPASS", 15.0, col::amber);
    b.label(CRect(130, bT + 204, 290, bT + 228), "MODE", 16.0, col::label);
    b.selector(kMode, CRect(140, bT + 234, 280, bB - 18), 1, 6.0, 14.0, col::cyan);

    const double bw = (1270.0 - 312.0 - 5 * 8.0) / 6.0;
    static const char* kLo[6] = {"20", "20", "20", "20", "20", "20"};
    static const char* kHi[6] = {"20K", "20K", "20K", "20K", "20K", "20K"};
    for (int i = 0; i < 6; ++i) {
        const double x0 = 312 + i * (bw + 8), x1 = x0 + bw, cx = (x0 + x1) / 2;
        const CColor kc = kBandCol[i];
        b.panel(CRect(x0, bT, x1, bB), "BAND " + std::to_string(i + 1), kc, 16.0);
        b.toggle(bandSolo(i), CRect(x0 + 8, bT + 42, x0 + 50, bT + 70), "S", 13.0, col::amber);
        b.power(bandOn(i), cx, bT + 56, 30, col::cyan);
        b.toggle(bandUp(i), CRect(x1 - 50, bT + 42, x1 - 8, bT + 70), "UP", 12.0, col::amber);
        KnobStyle kf;
        kf.arc = kc;
        b.knob(bandFreq(i), cx, bT + 160, 66, "FREQ", kf, true, kLo[i], kHi[i]);
        KnobStyle kg;
        kg.arc = kc;
        kg.bipolar = true;
        const double sy = bT + 288;
        b.knob(bandGain(i), x0 + bw * 0.28, sy, 42, "GAIN", kg, false, "", "");
        b.knob(bandQ(i), x0 + bw * 0.72, sy, 42, "Q", kf, false, "", "");
        b.valueBox(bandGain(i), CRect(x0 + bw * 0.28 - 36, sy + 30, x0 + bw * 0.28 + 36, sy + 56), 12.0);
        b.valueBox(bandQ(i), CRect(x0 + bw * 0.72 - 32, sy + 30, x0 + bw * 0.72 + 32, sy + 56), 12.0);
        b.readout(CRect(x0 + 8, bB - 34, x1 - 8, bB - 8), [i](UiContext& u) {
            char s[32];
            std::snprintf(s, sizeof s, "DYN %+.1f dB", static_cast<double>(u.tele(kTDyn0 + i)));
            return std::string(s);
        }, 12.5, col::amber, true);
    }

    b.panel(CRect(1282, bT, 1558, bB), "", col::cyan);
    KnobStyle th;
    th.arc = col::cyan;
    b.knob(kThreshold, 1420, bT + 80, 70, "THRESHOLD", th, true, "-60", "0");
    KnobStyle ra;
    ra.arc = col::amber;
    b.knob(kRatio, 1420, bT + 222, 56, "RATIO", ra, true, "1:1", "8:1");
    b.knob(kAttack, 1352, bB - 56, 40, "ATTACK", th, false, "", "");
    b.knob(kRelease, 1488, bB - 56, 40, "RELEASE", th, false, "", "");
    b.valueBox(kAttack, CRect(1300, bB - 36, 1404, bB - 10), 12.5);
    b.valueBox(kRelease, CRect(1436, bB - 36, 1540, bB - 10), 12.5);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::dyneq6

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Dynamic EQ 6-Band";
        i.category = "Fx|EQ|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x44455136, 0x5BE2C819, 0x00000001}, c[4] = {0x48454D52, 0x44455136, 0x5BE2C819, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::dyneq6::params();
        i.presets = hem::dyneq6::presets();
        i.makeEngine = [] { return std::make_unique<hem::dyneq6::DynEq6Engine>(); };
        i.buildUi = &hem::dyneq6::buildUi;
        i.help = {
            "DYNAMIC EQ  -  six EQ bands that only cut (or lift) while their range is loud.",
            "Use it on a harsh vocal note, a boomy 808 hit or a squealing fiddle: quiet parts stay untouched.",
            "THRESHOLD: how loud a band's range must get before it acts (starts at 0 = never). RATIO: how hard it acts.",
            "ATTACK / RELEASE: how fast a band grabs and lets go. These four work on every band.",
            "BAND 1-6: FREQ = where, Q = how wide, GAIN = a normal fixed boost / cut under the dynamics (starts at 0).",
            "      Power button = band on / off. S = SOLO: hear only that band's range to find the problem spot.",
            "      UP = upward: the band LIFTS (up to 6 dB) while the range is loud instead of cutting.",
            "      DYN readout = what the band is doing right now. The orange line on the screen shows it live.",
            "DYN: dynamics on / off. EQ: the fixed GAIN knobs on / off. BYPASS: hear the dry sound.",
            "MODE: BELL (all bells), SHELF (band 1 low shelf, band 6 high shelf), NOTCH (narrow surgical bells).",
            "INPUT / OUTPUT: level in and out, with VU meters (0 VU = -18 dBFS).",
            "Screen: drag a dot for FREQ + GAIN, mouse wheel for Q, double-click = GAIN 0.",
            "Click this page to close it.",
        };
        using namespace hem::dyneq6;
        // threshold low enough that every band reacts on the test signal; each band +6 dB so FREQ / Q / ON are heard
        i.testSetup = {{kThreshold, -36.0}, {kRatio, 4.0}, {kAttack, 5.0}, {kRelease, 50.0}};
        for (int k = 0; k < 6; ++k) i.testSetup.push_back({bandGain(k), 6.0});
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Dynamic EQ 6-Band", 0x48454D52, 0x44455136, 0x5BE2C819, 0x00000001, 0x48454D52, 0x44455136, 0x5BE2C819, 0x00000002, "Fx|EQ|Dynamics")
