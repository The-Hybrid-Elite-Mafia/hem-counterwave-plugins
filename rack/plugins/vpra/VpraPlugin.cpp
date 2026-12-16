// HEM V.P.R.A - plugin definition: ids, faceplate (Plate Vault "VOCAL PRESENCE & RESONANCE ARCHITECT"), help.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"
#include "VpraEngine.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::vpra {
namespace {

using hem::dsp::Analyzer;
double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
std::array<double, kNumParams> values(UiContext& u) {
    std::array<double, kNumParams> v{};
    for (int k = 0; k < kNumParams; ++k) v[static_cast<std::size_t>(k)] = u.plain(k);
    return v;
}

void meterPair(UiBuilder& b, double x0, double x1, double top, double bot, int slotL, const char* title) {
    b.panel(CRect(x0, top, x1, bot), title, col::cyan, 14.0);
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 0;
    ms.segments = 24;
    const double cx = (x0 + x1) / 2, mt = top + 40, mb = bot - 40;
    b.meter(slotL, CRect(cx - 30, mt, cx - 4, mb), ms);
    b.meter(slotL + 1, CRect(cx + 4, mt, cx + 30, mb), ms);
    b.readout(CRect(x0 + 4, bot - 34, x1 - 4, bot - 10), [slotL](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "L %.0f  R %.0f", std::max(-99.0, static_cast<double>(u.tele(slotL))), std::max(-99.0, static_cast<double>(u.tele(slotL + 1))));
        return std::string(s);
    }, 10.5, col::cyan, false);
}

void knob(UiBuilder& b, int p, double cx, double cy, double d, const char* lab, CColor c, bool bip = false, const char* lo = "", const char* hi = "") {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    b.knob(p, cx, cy, d, lab, k, true, lo, hi);
}

// spectrum line from kTSpec between f0 and f1 (log), dB -90..0
void spectrum(CDrawContext* c, const CRect& r, UiContext& u, double f0, double f1, const CColor& colr) {
    auto path = owned(c->createGraphicsPath());
    if (!path) return;
    bool first = true;
    for (int i = 0; i < Analyzer::kPoints; ++i) {
        const double f = Analyzer::freqOf(i);
        if (f < f0 || f > f1) continue;
        const double x = r.left + r.getWidth() * std::log(f / f0) / std::log(f1 / f0);
        const double y = r.top + r.getHeight() * std::clamp(-static_cast<double>(u.tele(kTSpec + i)) / 90.0, 0.0, 1.0);
        if (first) { path->beginSubpath(CPoint(x, y)); first = false; }
        else path->addLine(CPoint(x, y));
    }
    if (first) return;
    c->setFrameColor(colr);
    c->setLineWidth(1.8);
    c->drawGraphicsPath(path, CDrawContext::kPathStroked);
}
double specKey(UiContext& u) {
    double k = 0.0;
    for (int i = 0; i < Analyzer::kPoints; i += 9) k += u.tele(kTSpec + i) * (i + 1);
    return k;
}

void buildUi(UiBuilder& b) {
    b.height(1300);
    const double Y1 = b.y1();
    b.title("V.P.R.A", "VOCAL PRESENCE & RESONANCE ARCHITECT", "ANALYZE  -  SHAPE  -  DE-RESONATE  -  SATURATE  -  IMAGE");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row A: meters, VOCAL ANALYZER, presence, RESONANCE MAP
    const double aT = 298, aB = 600;
    meterPair(b, 120, 230, aT, aB, kTInL, "INPUT");
    meterPair(b, 1448, 1558, aT, aB, kTOutL, "OUTPUT");

    b.panel(CRect(242, aT, 760, aB), "VOCAL ANALYZER", col::cyan, 14.0);
    b.live(CRect(256, aT + 34, 746, aB - 50), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        CRect p = r;
        p.inset(10, 10);
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        for (double f : {50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0}) {
            const double x = p.left + p.getWidth() * std::log(f / 20.0) / std::log(1000.0);
            c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
        }
        for (int d = 1; d < 6; ++d) c->drawLine(CPoint(p.left, p.top + p.getHeight() * d / 6.0), CPoint(p.right, p.top + p.getHeight() * d / 6.0));
        spectrum(c, p, u, 20.0, 20000.0, col::cyan);
        const char* nm[3] = {"LIVE", "AVERAGE", "PEAK HOLD"};
        plainText(c, CRect(p.left, p.top, p.right - 4, p.top + 14), nm[std::clamp(static_cast<int>(std::lround(u.plain(kAnalyzerView))), 0, 2)], 10.0,
                  col::dim, kRightText, false);
    }, [](UiContext& u) { return specKey(u) + u.norm(kAnalyzerView) * 1000.0; });
    b.selector(kAnalyzerView, CRect(290, aB - 42, 712, aB - 14), 3, 6.0, 12.0, col::cyan);

    b.panel(CRect(772, aT, 906, aB), "PRESENCE", col::amber, 13.0);
    b.live(CRect(784, aT + 34, 894, aB - 14), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        const char* nm[3] = {"BODY", "PRES", "AIR"};
        const int sl[3] = {kTBodyDb, kTPresDb, kTAirDb};
        const double bw = (r.getWidth() - 24) / 3.0;
        for (int k = 0; k < 3; ++k) {
            const double v = std::clamp((static_cast<double>(u.tele(sl[k])) + 72.0) / 72.0, 0.0, 1.0);
            const double x0 = r.left + 6 + k * (bw + 6), yb = r.bottom - 30;
            c->setFillColor(k == 1 ? col::amber : col::cyan);
            c->drawRect(CRect(x0, yb - (yb - r.top - 10) * v, x0 + bw, yb), kDrawFilled);
            plainText(c, CRect(x0 - 4, yb + 4, x0 + bw + 4, yb + 18), nm[k], 9.5, col::label, kCenterText, false);
        }
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTBodyDb) + 3.0f * u.tele(kTPresDb) + 7.0f * u.tele(kTAirDb)); });

    b.panel(CRect(918, aT, 1436, aB), "RESONANCE MAP", col::amber, 14.0);
    b.live(CRect(932, aT + 34, 1422, aB - 50), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        CRect p = r;
        p.inset(10, 10);
        const int view = static_cast<int>(std::lround(u.plain(kMapView)));
        const double f0 = view == kMapBody ? 80.0 : view == kMapPresence ? 1200.0 : 5000.0;
        const double f1 = view == kMapBody ? 800.0 : view == kMapPresence ? 7000.0 : 20000.0;
        spectrum(c, p, u, f0, f1, col::alpha(col::cyan, 160));
        // de-resonate detectors: prominence bars (amber above 6 dB)
        const double fc = u.plain(kDeresFreq);
        for (int k = 0; k < kDetN; ++k) {
            const double f = fc * std::pow(2.0, (k - kDetN / 2) / 12.0);
            if (f < f0 || f > f1) continue;
            const double x = p.left + p.getWidth() * std::log(f / f0) / std::log(f1 / f0);
            const double pr = std::clamp(static_cast<double>(u.tele(kTDet0 + k)), 0.0, 18.0);
            c->setFillColor(pr > 6.0 ? col::amber : col::alpha(col::cyan, 140));
            c->drawRect(CRect(x - 3, p.bottom - p.getHeight() * pr / 18.0, x + 3, p.bottom), kDrawFilled);
        }
        // the notches at work
        const auto mark = [&](double f, double cut, const CColor& colr) {
            if (cut < 0.05 || f < f0 || f > f1) return;
            const double x = p.left + p.getWidth() * std::log(f / f0) / std::log(f1 / f0);
            c->setFrameColor(colr);
            c->setLineWidth(2.0);
            c->drawLine(CPoint(x, p.top), CPoint(x, p.top + p.getHeight() * std::min(1.0, cut / 18.0)));
        };
        mark(u.plain(kResFreq), u.tele(kTResCut), col::cyan);
        mark(u.tele(kTDeresF), u.tele(kTDeresCut), col::amber);
        char s[64];
        std::snprintf(s, sizeof s, "RES -%.1f dB   DE-RES %.0f Hz -%.1f dB", static_cast<double>(u.tele(kTResCut)), static_cast<double>(u.tele(kTDeresF)),
                      static_cast<double>(u.tele(kTDeresCut)));
        plainText(c, CRect(p.left, p.top, p.right - 4, p.top + 14), s, 10.0, col::dim, kRightText, false);
    }, [](UiContext& u) {
        double k = specKey(u) + u.norm(kMapView) * 1000.0 + u.tele(kTResCut) * 7.0 + u.tele(kTDeresCut) * 13.0 + u.tele(kTDeresF) * 0.01;
        for (int i = 0; i < kDetN; i += 2) k += u.tele(kTDet0 + i) * (i + 1);
        return k;
    });
    b.selector(kMapView, CRect(966, aB - 42, 1388, aB - 14), 3, 6.0, 12.0, col::amber);

    // ================= row B: RESONANCE CONTROL | MAIN VOCAL TONE | DE-RESONATE
    const double bT = 612, bB = 850, kcy = bT + 132;
    b.panel(CRect(120, bT, 470, bB), "RESONANCE CONTROL", col::cyan, 14.0);
    b.selector(kResMode, CRect(136, bT + 34, 454, bT + 60), 3, 6.0, 11.5, col::cyan);
    knob(b, kResFreq, 180, kcy, 56, "FREQ", col::cyan, false, "100", "10k");
    knob(b, kResQ, 295, kcy, 56, "Q", col::cyan, false, "0.5", "10");
    knob(b, kResAmount, 410, kcy, 56, "AMOUNT", col::amber, false, "0", "100");

    b.panel(CRect(482, bT, 1196, bB), "MAIN VOCAL TONE", col::cyan, 14.0);
    const double sp = 714.0 / 6.0;
    knob(b, kLowCut, 482 + sp * 0.5, kcy - 20, 62, "LOW CUT", col::cyan, false, "OFF", "300");
    knob(b, kBody, 482 + sp * 1.5, kcy - 20, 62, "BODY", col::cyan, true, "-12", "+12");
    knob(b, kMud, 482 + sp * 2.5, kcy - 20, 62, "MUD CONTROL", col::amber, false, "0", "100");
    knob(b, kPresence, 482 + sp * 3.5, kcy - 20, 62, "PRESENCE", col::cyan, true, "-12", "+12");
    knob(b, kBrightness, 482 + sp * 4.5, kcy - 20, 62, "BRIGHTNESS", col::cyan, true, "-12", "+12");
    knob(b, kAir, 482 + sp * 5.5, kcy - 20, 62, "AIR", col::cyan, true, "-12", "+12");

    b.panel(CRect(1208, bT, 1558, bB), "DE-RESONATE", col::amber, 14.0);
    b.selector(kDeresMode, CRect(1224, bT + 34, 1542, bT + 60), 3, 6.0, 11.0, col::amber);
    knob(b, kDeresFreq, 1268, kcy, 56, "FREQ", col::amber, false, "200", "8k");
    knob(b, kDeresQ, 1383, kcy, 56, "Q", col::amber, false, "2", "20");
    knob(b, kDeresAmount, 1498, kcy, 56, "AMOUNT", col::amber, false, "0", "100");

    // ================= row C
    const double cT = 862, cB = Y1 - 74, ccy = cT + 130;
    b.panel(CRect(120, cT, 370, cB), "SATURATION", col::amber, 14.0);
    b.selector(kSatMode, CRect(134, cT + 34, 356, cT + 60), 3, 5.0, 11.0, col::amber);
    knob(b, kSatDrive, 185, ccy, 54, "DRIVE", col::amber, false, "0", "100");
    knob(b, kSatMix, 305, ccy, 54, "MIX", col::amber, false, "0", "100");

    b.panel(CRect(382, cT, 744, cB), "EQ FOCUS", col::cyan, 14.0);
    b.selector(kFocus, CRect(398, cT + 34, 728, cT + 60), 3, 6.0, 11.5, col::cyan);
    hem::eqs::ui::GraphConfig g;
    g.dbTop = 15.0;
    g.dbBottom = -15.0;
    g.marks = {12, 6, 0, -6, -12};
    g.curve = [](UiContext& u, double f) { return VpraEngine::toneDb(values(u), f, rate(u)); };
    g.nodes = [](UiContext& u) {
        const bool custom = std::lround(u.plain(kFocus)) == kCustom;
        const double cf[5] = {u.plain(kBodyF), u.plain(kMudF), u.plain(kPresF), u.plain(kBrightF), u.plain(kAirF)};
        double f[5];
        focusFreqs(static_cast<int>(std::lround(u.plain(kFocus))), cf, f);
        const int fp[5] = {kBodyF, kMudF, kPresF, kBrightF, kAirF}, gp[5] = {kBody, -1, kPresence, kBrightness, kAir};
        const char* nm[5] = {"B", "M", "P", "BR", "A"};
        std::vector<hem::eqs::ui::GraphNode> v;
        hem::eqs::ui::GraphNode lc;
        lc.f = std::max(20.0, u.plain(kLowCut));
        lc.db = 0.0;
        lc.fParam = kLowCut;
        lc.label = "LC";
        lc.col = col::amber;
        v.push_back(lc);
        for (int k = 0; k < 5; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = f[k];
            n.db = gp[k] >= 0 ? u.plain(gp[k]) : -10.0 * u.plain(kMud) / 100.0;
            n.fParam = custom ? fp[k] : -1;
            n.gParam = gp[k];
            n.label = nm[k];
            n.col = k == 1 ? col::amber : col::cyan;
            v.push_back(n);
        }
        return v;
    };
    g.key = [](UiContext& u) { return hem::eqs::ui::paramKey(u); };
    b.add(new hem::eqs::ui::EqGraph(CRect(392, cT + 64, 734, cB - 8), b.ctx, g));

    b.panel(CRect(756, cT, 1016, cB), "PRESENCE ENGINE", col::amber, 14.0);
    b.live(CRect(770, cT + 34, 1002, cB - 44), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        CRect p = r;
        p.inset(8, 8);
        const double mid = (p.top + p.bottom) / 2;
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->drawLine(CPoint(p.left, mid), CPoint(p.right, mid));
        auto path = owned(c->createGraphicsPath());
        if (!path) return;
        for (int k = 0; k < kHistN; ++k) {
            const double v = std::clamp(static_cast<double>(u.tele(kTPresHist + k)), -24.0, 24.0);
            const CPoint pt(p.left + p.getWidth() * k / (static_cast<double>(kHistN) - 1.0), mid - v / 24.0 * p.getHeight() * 0.5);
            if (k == 0) path->beginSubpath(pt);
            else path->addLine(pt);
        }
        c->setFrameColor(col::amber);
        c->setLineWidth(2.0);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        plainText(c, CRect(p.left, p.top, p.right, p.top + 12), "PRESENCE vs BODY", 9.5, col::dim, kLeftText, false);
    }, [](UiContext& u) {
        double k = 0.0;
        for (int i = 0; i < kHistN; i += 3) k += u.tele(kTPresHist + i) * (i + 1);
        return k;
    });
    b.readout(CRect(770, cB - 38, 1002, cB - 12), [](UiContext& u) {
        char s[40];
        std::snprintf(s, sizeof s, "PRESENCE %+.1f dB", static_cast<double>(u.tele(kTPresence)));
        return std::string(s);
    }, 12.0, col::amber, false);

    b.panel(CRect(1028, cT, 1268, cB), "STEREO IMAGE", col::cyan, 14.0);
    b.selector(kImageMode, CRect(1042, cT + 34, 1254, cT + 60), 3, 5.0, 11.0, col::cyan);
    knob(b, kWidth, 1090, ccy, 54, "WIDTH", col::cyan, false, "0", "200");
    knob(b, kCenter, 1206, ccy, 54, "CENTER", col::cyan, false, "0", "100");

    b.panel(CRect(1280, cT, 1558, cB), "PROCESSING MODE & OUTPUT", col::amber, 13.0);
    b.selector(kProcMode, CRect(1292, cT + 34, 1546, cT + 60), 3, 5.0, 10.5, col::amber);
    MeterStyle om;
    om.dbMin = -48;
    om.dbMax = 0;
    om.horizontal = true;
    om.segments = 24;
    b.label(CRect(1292, cT + 70, 1450, cT + 86), "OUTPUT", 11.0, col::label, kLeftText);
    b.meter(kTOutLevel, CRect(1292, cT + 90, 1450, cT + 106), om);
    b.meterScale(CRect(1292, cT + 90, 1450, cT + 106), om, {-48, -36, -24, -12, 0}, true, 9.5);
    knob(b, kOutput, 1504, ccy - 8, 54, "OUTPUT", col::amber, false, "-24", "+24");
    b.toggle(kBypass, CRect(1300, cB - 52, 1440, cB - 14), "BYPASS", 13.0, col::amber);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::vpra

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM V.P.R.A";
        i.category = "Fx|EQ";
        const uint32_t p[4] = {0x48454D52, 0x56505241, 0x5D3A8C67, 0x00000001}, c[4] = {0x48454D52, 0x56505241, 0x5D3A8C67, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::vpra::params();
        i.presets = hem::vpra::presets();
        i.makeEngine = [] { return std::make_unique<hem::vpra::VpraEngine>(); };
        i.buildUi = &hem::vpra::buildUi;
        i.help = {
            "V.P.R.A  -  Vocal Presence & Resonance Architect: shapes a vocal and hunts down harsh ringing tones.",
            "Everything starts neutral: nothing changes until you turn a knob.",
            "MAIN VOCAL TONE: LOW CUT (rumble, OFF at the bottom), BODY (chest), MUD CONTROL (boxy 300-500 Hz),",
            "      PRESENCE (forward / clear), BRIGHTNESS and AIR (top end). EQ FOCUS picks where they work: VOCAL,",
            "      MUSIC (lower, for beds and instruments) or CUSTOM (drag the dots on the little curve sideways).",
            "RESONANCE CONTROL: one cut you aim with FREQ / Q. NARROW = tight, BROAD = wide, DYNAMIC = only cuts",
            "      while that spot pokes out. AMOUNT = how deep (up to 18 dB).",
            "DE-RESONATE: finds the worst ringing tone near FREQ by itself and notches it while it rings.",
            "      INTELLIGENT = gentle, AGGRESSIVE = deeper and faster. Watch the RESONANCE MAP (amber bars = ringing).",
            "SATURATION: CLEAN / WARM / RICH colour, DRIVE, MIX. STEREO IMAGE: MONO / NATURAL / WIDE, WIDTH, CENTER.",
            "PROCESSING MODE: NATURAL, MODERN (x1.25), AGGRESSIVE (x1.5 tone moves, faster dynamics). OUTPUT: level.",
            "VOCAL ANALYZER: LIVE / AVG / PEAK. 0.7 ms of delay (made up by your DAW). Click this page to close it.",
        };
        using namespace hem::vpra;
        // every control audible: each tone knob moved, resonance + de-resonate working, saturation and image on
        i.testSetup = {{kResAmount, 50.0}, {kResMode, kNarrow}, {kLowCut, 80.0}, {kBody, 4.0}, {kMud, 50.0}, {kPresence, 4.0}, {kBrightness, 4.0},
                       {kAir, 4.0}, {kDeresMode, kAggressive}, {kDeresAmount, 80.0}, {kDeresFreq, 4000.0}, {kSatDrive, 40.0}, {kSatMix, 80.0},
                       {kWidth, 150.0}, {kCenter, 30.0}, {kImageMode, kWideImg}, {kOutput, -2.0}, {kFocus, kMusic}};
        // the CUSTOM frequencies only act with EQ FOCUS = CUSTOM: proven by test_vpra "eq focus moves the tone bands"
        i.testSkip = {kBodyF, kMudF, kPresF, kBrightF, kAirF};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM V.P.R.A", 0x48454D52, 0x56505241, 0x5D3A8C67, 0x00000001, 0x48454D52, 0x56505241, 0x5D3A8C67, 0x00000002, "Fx|EQ")
