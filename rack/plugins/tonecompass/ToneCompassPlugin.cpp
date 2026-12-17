// HEM ToneCompass - plugin definition: ids, faceplate (Plate Vault "HEM TONECOMPASS"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"
#include "ToneCompassEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::tonecompass {
namespace {

double db2(double m2) { return 10.0 * std::log10(std::max(m2, 1e-30)); }

// processing curve at f: filters + nodes + the automatic bells (curve 1)
double processingDb(UiContext& u, double f) {
    using namespace hem::dsp;
    double d = 0.0;
    const int hs = static_cast<int>(std::lround(u.plain(kHpSlope))), ls = static_cast<int>(std::lround(u.plain(kLpSlope)));
    const int order[4] = {1, 2, 4, 8};
    const double hp = u.plain(kHpFreq), lp = u.plain(kLpFreq);
    if (hp > 20.0 + 1e-6) {
        const double W = f / hp;
        d += -10.0 * std::log10(1.0 + std::pow(W, -2.0 * order[hs]));
    }
    if (lp < 20000.0 - 1e-6) {
        const double W = f / lp;
        d += -10.0 * std::log10(1.0 + std::pow(W, 2.0 * order[ls]));
    }
    for (int n = 0; n < kNodes; ++n) {
        if (u.plain(np(n, kNOn)) < 0.5) continue;
        const double g = u.plain(np(n, kNGain)), q = u.plain(np(n, kNQ)), W = f / u.plain(np(n, kNFreq));
        switch (static_cast<int>(std::lround(u.plain(np(n, kNType))))) {
        case kLowShelf: d += db2(proto::lowShelf(g, q).mag2(W)); break;
        case kHighShelf: d += db2(proto::highShelf(g, q).mag2(W)); break;
        case kPeaking: d += db2(proto::peak(g, q * (1.0 + std::fabs(g) / 6.0)).mag2(W)); break;
        default: d += db2(proto::peak(g, q).mag2(W)); break;
        }
    }
    for (int b = 0; b < kBands; ++b) {
        const double g = u.tele(kTGainA + b);
        if (g != 0.0) d += db2(proto::peak(g, kBellQ).mag2(f / bandFreq(b)));
    }
    return d;
}

// target shape at f (mean 0), interpolated between band centres
double targetDb(UiContext& u, double f) {
    if (u.plain(kShowTarget) < 0.5) return -1000.0;
    double t[kBands], m = 0.0;
    for (int b = 0; b < kBands; ++b) m += (t[b] = u.tele(kTTarget + b));
    m /= kBands;
    const double x = std::clamp(15.0 * std::log(f / 25.0) / std::log(640.0), 0.0, 15.0);
    const int i = std::min(static_cast<int>(x), 14);
    const double fr = x - i;
    return (t[i] * (1.0 - fr) + t[i + 1] * fr) - m;
}

void buildUi(UiBuilder& b) {
    b.height(1710);
    const double Y1 = b.y1();
    b.title("HEM TONECOMPASS", "INTELLIGENT TONAL SHAPING", "LEARNS A TARGET  -  STEERS THE TONE TOWARD IT");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc, kab = ka;
    kcb.bipolar = true;
    kab.bipolar = true;
    const double T = 298;

    // ================= target row
    b.label(CRect(120, T - 2, 400, T + 12), "INSTRUMENT", 10.0, col::label);
    b.stepper(kInstrument, CRect(120, T + 12, 400, T + 42), 13.0);
    b.label(CRect(410, T - 2, 620, T + 12), "CATEGORY", 10.0, col::label);
    b.stepper(kCategory, CRect(410, T + 12, 620, T + 42), 13.0);
    b.toggle(kLearn, CRect(632, T + 12, 730, T + 42), "LEARN", 12.0, col::amber);
    b.readout(CRect(632, T - 4, 730, T + 10), [](UiContext& u) {
        if (u.plain(kLearn) < 0.5) return std::string("play, then LEARN");
        char s[24];
        std::snprintf(s, sizeof s, "learning %.0f s", static_cast<double>(u.tele(kTLearnSec)));
        return std::string(s);
    }, 9.0, col::amber, false);
    b.toggle(kShowTarget, CRect(742, T + 12, 870, T + 42), "SHOW TARGET", 11.0, col::amber);
    b.label(CRect(882, T - 2, 1150, T + 12), "TARGET  (lit dot = learned)", 10.0, col::label);
    b.selector(kTarget, CRect(882, T + 12, 1150, T + 42), 5, 4.0, 12.0, col::amber);
    b.live(CRect(882, T + 44, 1150, T + 50), [](CDrawContext* c, const CRect& r, UiContext& u) {
        for (int s = 0; s < kSlots; ++s) {
            const double w = r.getWidth() / kSlots;
            const double cx = r.left + w * (s + 0.5);
            skin::led(c, u, CRect(cx - 3, r.top, cx + 3, r.bottom), col::amber, u.plain(slotFlag(s)) > 0.5);
        }
    }, [](UiContext& u) {
        double k = 0.0;
        for (int s = 0; s < kSlots; ++s) k += u.plain(slotFlag(s)) * (s + 1);
        return k;
    });
    b.action(1, CRect(1162, T + 12, 1300, T + 42), "RESET CURVE", 11.0, col::amber);
    b.toggle(kLockTarget, CRect(1312, T + 12, 1440, T + 42), "LOCK TARGET", 11.0, col::amber);
    b.readout(CRect(1450, T + 12, 1558, T + 42), [](UiContext& u) {
        return std::string(u.plain(slotFlag(static_cast<int>(std::lround(u.plain(kTarget))))) > 0.5 ? "LEARNED" : "BUILT-IN");
    }, 10.5, col::cyan, true);

    // ================= screen
    const double G = T + 56, G2 = T + 392;
    {
        eqs::ui::GraphConfig g;
        g.title = "INPUT (spectrum)  -  TARGET (amber)  -  PROCESSING (cyan)  -  drag nodes 1-8";
        g.dbTop = 24.0;
        g.dbBottom = -24.0;
        g.marks = {24, 12, 0, -12, -24};
        g.spectrum = kTSpec;
        g.spectrumOn = [](UiContext& u) { return u.plain(kShowInput) > 0.5; };
        g.curveOn = [](UiContext& u) { return u.plain(kShowProc) > 0.5; };
        g.curve = [](UiContext& u, double f) { return processingDb(u, f); };
        g.live = [](UiContext& u, double f) { return targetDb(u, f); };
        g.nodes = [](UiContext& u) {
            std::vector<eqs::ui::GraphNode> v;
            for (int n = 0; n < kNodes; ++n) {
                eqs::ui::GraphNode nd;
                nd.f = u.plain(np(n, kNFreq));
                nd.db = u.plain(np(n, kNGain));
                nd.fParam = np(n, kNFreq);
                nd.gParam = np(n, kNGain);
                nd.qParam = np(n, kNQ);
                nd.on = u.plain(np(n, kNOn)) > 0.5;
                nd.col = static_cast<int>(std::lround(u.plain(kSel))) == n ? col::amber : col::cyan;
                nd.label = std::to_string(n + 1);
                nd.selParam = kSel;
                nd.selValue = n;
                v.push_back(nd);
            }
            return v;
        };
        g.key = [](UiContext& u) {
            double k = eqs::ui::paramKey(u);
            for (int i = 0; i < 3 * kBands; ++i) k += u.tele(kTTarget + i) * (i + 1);
            return k;
        };
        b.add(new eqs::ui::EqGraph(CRect(120, G, 1558, G2), b.ctx, g));
    }
    {
        // zone names under the screen, centred on each zone (plot spans x 166 .. 1542, 20 Hz .. 20 kHz)
        auto xOf = [](double f) { return 166.0 + std::log(f / 20.0) / std::log(1000.0) * (1542.0 - 166.0); };
        const double zb[5] = {20, 250, 2000, 6000, 20000};
        const char* zn[4] = {"LOW", "FUNDAMENTAL", "HARMONICS", "AIR"};
        for (int z = 0; z < 4; ++z) {
            const double x0 = xOf(zb[z]), x1 = xOf(zb[z + 1]);
            b.label(CRect(x0 + 2, G2 + 2, x1 - 2, G2 + 16), zn[z], 10.0, z % 2 ? col::amber : col::cyan);
        }
    }

    // ================= processing
    const double C = G2 + 24, C2 = C + 246;
    b.panel(CRect(120, C, 860, C2), "PROCESSING", col::cyan, 15.0);
    b.knob(kAmount, 220, C + 110, 110, "AMOUNT", ka, true, "0", "200%");
    b.knob(kCut, 380, C + 96, 72, "CUT", kc, true, "-24", "0");
    b.toggle(kHearCut, CRect(330, C + 182, 430, C + 210), "HEAR CHANGE", 9.5, col::cyan);
    b.knob(kBoost, 520, C + 96, 72, "BOOST", kc, true, "0", "+24");
    b.toggle(kHearBoost, CRect(470, C + 182, 570, C + 210), "HEAR CHANGE", 9.5, col::cyan);
    b.knob(kDynStatic, 680, C + 96, 72, "DYNAMIC - STATIC", kc, true, "DYN", "STAT");
    b.label(CRect(600, C + 186, 850, C + 202), "0 = moment to moment, 100 = one fixed curve", 9.0, col::dim);
    b.panel(CRect(872, C, 1558, C2), "SELECTED NODE", col::amber, 15.0);
    b.selector(kSel, CRect(890, C + 34, 1540, C + 62), 8, 4.0, 12.0, col::amber);
    for (int n = 0; n < kNodes; ++n) {
        b.beginPage(kSel, n);
        b.knob(np(n, kNFreq), 960, C + 128, 64, "FREQUENCY", kc, true, "20", "20k");
        b.knob(np(n, kNGain), 1080, C + 128, 64, "GAIN", kcb, true, "-24", "+24");
        b.knob(np(n, kNQ), 1200, C + 128, 64, "Q", kc, true, "0.1", "10");
        b.selector(np(n, kNType), CRect(1262, C + 80, 1540, C + 140), 2, 4.0, 10.5, col::cyan, {"LOW SHELF", "BELL", "PEAKING", "HIGH SHELF"});
        b.toggle(np(n, kNOn), CRect(1262, C + 150, 1360, C + 178), "ENABLE", 11.0, col::cyan);
        b.endPage();
    }
    b.toggle(kSolo, CRect(1372, C + 150, 1450, C + 178), "SOLO", 11.0, col::amber);
    b.action(2, CRect(1462, C + 150, 1540, C + 178), "DELETE", 11.0, CColor(255, 90, 90, 255));
    b.label(CRect(890, C + 214, 1540, C + 232), "SOLO plays only the selected node's band; DELETE flattens and switches it off", 9.0, col::dim);

    // ================= filters | zones | tilt
    const double D = C2 + 12, D2 = D + 230;
    b.panel(CRect(120, D, 520, D2), "FILTERS", col::cyan, 15.0);
    b.knob(kHpFreq, 220, D + 94, 72, "HIGH PASS", kc, true, "OFF", "20k");
    b.selector(kHpSlope, CRect(150, D + 178, 290, D + 204), 4, 3.0, 10.0, col::cyan);
    b.knob(kLpFreq, 420, D + 94, 72, "LOW PASS", kc, true, "1k", "OFF");
    b.selector(kLpSlope, CRect(350, D + 178, 490, D + 204), 4, 3.0, 10.0, col::cyan);
    b.label(CRect(140, D + 206, 500, D + 222), "slope dB / octave", 9.0, col::dim);
    b.panel(CRect(532, D, 1080, D2), "ZONE LIMITS  (automatic cut / boost)", col::amber, 14.0);
    const char* zn[kZones] = {"LOW", "LOW-MID", "HIGH-MID", "HIGH"};
    for (int z = 0; z < kZones; ++z) {
        const double cx = 600 + z * 134;
        b.label(CRect(cx - 60, D + 30, cx + 60, D + 46), zn[z], 11.0, z % 2 ? col::amber : col::cyan);
        b.knob(zp(z, 0), cx - 30, D + 96, 46, "CUT", kc, true);
        b.knob(zp(z, 1), cx + 30, D + 166, 46, "BOOST", ka, true);
    }
    b.panel(CRect(1092, D, 1558, D2), "TILT", col::cyan, 15.0);
    b.selector(kTiltMode, CRect(1110, D + 34, 1540, D + 62), 4, 4.0, 11.0, col::cyan);
    b.knob(kPivot, 1180, D + 130, 66, "PIVOT", kc, true, "50", "10k");
    b.knob(kTilt, 1325, D + 130, 66, "TILT AMOUNT", kcb, true, "-12", "+12");
    b.knob(kOffset, 1470, D + 130, 66, "OFFSET", kcb, true, "-12", "+12");

    // ================= mix aware | advanced
    const double E = D2 + 12, E2 = Y1 - 74;
    b.panel(CRect(120, E, 420, E2), "MIX AWARE / SIDE-CHAIN", col::amber, 13.0);
    b.toggle(kScOn, CRect(136, E + 36, 260, E + 64), "ENABLE", 11.0, col::amber);
    b.toggle(kScListen, CRect(136, E + 72, 260, E + 100), "LISTEN", 11.0, col::amber);
    b.readout(CRect(136, E + 108, 260, E + 130), [](UiContext& u) {
        return std::string(u.tele(kTSide) > 0.5f ? "SIDE-CHAIN IN" : "no side-chain");
    }, 9.5, col::dim, false);
    b.knob(kScLevel, 200, E + 200, 56, "LEVEL", ka, true, "-60", "0");
    MeterStyle ms;
    ms.dbMin = -60.0;
    ms.dbMax = 0.0;
    ms.segments = 24;
    b.label(CRect(290, E + 30, 410, E + 46), "INPUT", 10.5, col::label);
    b.meter(kTInL, CRect(320, E + 52, 334, E2 - 30), ms);
    b.meter(kTInR, CRect(346, E + 52, 360, E2 - 30), ms);
    b.label(CRect(300, E2 - 26, 380, E2 - 10), "L    R", 9.5, col::dim);

    b.panel(CRect(432, E, 1558, E2), "ADVANCED", col::cyan, 15.0);
    const int kn[7] = {kAttack, kRelease, kDetail, kMix, kBalance, kInGain, kOutGain};
    const char* kl[7] = {"ATTACK", "RELEASE", "DETAIL", "WET / DRY", "BALANCE", "INPUT GAIN", "OUTPUT GAIN"};
    const char* k0[7] = {"0.1", "10", "0", "DRY", "L", "-24", "-24"};
    const char* k1[7] = {"500", "5k", "100", "WET", "R", "+24", "+24"};
    for (int i = 0; i < 7; ++i) {
        const bool bip = kn[i] == kBalance || kn[i] == kInGain || kn[i] == kOutGain;
        b.knob(kn[i], 510 + i * 136, E + 86, 58, kl[i], bip ? kcb : kc, true, k0[i], k1[i]);
    }
    const double tw = 116;
    const int tg[4] = {kAutoMakeup, kLimiter, kLock, kPolarity};
    const char* tl[4] = {"AUTO MAKEUP", "LIMITER", "LOCK CURVE", "POLARITY"};
    for (int i = 0; i < 4; ++i) b.toggle(tg[i], CRect(450 + i * (tw + 8), E + 160, 450 + i * (tw + 8) + tw, E + 188), tl[i], 10.5, col::cyan);
    b.selector(kStereo, CRect(950, E + 160, 1400, E + 188), 3, 4.0, 10.5, col::amber);
    b.label(CRect(450, E + 202, 560, E + 218), "DISPLAY", 10.0, col::label, kLeftText);
    b.toggle(kShowInput, CRect(520, E + 198, 640, E + 224), "INPUT", 10.0, col::cyan);
    b.toggle(kShowTarget, CRect(648, E + 198, 768, E + 224), "TARGET", 10.0, col::amber);
    b.toggle(kShowProc, CRect(776, E + 198, 896, E + 224), "PROCESSING", 10.0, col::cyan);
    b.readout(CRect(910, E + 198, 1150, E + 224), [](UiContext& u) {
        char s[48];
        std::snprintf(s, sizeof s, "makeup %+.1f dB  limiter -%.1f dB", static_cast<double>(u.tele(kTMakeup)), static_cast<double>(u.tele(kTLimGr)));
        return std::string(s);
    }, 9.5, col::dim, false);
    b.toggle(kBypass, CRect(1162, E + 198, 1400, E + 228), "MASTER BYPASS", 11.0, col::cyan);
    b.label(CRect(1420, E + 30, 1550, E + 46), "OUTPUT", 10.5, col::label);
    b.meter(kTOutL, CRect(1460, E + 52, 1474, E2 - 30), ms);
    b.meter(kTOutR, CRect(1486, E + 52, 1500, E2 - 30), ms);
    b.label(CRect(1440, E2 - 26, 1520, E2 - 10), "L    R", 9.5, col::dim);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::tonecompass

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ToneCompass";
        i.category = "Fx|EQ";
        const uint32_t p[4] = {0x48454D52, 0x54434D50, 0x3E81A6D2, 0x00000001}, c[4] = {0x48454D52, 0x54434D50, 0x3E81A6D2, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::tonecompass::params();
        i.presets = hem::tonecompass::presets();
        i.makeEngine = [] { return std::make_unique<hem::tonecompass::ToneCompassEngine>(); };
        i.buildUi = &hem::tonecompass::buildUi;
        i.sidechain = true;
        i.help = {
            "TONECOMPASS  -  listens to your track and gently steers its tone toward a target shape.",
            "Starts with AMOUNT 0 = nothing changes. Pick INSTRUMENT (what it is) and CATEGORY (the flavour), then raise AMOUNT.",
            "Or LEARN your own target: play a reference you love, press LEARN, let it play, press LEARN again. It is saved in TARGET 1-5.",
            "CUT / BOOST: the most it may cut or boost anywhere. HEAR CHANGE plays only what the cuts (or boosts) are doing.",
            "DYNAMIC - STATIC: 0 follows the music moment to moment (ATTACK / RELEASE), 100 sets one fixed curve.",
            "ZONE LIMITS fine-tune how far it may go in the lows, low-mids, high-mids and highs. DETAIL: 100 = precise, 0 = broad.",
            "Nodes 1-8 are your own EQ: drag them on the screen or pick one in SELECTED NODE. TILT / OFFSET shape everything at once.",
            "MIX AWARE: feed the rest of the mix to the side-chain; it makes room where the mix is busy (LEVEL = how busy counts).",
            "STEREO: LINKED (one curve), SPLIT L/R or M/S (two). AUTO MAKEUP keeps the loudness, LIMITER stops overs. No latency.",
        };
        using namespace hem::tonecompass;
        i.testSetup = {{kAmount, 200.0}, {kCut, -0.3}, {kBoost, 0.3}, {kTilt, 2.0}, {kHpFreq, 40.0}, {kLpFreq, 16000.0}, {kAttack, 5.0}};
        for (int n = 0; n < kNodes; ++n) i.testSetup.push_back({np(n, kNGain), n % 2 ? -2.0 : 2.0});
        // LEARN / RESET only write the learned TARGET slots (tonecompass_learn_target); LISTEN / MIX AWARE need a side-chain
        // (tonecompass_mix_aware); LOCK TARGET guards LEARN only; LOCK freezes a curve that has already settled (tonecompass_lock);
        // TARGET slots are all built-in until learned; SELECTED NODE only picks what SOLO plays (tonecompass_nodes_and_solo);
        // the test signal's R is 0.9 x L, so SPLIT / M/S find the same shape (tonecompass_stereo_modes); the LIMITER needs
        // overs (tonecompass_makeup_limiter)
        // CUT / BOOST are held tight here so they bind; the zone limits then cannot, and are proven in
        // tonecompass_steers_toward_the_target
        i.testSkip = {kLearn, kLockTarget, kScOn, kScLevel, kScListen, kLock, kTarget, kSel, kStereo, kLimiter};
        for (int z = 0; z < kZones; ++z) {
            i.testSkip.push_back(zp(z, 0));
            i.testSkip.push_back(zp(z, 1));
        }
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ToneCompass", 0x48454D52, 0x54434D50, 0x3E81A6D2, 0x00000001, 0x48454D52, 0x54434D50, 0x3E81A6D2, 0x00000002, "Fx|EQ")
