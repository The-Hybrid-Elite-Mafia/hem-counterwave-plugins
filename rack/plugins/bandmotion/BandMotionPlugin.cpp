// HEM BandMotion - plugin definition: ids, faceplate (Plate Vault "HEM BANDMOTION"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandMotionEngine.h"
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::bandmotion {
namespace {

const std::array<CColor, kBands> kBandCol = {CColor(255, 140, 0, 255), CColor(255, 210, 60, 255), CColor(120, 230, 120, 255),
                                             CColor(0, 240, 255, 255), CColor(90, 150, 255, 255), CColor(210, 110, 255, 255)};

double rateOf(UiContext& u) {
    const double fs = u.tele(Telemetry::kRateSlot);
    return fs > 8000.0 ? fs : 48000.0;
}

// the curve maths once per change (300 points x 8 filters would redesign every band per point otherwise)
struct CurveCache {
    double key = -1.0, fs = 48000.0;
    std::array<hem::eqs::BandCoefs, kBands> band{}, live{};
    std::array<bool, kBands> on{};
    hem::eqs::BandCoefs hp, lp;
    void update(UiContext& u) {
        double k = hem::eqs::ui::paramKey(u);
        for (int b = 0; b < kBands; ++b) k += u.tele(kTDyn0 + b) * (b + 3.1);
        fs = rateOf(u);
        k += fs;
        if (k == key) return;
        key = k;
        for (int b = 0; b < kBands; ++b) {
            hem::eqs::BandSpec s;
            const int t = static_cast<int>(std::lround(u.plain(bp(b, kType))));
            s.shape = t == kLowShelf ? hem::eqs::kLowShelf : t == kHighShelf ? hem::eqs::kHighShelf : hem::eqs::kBell;
            s.f = u.plain(bp(b, kFreq));
            s.q = u.plain(bp(b, kQ));
            s.g = u.plain(bp(b, kGain));
            on[static_cast<std::size_t>(b)] = u.plain(bp(b, kEnable)) > 0.5;
            band[static_cast<std::size_t>(b)] = hem::eqs::design(s, fs);
            s.g = std::clamp(s.g + u.tele(kTDyn0 + b), -30.0, 18.0);
            live[static_cast<std::size_t>(b)] = hem::eqs::design(s, fs);
        }
        const auto cut = [&](bool isHp) {
            hem::eqs::BandSpec s;
            s.shape = isHp ? hem::eqs::kLowCut : hem::eqs::kHighCut;
            s.f = u.plain(isHp ? kHpFreq : kLpFreq);
            s.order = static_cast<int>(std::lround(u.plain(isHp ? kHpSlope : kLpSlope))) + 1;
            return hem::eqs::design(s, fs);
        };
        hp = u.plain(kHpOn) > 0.5 ? cut(true) : hem::eqs::BandCoefs{};
        lp = u.plain(kLpOn) > 0.5 ? cut(false) : hem::eqs::BandCoefs{};
    }
    double db(double f, bool dyn) const {
        double d = hem::eqs::bandDb(hp, f, fs) + hem::eqs::bandDb(lp, f, fs);
        for (std::size_t b = 0; b < band.size(); ++b)
            if (on[b]) d += hem::eqs::bandDb(dyn ? live[b] : band[b], f, fs);
        return d;
    }
};

std::string dbText(float v) {
    char s[32];
    std::snprintf(s, sizeof s, v < -99.0f ? "-inf dB" : "%.1f dB", static_cast<double>(v));
    return s;
}

void bandPage(UiBuilder& b, int band, double T, double B) {
    const CColor bc = kBandCol[static_cast<std::size_t>(band)];
    b.panel(CRect(120, T, 1100, B), "SELECTED BAND  " + std::to_string(band + 1), bc, 17.0);
    const double r1 = T + 46;
    b.label(CRect(140, r1 - 4, 260, r1 + 14), "ENABLE", 12.0, col::label);
    b.toggle(bp(band, kEnable), CRect(146, r1 + 18, 254, r1 + 62), "ON", 14.0, bc);
    b.label(CRect(280, r1 - 4, 560, r1 + 14), "CHANNEL MODE", 12.0, col::label);
    b.selector(bp(band, kChan), CRect(280, r1 + 18, 560, r1 + 62), 3, 6.0, 13.0, bc);
    b.label(CRect(580, r1 - 4, 920, r1 + 14), "FILTER TYPE", 12.0, col::label);
    b.selector(bp(band, kType), CRect(580, r1 + 18, 920, r1 + 62), 3, 6.0, 12.5, bc);
    b.label(CRect(940, r1 - 4, 1086, r1 + 14), "MOVING NOW", 12.0, col::label);
    b.readout(CRect(946, r1 + 18, 1080, r1 + 62), [band](UiContext& u) { return dbText(u.tele(kTDyn0 + band)); }, 15.0, col::amber, true);
    KnobStyle k;
    k.arc = bc;
    KnobStyle kb = k;
    kb.bipolar = true;
    const double cy = T + 228, d = 82, x0 = 186, dx = 137;
    b.knob(bp(band, kFreq), x0, cy, d, "FREQUENCY", k, true, "20", "20k");
    b.knob(bp(band, kQ), x0 + dx, cy, d, "Q", k, true, "0.1", "10");
    b.knob(bp(band, kGain), x0 + 2 * dx, cy, d, "GAIN", kb, true, "-18", "+18");
    KnobStyle kr = k;
    kr.origin = 1.0;
    b.knob(bp(band, kRange), x0 + 3 * dx, cy, d, "RANGE", kr, true, "-24", "0");
    b.knob(bp(band, kThr), x0 + 4 * dx, cy, d, "THRESHOLD", kr, true, "-60", "0");
    b.knob(bp(band, kAttack), x0 + 5 * dx, cy, d, "ATTACK", k, true, "0.1", "500");
    b.knob(bp(band, kRelease), x0 + 6 * dx, cy, d, "RELEASE", k, true, "1", "2 s");
}

void cutPage(UiBuilder& b, bool hp, double T, double B) {
    const CColor bc = col::cyan;
    b.panel(CRect(120, T, 1100, B), hp ? "HIGH-PASS FILTER  (HP)" : "LOW-PASS FILTER  (LP)", bc, 17.0);
    const double r1 = T + 60;
    b.label(CRect(150, r1 - 4, 290, r1 + 14), hp ? "HP ON" : "LP ON", 12.0, col::label);
    b.toggle(hp ? kHpOn : kLpOn, CRect(160, r1 + 18, 280, r1 + 66), "ON", 14.0, bc);
    b.label(CRect(330, r1 - 4, 650, r1 + 14), "SLOPE  (dB / octave)", 12.0, col::label);
    b.selector(hp ? kHpSlope : kLpSlope, CRect(330, r1 + 18, 650, r1 + 66), 4, 6.0, 14.0, bc);
    b.label(CRect(690, r1 - 4, 960, r1 + 14), "CHANNEL", 12.0, col::label);
    b.selector(hp ? kHpChan : kLpChan, CRect(690, r1 + 18, 960, r1 + 66), 3, 6.0, 13.0, bc);
    b.label(CRect(980, r1 - 4, 1086, r1 + 14), "SOLO", 12.0, col::label);
    b.toggle(hp ? kHpSolo : kLpSolo, CRect(986, r1 + 18, 1080, r1 + 66), "SOLO", 13.0, col::amber);
    KnobStyle k;
    k.arc = bc;
    b.knob(hp ? kHpFreq : kLpFreq, 610, T + 240, 104, "FREQUENCY", k, true, hp ? "20" : "1k", hp ? "1k" : "20k");
    b.label(CRect(140, T + 200, 520, T + 290),
            hp ? "Removes rumble under FREQUENCY. SOLO = hear what it takes away." : "Removes fizz over FREQUENCY. SOLO = hear what it takes away.",
            12.0, col::dim, kLeftText);
}

void buildUi(UiBuilder& b) {
    b.height(1420);
    const double Y1 = b.y1();
    b.title("HEM BANDMOTION", "SIX-BAND DYNAMIC EQ", "FIXES THAT ONLY MOVE WHEN THE PROBLEM SHOWS UP");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= EQ screen + BAND SELECT
    const double T = 298, B = 660;
    auto cache = std::make_shared<CurveCache>();
    hem::eqs::ui::GraphConfig g;
    g.dbTop = 18.0;
    g.dbBottom = -30.0;
    g.marks = {18, 12, 6, 0, -6, -12, -18, -24, -30};
    g.title = "DYNAMIC EQ  -  drag a node: frequency + gain, wheel: Q, click: select";
    g.spectrum = kTSpec;
    g.spectrumStyle = [](UiContext& u) { return static_cast<int>(std::lround(u.plain(kAnFill))); };
    g.curve = [cache](UiContext& u, double f) { cache->update(u); return cache->db(f, false); };
    g.live = [cache](UiContext& u, double f) { cache->update(u); return cache->db(f, true); };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        hem::eqs::ui::GraphNode h;
        h.f = u.plain(kHpFreq);
        h.db = -12.0;
        h.fParam = kHpFreq;
        h.label = "HP";
        h.on = u.plain(kHpOn) > 0.5;
        h.selParam = kSelBand;
        h.selValue = 0;
        v.push_back(h);
        for (int bnd = 0; bnd < kBands; ++bnd) {
            hem::eqs::ui::GraphNode n;
            n.f = u.plain(bp(bnd, kFreq));
            n.db = u.plain(bp(bnd, kGain)) + u.tele(kTDyn0 + bnd);
            n.col = kBandCol[static_cast<std::size_t>(bnd)];
            n.fParam = bp(bnd, kFreq);
            n.gParam = bp(bnd, kGain);
            n.qParam = bp(bnd, kQ);
            n.label = std::to_string(bnd + 1);
            n.on = u.plain(bp(bnd, kEnable)) > 0.5;
            n.selParam = kSelBand;
            n.selValue = bnd + 1;
            v.push_back(n);
        }
        h.f = u.plain(kLpFreq);
        h.fParam = kLpFreq;
        h.label = "LP";
        h.on = u.plain(kLpOn) > 0.5;
        h.selValue = 7;
        v.push_back(h);
        return v;
    };
    g.key = [](UiContext& u) {
        double k = hem::eqs::ui::paramKey(u);
        for (int bnd = 0; bnd < kBands; ++bnd) k += u.tele(kTDyn0 + bnd) * (bnd + 3.1);
        return k;
    };
    b.add(new hem::eqs::ui::EqGraph(CRect(120, T, 1330, B), b.ctx, g));
    // BANDS view: each band's own curve over the screen (clicks pass through to the nodes)
    {
        auto bandsCache = std::make_shared<CurveCache>();
        const CRect gr(120, T, 1330, B);
        auto* lv = b.live(gr, [bandsCache](CDrawContext* c, const CRect& r, UiContext& u) {
            if (std::lround(u.plain(kAnTilt)) != kAnBands) return;
            bandsCache->update(u);
            const CRect p(r.left + 46, r.top + 34, r.right - 16, r.bottom - 30);
            c->setDrawMode(kAntiAliasing | kNonIntegralMode);
            c->setClipRect(p);
            for (int bnd = 0; bnd < kBands; ++bnd) {
                if (!bandsCache->on[static_cast<std::size_t>(bnd)]) continue;
                auto path = owned(c->createGraphicsPath());
                if (!path) continue;
                for (int i = 0; i <= 200; ++i) {
                    const double x = p.left + p.getWidth() * i / 200.0, f = 20.0 * std::pow(1000.0, i / 200.0);
                    const double db = std::clamp(hem::eqs::bandDb(bandsCache->live[static_cast<std::size_t>(bnd)], f, bandsCache->fs), -30.0, 18.0);
                    const CPoint pt(x, p.top + (18.0 - db) / 48.0 * p.getHeight());
                    if (i == 0) path->beginSubpath(pt);
                    else path->addLine(pt);
                }
                c->setFrameColor(col::alpha(kBandCol[static_cast<std::size_t>(bnd)], 170));
                c->setLineWidth(1.4);
                c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            }
            c->resetClipRect();
        }, [](UiContext& u) {
            double k = u.plain(kAnTilt) * 1000.0 + hem::eqs::ui::paramKey(u);
            for (int bnd = 0; bnd < kBands; ++bnd) k += u.tele(kTDyn0 + bnd) * (bnd + 3.1);
            return k;
        });
        lv->setMouseEnabled(false);
    }
    b.panel(CRect(1342, T, 1558, B), "BAND SELECT", col::cyan, 15.0);
    b.selector(kSelBand, CRect(1356, T + 44, 1544, T + 260), 2, 6.0, 15.0, col::amber);
    b.label(CRect(1352, T + 270, 1548, T + 290), "each band moving", 11.5, col::label);
    b.live(CRect(1360, T + 294, 1540, B - 14), [](CDrawContext* c, const CRect& r, UiContext& u) {
        recess(c, r, 4.0);
        const double w = (r.getWidth() - 10) / kBands;
        for (int bnd = 0; bnd < kBands; ++bnd) {
            const double t = std::clamp(-u.tele(kTDyn0 + bnd) / 24.0, 0.0, 1.0);
            const CRect s(r.left + 5 + bnd * w + 3, r.top + 4, r.left + 5 + (bnd + 1) * w - 3, r.top + 4 + t * (r.getHeight() - 8));
            c->setFillColor(kBandCol[static_cast<std::size_t>(bnd)]);
            if (t > 0.0) c->drawRect(s, kDrawFilled);
        }
    }, [](UiContext& u) {
        double k = 0.0;
        for (int bnd = 0; bnd < kBands; ++bnd) k += std::round(u.tele(kTDyn0 + bnd) * 4.0) * (bnd + 1) * 97.0;
        return k;
    });

    // ================= SELECTED BAND (paged: HP, 1-6, LP) | SIDECHAIN
    const double T2 = 672, B2 = 1010;
    b.beginPage(kSelBand, 0);
    cutPage(b, true, T2, B2);
    b.endPage();
    for (int bnd = 0; bnd < kBands; ++bnd) {
        b.beginPage(kSelBand, bnd + 1);
        bandPage(b, bnd, T2, B2);
        b.endPage();
    }
    b.beginPage(kSelBand, 7);
    cutPage(b, false, T2, B2);
    b.endPage();

    b.panel(CRect(1112, T2, 1558, B2), "SIDECHAIN", col::cyan, 16.0);
    b.label(CRect(1126, T2 + 40, 1330, T2 + 58), "SOURCE", 12.0, col::label);
    b.selector(kScSource, CRect(1130, T2 + 62, 1330, T2 + 142), 1, 6.0, 13.0, col::cyan);
    b.label(CRect(1126, T2 + 154, 1330, T2 + 172), "DETECTOR", 12.0, col::label);
    b.selector(kDetector, CRect(1130, T2 + 176, 1330, T2 + 256), 1, 6.0, 13.0, col::cyan);
    b.toggle(kScSolo, CRect(1130, T2 + 270, 1330, T2 + 314), "SC SOLO", 13.0, col::amber);
    b.label(CRect(1350, T2 + 40, 1546, T2 + 58), "SC INPUT", 12.0, col::label);
    {
        MeterStyle m;
        m.dbMin = -60.0;
        m.dbMax = 6.0;
        m.segments = 28;
        const CRect mr(1420, T2 + 64, 1450, B2 - 56);
        b.meter(kTSc, mr, m);
        b.meterScale(mr, m, {6, 0, -12, -24, -36, -48, -60}, true, 11.0);
        b.readout(CRect(1360, B2 - 48, 1540, B2 - 16), [](UiContext& u) { return dbText(u.tele(kTSc)); }, 13.0, col::cyan, true);
    }

    // ================= GLOBAL | ANALYZER
    const double T3 = 1022, B3 = Y1 - 74;
    b.panel(CRect(120, T3, 900, B3), "GLOBAL", col::cyan, 16.0);
    b.label(CRect(136, T3 + 40, 330, T3 + 58), "RELEASE MODE", 12.0, col::label);
    b.selector(kRelMode, CRect(140, T3 + 62, 326, T3 + 104), 2, 6.0, 13.0, col::cyan);
    b.toggle(kLinkAll, CRect(140, T3 + 120, 326, T3 + 164), "LINK ALL BANDS", 12.5, col::amber);
    b.toggle(kBypass, CRect(140, T3 + 180, 326, T3 + 224), "MASTER BYPASS", 12.5, col::cyan);
    KnobStyle k;
    k.arc = col::cyan;
    const double cy = T3 + 130;
    b.knob(kMix, 420, cy, 96, "MIX", k, true, "0 %", "100 %");
    KnobStyle ko = k;
    ko.bipolar = true;
    b.knob(kOutput, 570, cy, 96, "OUTPUT", ko, true, "-24", "+24");
    {
        MeterStyle m;
        m.dbMin = -60.0;
        m.dbMax = 6.0;
        m.segments = 26;
        b.label(CRect(660, T3 + 36, 880, T3 + 54), "OUTPUT METER", 12.0, col::label);
        const CRect l(700, T3 + 60, 724, B3 - 20);
        b.meter(kTOutL, l, m);
        b.meter(kTOutR, CRect(730, l.top, 754, l.bottom), m);
        b.meterScale(CRect(700, l.top, 754, l.bottom), m, {6, 0, -12, -24, -36, -48, -60}, true, 11.0);
        b.readout(CRect(800, T3 + 90, 890, T3 + 120), [](UiContext& u) { return dbText(std::max(u.tele(kTOutL), u.tele(kTOutR))); }, 11.5,
                  col::cyan, true);
    }
    b.panel(CRect(912, T3, 1558, B3), "ANALYZER", col::cyan, 16.0);
    struct Sel { int p; const char* name; int cols; };
    const Sel sels[6] = {{kAnSrc, "SOURCE", 4}, {kAnChan, "CHANNEL", 4}, {kAnDet, "DETECTOR", 2},
                         {kAnAvg, "AVERAGING", 3}, {kAnTilt, "TILT", 3}, {kAnFill, "DISPLAY", 2}};
    for (int i = 0; i < 6; ++i) {
        const double x = 930 + (i % 2) * 314, y = T3 + 36 + (i / 2) * 64;
        b.label(CRect(x, y, x + 296, y + 16), sels[i].name, 11.5, col::label, kLeftText);
        b.selector(sels[i].p, CRect(x, y + 18, x + 296, y + 54), sels[i].cols, 5.0, 11.5, col::cyan);
    }

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
    b.ctx.onUserEdit = [](UiContext& u, int p, double old) {
        std::vector<double> v(u.info().params.size());
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = u.plain(static_cast<int>(i));
        for (const auto& [i, x] : linkedMoves(v, p, old)) u.setPlain(i, x);
    };
}

} // namespace
} // namespace hem::bandmotion

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM BandMotion";
        i.category = "Fx|EQ";
        const uint32_t p[4] = {0x48454D52, 0x424D4F54, 0x6C3E19D5, 0x00000001}, c[4] = {0x48454D52, 0x424D4F54, 0x6C3E19D5, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::bandmotion::params();
        i.presets = hem::bandmotion::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::bandmotion::BandMotionEngine>(); };
        i.buildUi = &hem::bandmotion::buildUi;
        i.help = {
            "BANDMOTION  -  six EQ bands that only cut (or boost) while a problem is actually there, plus HP / LP filters.",
            "Starts neutral: every GAIN 0, every RANGE 0 = nothing moves, nothing changes.",
            "1. Pick a band with BAND SELECT (or click its node on the screen). Drag the node: left / right = FREQUENCY,",
            "   up / down = GAIN (a fixed boost or cut). Mouse wheel on a node = Q (narrow or wide).",
            "2. Set RANGE (how far it may dip, e.g. -6 dB) and lower THRESHOLD until MOVING NOW shows it working on the loud bits.",
            "   ATTACK = how fast it dips, RELEASE = how fast it comes back. RELEASE MODE AUTO lets short peaks go faster.",
            "CHANNEL MODE: STEREO = both sides, MID = only the centre (vocal, kick, bass), SIDE = only the width.",
            "SIDECHAIN: INTERNAL listens to this track, EXTERNAL to the side-chain input (e.g. the kick ducks band 1 of the bass).",
            "DETECTOR BAND ONLY listens around the band's frequency, FULL RANGE to everything. SC SOLO = hear what it listens to.",
            "HP / LP: pick them in BAND SELECT. SOLO = hear what the filter removes. LINK ALL BANDS moves every band together.",
            "ANALYZER: what the screen shows (input, output or side-chain), which channel, PEAK / RMS, how it averages, tilt.",
            "MIX blends with the untouched sound, OUTPUT sets the level. MASTER BYPASS = untouched.",
        };
        using namespace hem::bandmotion;
        // every band audible: a gain on each, range + threshold so the dynamics work on the test noise; HP / LP on
        i.testSetup = {{kHpOn, 1.0}, {kLpOn, 1.0}, {kHpFreq, 60.0}, {kLpFreq, 12000.0}};
        for (int bnd = 0; bnd < kBands; ++bnd) {
            i.testSetup.push_back({bp(bnd, kGain), 3.0});
            i.testSetup.push_back({bp(bnd, kRange), -24.0});
            i.testSetup.push_back({bp(bnd, kThr), -36.0});
        }
        // EXTERNAL source and SC SOLO only differ with a side-chain input: bandmotion_sidechain;
        // LINK ALL is a faceplate move (bandmotion_link)
        i.testSkip = {kScSource, kLinkAll};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM BandMotion", 0x48454D52, 0x424D4F54, 0x6C3E19D5, 0x00000001, 0x48454D52, 0x424D4F54, 0x6C3E19D5, 0x00000002, "Fx|EQ")
