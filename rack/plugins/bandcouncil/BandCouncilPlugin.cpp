// HEM BandCouncil - plugin definition: ids, faceplate (Plate Vault "HEM BANDCOUNCIL"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandCouncilEngine.h"
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::bandc {
namespace {

const CColor kBandCol[kBandsN] = {col::cyan, col::cyan, CColor(60, 220, 120, 255), CColor(240, 200, 60, 255), col::amber, col::cyan};
const char* kBandName[kBandsN] = {"FREE 1", "BAND 2", "BAND 3", "BAND 4", "BAND 5", "FREE 6"};

double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
std::array<double, kNumParams> values(UiContext& u, bool live) {
    std::array<double, kNumParams> v{};
    for (int k = 0; k < kNumParams; ++k) v[static_cast<std::size_t>(k)] = u.plain(k);
    if (live)
        for (int b = 0; b < kBandsN; ++b) v[static_cast<std::size_t>(bandParam(b, kGain))] -= u.tele(kTGr0 + b);
    return v;
}

void small(UiBuilder& b, int p, double cx, double cy, const char* lab, CColor c, bool bip = false) {
    b.label(CRect(cx - 40, cy - 38, cx + 40, cy - 20), lab, 11.0, col::label);
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    b.knob(p, cx, cy, 32, "", k, false);
    b.valueBox(p, CRect(cx - 36, cy + 19, cx + 36, cy + 37), 10.5);
}

void bandColumn(UiBuilder& b, int band, double x0, double x1, double top, double bot) {
    const CColor c = kBandCol[band];
    const bool free = band == 0 || band == kBandsN - 1;
    b.panel(CRect(x0, top, x1, bot), kBandName[band], c, 14.0);
    const double w = (x1 - x0) / 3.0, cx[3] = {x0 + w * 0.5, x0 + w * 1.5, x0 + w * 2.5};
    double y = top + 72;
    if (free) {
        small(b, bandParam(band, kFreq), cx[0], y, "FREQ", c);
        small(b, bandParam(band, kQ), cx[1], y, "Q", c);
        y += 80;
    }
    small(b, bandParam(band, kThr), cx[0], y, "THRESHOLD", c);
    small(b, bandParam(band, kGain), cx[1], y, "GAIN", col::amber, true);
    small(b, bandParam(band, kRange), cx[2], y, "RANGE", c);
    y += 80;
    small(b, bandParam(band, kAttack), cx[0], y, "ATTACK", c);
    small(b, bandParam(band, kRelease), cx[1], y, "RELEASE", c);
    if (!free) {
        // GR needle-free readout for the crossover bands (the free bands' third slot holds the meter instead)
        b.readout(CRect(cx[2] - 38, y - 30, cx[2] + 38, y + 4), [band](UiContext& u) {
            char s[24];
            std::snprintf(s, sizeof s, "-%.1f", static_cast<double>(u.tele(kTGr0 + band)));
            return std::string(s);
        }, 12.0, c);
        b.label(CRect(cx[2] - 38, y + 8, cx[2] + 38, y + 24), "GR dB", 10.0, col::dim);
    }
    y += 52;
    MeterStyle gm;
    gm.dbMin = 0.0;
    gm.dbMax = 24.0;
    gm.reduction = true;
    gm.horizontal = true;
    b.meter(kTGr0 + band, CRect(x0 + 12, y, x1 - 12, y + 12), gm);
    y += 24;
    const double bw = (x1 - x0 - 30) / 2.0;
    b.toggle(bandParam(band, kBandBypass), CRect(x0 + 10, y, x0 + 10 + bw, y + 26), "BYPASS", 10.5, col::amber);
    b.toggle(bandParam(band, kSolo), CRect(x1 - 10 - bw, y, x1 - 10, y + 26), "SOLO", 10.5, c);
    y += 36;
    b.label(CRect(x0 + 10, y, x0 + 80, y + 14), "SC", 10.0, col::label, kLeftText);
    b.label(CRect(x0 + 92, y, x1 - 10, y + 14), "LISTEN      DETECTOR", 10.0, col::label, kLeftText);
    y += 16;
    b.selector(bandParam(band, kSc), CRect(x0 + 10, y, x0 + 84, y + 26), 2, 4.0, 10.0, c);
    b.toggle(bandParam(band, kListen), CRect(x0 + 90, y, x0 + 134, y + 26), "LSN", 10.0, col::amber);
    b.selector(bandParam(band, kDetector), CRect(x0 + 140, y, x1 - 10, y + 26), 2, 4.0, 9.0, c, {"FULL", "BAND"});
}

void buildUi(UiBuilder& b) {
    b.height(1500);
    const double Y1 = b.y1();
    b.title("HEM BANDCOUNCIL", "SIX-BAND DYNAMICS", "2 FLOATING BANDS  -  4-WAY SPLIT  -  MASTER DYNAMICS");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= graph
    hem::eqs::ui::GraphConfig g;
    g.dbTop = 24.0;
    g.dbBottom = -24.0;
    g.marks = {24, 12, 0, -12, -24};
    g.title = "INPUT SPECTRUM  -  STATIC CURVE (amber)  -  DYNAMIC CURVE (cyan, with the gain reduction)";
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return BandCouncilEngine::staticDb(values(u, false), f, rate(u)); };
    g.live = [](UiContext& u, double f) { return BandCouncilEngine::staticDb(values(u, true), f, rate(u)); };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        const double lx = u.plain(kLowX), mx = u.plain(kMidX), hx = u.plain(kHighX);
        const double centre[kBandsN] = {u.plain(bandParam(0, kFreq)), std::sqrt(20.0 * lx), std::sqrt(lx * mx), std::sqrt(mx * hx), std::sqrt(hx * 20000.0),
                                        u.plain(bandParam(5, kFreq))};
        for (int k = 0; k < kBandsN; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = centre[k];
            n.db = u.plain(bandParam(k, kGain)) - u.tele(kTGr0 + k);
            n.col = kBandCol[k];
            n.fParam = k == 0 || k == kBandsN - 1 ? bandParam(k, kFreq) : -1;
            n.gParam = bandParam(k, kGain);
            n.qParam = k == 0 || k == kBandsN - 1 ? bandParam(k, kQ) : -1;
            n.label = std::to_string(k + 1);
            n.on = u.plain(bandParam(k, kBandBypass)) < 0.5;
            v.push_back(n);
        }
        return v;
    };
    g.key = [](UiContext& u) {
        double k = hem::eqs::ui::paramKey(u);
        for (int bi = 0; bi < kBandsN; ++bi) k += u.tele(kTGr0 + bi) * (bi + 3) * 0.37;
        return k;
    };
    b.add(new hem::eqs::ui::EqGraph(CRect(120, 298, 1558, 560), b.ctx, g));

    // ================= six band columns
    const double cT = 572, cB = 1002, gap = 8.0, cw = (1558 - 120 - 5 * gap) / 6.0;
    for (int k = 0; k < kBandsN; ++k) bandColumn(b, k, 120 + k * (cw + gap), 120 + k * (cw + gap) + cw, cT, cB);

    // ================= CROSSOVER | MASTER | OUTPUT | MASTER BYPASS
    const double r3T = 1014, r3B = Y1 - 74, ky = r3T + 110;
    b.panel(CRect(120, r3T, 560, r3B), "CROSSOVER (BANDS 2-5)", col::cyan, 14.0);
    const int xp[4] = {kLowX, kMidX, kHighX, kXQ};
    const char* xn[4] = {"LOW XOVER", "MID XOVER", "HIGH XOVER", "XOVER Q"};
    for (int k = 0; k < 4; ++k) {
        KnobStyle ks;
        ks.arc = col::cyan;
        b.knob(xp[k], 175 + k * 108.0, ky, 50, xn[k], ks, true);
    }
    b.panel(CRect(572, r3T, 1250, r3B), "MASTER", col::amber, 14.0);
    const int mp[5] = {kMThr, kMGain, kMRange, kMAttack, kMRelease};
    const char* mn[5] = {"THRESHOLD", "GAIN", "RANGE", "ATTACK", "RELEASE"};
    for (int k = 0; k < 5; ++k) {
        KnobStyle ks;
        ks.arc = col::amber;
        ks.bipolar = mp[k] == kMGain;
        b.knob(mp[k], 625 + k * 88.0, ky, 44, mn[k], ks, true);
    }
    b.label(CRect(1062, r3T + 34, 1240, r3T + 50), "RELEASE MODE", 10.5, col::label, kLeftText);
    b.selector(kMRelMode, CRect(1062, r3T + 52, 1240, r3T + 76), 2, 4.0, 10.5, col::amber);
    b.label(CRect(1062, r3T + 86, 1240, r3T + 102), "BEHAVIOR", 10.5, col::label, kLeftText);
    b.selector(kMBehavior, CRect(1062, r3T + 104, 1240, r3T + 128), 2, 4.0, 10.5, col::amber);
    b.label(CRect(1062, r3T + 138, 1240, r3T + 154), "KNEE", 10.5, col::label, kLeftText);
    b.selector(kMKnee, CRect(1062, r3T + 156, 1240, r3T + 180), 2, 4.0, 10.5, col::amber);
    b.readout(CRect(1062, r3B - 46, 1240, r3B - 18), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "MASTER GR %.1f dB", static_cast<double>(u.tele(kTMGr)));
        return std::string(s);
    }, 11.0, col::amber);
    b.panel(CRect(1262, r3T, 1440, r3B), "OUTPUT", col::cyan, 14.0);
    FaderStyle fs;
    fs.glow = col::cyan;
    fs.zeroFrac = 0.5;
    b.fader(kOutput, CRect(1278, r3T + 40, 1320, r3B - 50), fs);
    b.valueBox(kOutput, CRect(1270, r3B - 44, 1340, r3B - 18), 11.0);
    MeterStyle ms;
    ms.dbMin = -48;
    ms.dbMax = 0;
    ms.segments = 20;
    b.meter(kTOutL, CRect(1360, r3T + 70, 1374, r3B - 20), ms);
    b.meter(kTOutR, CRect(1380, r3T + 70, 1394, r3B - 20), ms);
    b.label(CRect(1344, r3T + 32, 1436, r3T + 48), "CLIP", 10.5, col::label);
    b.live(CRect(1352, r3T + 48, 1430, r3T + 68), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, CRect(r.left + 4, r.top, r.left + 20, r.top + 16), CColor(255, 60, 60, 255), u.tele(kTClipL) > 0.5f);
        skin::led(c, u, CRect(r.left + 26, r.top, r.left + 42, r.top + 16), CColor(255, 60, 60, 255), u.tele(kTClipR) > 0.5f);
    }, [](UiContext& u) { return u.tele(kTClipL) + 2.0 * u.tele(kTClipR); });
    {
        auto* rs = new Button(CRect(1400, r3B - 46, 1434, r3B - 20), b.ctx, Button::Mode::Local, -1, 0, "R", 11.0, col::cyan);
        UiContext* c = &b.ctx;
        rs->onPress = [c] { c->action(1); };
        b.add(rs);
    }
    b.panel(CRect(1452, r3T, 1558, r3B), "BYPASS", col::cyan, 13.0);
    b.toggle(kBypass, CRect(1462, r3T + 60, 1548, r3T + 130), "MASTER", 12.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::bandc

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM BandCouncil";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x42434E43, 0x5A07E3B1, 0x00000001}, c[4] = {0x48454D52, 0x42434E43, 0x5A07E3B1, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::bandc::params();
        i.presets = hem::bandc::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::bandc::BandCouncilEngine>(); };
        i.buildUi = &hem::bandc::buildUi;
        i.help = {
            "BANDCOUNCIL  -  six bands of dynamics: tames what gets too loud, only where it gets too loud.",
            "Starts neutral: every THRESHOLD at 0 dB means nothing is touched until you bring one down.",
            "BAND 2-5: the sound split into lows / low-mids / high-mids / highs at the CROSSOVER frequencies.",
            "FREE 1 / FREE 6: two floating bands you place anywhere (FREQ, Q) - great for 808 boom or harsh hats.",
            "Per band: THRESHOLD (lower = works sooner), GAIN (boost / cut that band), RANGE (the most it may pull down),",
            "      ATTACK / RELEASE (speed), BYPASS, SOLO (hear only that band), SC INT / EXT (listen to this track or the",
            "      side-chain), LSN = LISTEN (hear what the band is reacting to), DETECTOR FULL / BAND (whole sound or its own range).",
            "MASTER: a compressor on everything after the bands. RELEASE MODE AUTO adapts, BEHAVIOR SMOOTH / FAST, KNEE.",
            "OUTPUT fader, CLIP lamps (R resets them), MASTER BYPASS = untouched. Drag the dots on the screen to move bands.",
            "No delay added. Click this page to close it.",
        };
        using namespace hem::bandc;
        // every control audible on the test signal: all thresholds inside the signal, gains and FREE bells moved
        for (int k = 0; k < kBandsN; ++k) {
            i.testSetup.push_back({bandParam(k, kThr), -22.0});
            i.testSetup.push_back({bandParam(k, kRange), 24.0});
            i.testSetup.push_back({bandParam(k, kGain), 3.0});
            i.testSetup.push_back({bandParam(k, kDetector), kFullRange});
        }
        i.testSetup.push_back({kMThr, -24.0});
        i.testSetup.push_back({kMRange, 1.0});
        i.testSetup.push_back({kMKnee, kHardKnee});
        // SC EXT needs a side-chain signal (the generic test has none): proven by test_bandcouncil "external side-chain"
        for (int k = 0; k < kBandsN; ++k) i.testSkip.push_back(bandParam(k, kSc));
        // the crossover bands' FREQ / Q are hidden (only the FREE bands have them)
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM BandCouncil", 0x48454D52, 0x42434E43, 0x5A07E3B1, 0x00000001, 0x48454D52, 0x42434E43, 0x5A07E3B1, 0x00000002, "Fx|Dynamics")
