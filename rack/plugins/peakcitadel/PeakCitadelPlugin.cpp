// HEM PeakCitadel - plugin definition: ids, faceplate (Plate Vault "HEM PEAKCITADEL"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EqGraphUi.h"
#include "PeakCitadelEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::peakcitadel {
namespace {

const CColor kBandCol[kBands] = {CColor(255, 140, 0, 255), CColor(255, 196, 60, 255), CColor(0, 240, 255, 255), CColor(90, 170, 255, 255),
                                 CColor(200, 120, 255, 255)};

int bandOf(UiContext& u, double f) {
    for (int k = 0; k < 4; ++k)
        if (f < u.plain(kXover1 + k)) return k;
    return 4;
}

std::string fmtHz(double f) {
    char s[24];
    if (f >= 1000.0) std::snprintf(s, sizeof s, "%.1fk", f / 1000.0);
    else std::snprintf(s, sizeof s, "%.0f", f);
    return s;
}

void bandPanel(UiBuilder& b, int band, double x0, double x1, double top, double bottom) {
    const CColor c = kBandCol[band];
    char t[24];
    std::snprintf(t, sizeof t, "BAND %d", band + 1);
    b.panel(CRect(x0, top, x1, bottom), t, c, 15.0);
    b.readout(CRect(x0 + 10, top + 30, x1 - 10, top + 50), [band](UiContext& u) {
        const double lo = band == 0 ? 20.0 : u.plain(kXover1 + band - 1), hi = band == 4 ? 20000.0 : u.plain(kXover1 + band);
        return fmtHz(lo) + " - " + fmtHz(hi) + " Hz";
    }, 10.5, col::dim, false);
    KnobStyle k;
    k.arc = c;
    KnobStyle kb = k;
    kb.bipolar = true;
    const double cxL = x0 + 58, cxR = x1 - 58;
    b.knob(bp(band, kBGain), cxL, top + 110, 64, "GAIN", kb, true, "-18", "+18");
    b.knob(bp(band, kBShare), cxR, top + 110, 64, "SHARE", k, true, "0", "100");
    b.knob(bp(band, kBRelease), cxL, top + 270, 64, "RELEASE", k, true, "0.1", "2k");
    b.toggle(bp(band, kBLink), CRect(cxR - 46, top + 248, cxR + 46, top + 278), "LINK", 11.0, c);
    b.label(CRect(cxR - 56, top + 282, cxR + 56, top + 296), "= master release", 9.0, col::dim);
    // IN / GR / OUT meters
    const double mt = top + 366, mb = bottom - 52, mw = 16.0;
    const double xs[3] = {x0 + 44, (x0 + x1) / 2.0 - mw / 2.0, x1 - 44 - mw};
    MeterStyle lvl;
    lvl.dbMin = -48.0;
    lvl.dbMax = 6.0;
    lvl.segments = 18;
    MeterStyle gr;
    gr.dbMin = 0.0;
    gr.dbMax = 24.0;
    gr.reduction = true;
    gr.holdSlot = kTBand + 4 * band + 3;
    b.meter(kTBand + 4 * band, CRect(xs[0], mt, xs[0] + mw, mb), lvl);
    b.meter(kTBand + 4 * band + 1, CRect(xs[1], mt, xs[1] + mw, mb), gr);
    b.meter(kTBand + 4 * band + 2, CRect(xs[2], mt, xs[2] + mw, mb), lvl);
    const char* names[3] = {"IN", "GR", "OUT"};
    for (int i = 0; i < 3; ++i) b.label(CRect(xs[i] - 20, mt - 20, xs[i] + mw + 20, mt - 4), names[i], 10.0, col::label);
    b.readout(CRect(x0 + 30, bottom - 42, x1 - 30, bottom - 14), [band](UiContext& u) {
        char s[24];
        std::snprintf(s, sizeof s, "GR -%.1f dB", static_cast<double>(u.tele(kTBand + 4 * band + 1)));
        return std::string(s);
    }, 12.0, c, true);
}

void buildUi(UiBuilder& b) {
    b.height(1790);
    const double Y1 = b.y1();
    b.title("HEM PEAKCITADEL", "BROADBAND & MULTIBAND LIMITING", "LOOK-AHEAD  -  5 BANDS  -  TRUE PEAK  -  DITHER");
    b.toolBar(CRect(262, 246, 1416, 286));
    const double T = 298;

    // ================= mode + screen
    b.label(CRect(120, T + 6, 220, T + 30), "MODE", 12.0, col::label, kLeftText);
    b.selector(kMode, CRect(190, T, 700, T + 36), 3, 6.0, 13.0, col::amber);
    b.readout(CRect(720, T + 4, 1558, T + 32), [](UiContext& u) {
        const int m = static_cast<int>(std::lround(u.plain(kMode)));
        return std::string(m == kBasic       ? "one broadband limiter - band controls are not used"
                           : m == kAdvanced ? "broadband audio, the limiter HEARS the bands through their GAINs"
                                            : "5 bands share the limiting by SHARE and ISOLATION");
    }, 11.0, col::dim, false);
    {
        eqs::ui::GraphConfig g;
        g.title = "INPUT SPECTRUM  -  GAIN REDUCTION PER BAND (line)  -  HOLD (dots)  -  drag 1-4 to move the crossovers";
        g.dbTop = 6.0;
        g.dbBottom = -84.0;
        g.marks = {0, -12, -24, -36, -48, -60, -72, -84};
        g.spectrum = kTSpec;
        g.live = [](UiContext& u, double f) { return -4.0 * u.tele(kTBand + 4 * bandOf(u, f) + 1); };
        g.curve = [](UiContext& u, double f) { return -4.0 * u.tele(kTBand + 4 * bandOf(u, f) + 3); };
        g.nodes = [](UiContext& u) {
            std::vector<eqs::ui::GraphNode> v;
            for (int k = 0; k < 4; ++k) {
                eqs::ui::GraphNode n;
                n.f = u.plain(kXover1 + k);
                n.db = -78.0;
                n.fParam = kXover1 + k;
                n.col = kBandCol[k + 1];
                n.label = std::to_string(k + 1);
                v.push_back(n);
            }
            return v;
        };
        g.key = [](UiContext& u) {
            double k = eqs::ui::paramKey(u);
            for (int i = 0; i < 4 * kBands; ++i) k += u.tele(kTBand + i) * (i + 1);
            return k;
        };
        b.add(new eqs::ui::EqGraph(CRect(120, T + 46, 1558, T + 366), b.ctx, g));
    }
    b.label(CRect(1300, T + 370, 1558, T + 384), "GR scale: 1 dB per 4 grid dB", 9.0, col::dim, kRightText);

    // ================= THRESHOLD | 5 bands | CEILING
    const double R = T + 388, R2 = R + 560;
    FaderStyle fa;
    fa.glow = col::amber;
    b.panel(CRect(120, R, 252, R2), "THRESHOLD", col::amber, 13.0);
    b.fader(kThreshold, CRect(164, R + 44, 208, R2 - 120), fa);
    b.valueBox(kThreshold, CRect(140, R2 - 112, 232, R2 - 86), 11.0);
    b.toggle(kLink, CRect(140, R2 - 74, 232, R2 - 44), "LINK", 11.0, col::amber);
    b.label(CRect(124, R2 - 38, 248, R2 - 22), "+12 quiet  -60 loud", 8.5, col::dim);
    const double bw = (1426.0 - 262.0 - 4 * 8.0) / 5.0;
    for (int band = 0; band < kBands; ++band) {
        const double x0 = 262.0 + band * (bw + 8.0);
        bandPanel(b, band, x0, x0 + bw, R, R2);
    }
    FaderStyle fc;
    fc.glow = col::cyan;
    b.panel(CRect(1436, R, 1558, R2), "CEILING", col::cyan, 13.0);
    b.fader(kCeiling, CRect(1475, R + 44, 1519, R2 - 120), fc);
    b.valueBox(kCeiling, CRect(1450, R2 - 112, 1544, R2 - 86), 11.0);
    b.toggle(kLink, CRect(1450, R2 - 74, 1544, R2 - 44), "LINK", 11.0, col::cyan);
    b.label(CRect(1440, R2 - 38, 1554, R2 - 22), "dBFS, 0 .. -48", 8.5, col::dim);

    // ================= crossovers / isolation / release   |   behaviour selectors
    const double S = R2 + 12, S2 = S + 210;
    KnobStyle kc;
    kc.arc = col::cyan;
    KnobStyle ka;
    ka.arc = col::amber;
    b.panel(CRect(120, S, 900, S2), "CROSSOVERS  -  ISOLATION  -  MASTER RELEASE", col::cyan, 13.0);
    const char* xl[4] = {"XOVER 1", "XOVER 2", "XOVER 3", "XOVER 4"};
    const char* xmin[4] = {"20", "50", "500", "2k"};
    const char* xmax[4] = {"500", "2k", "5k", "20k"};
    for (int k = 0; k < 4; ++k) {
        KnobStyle s;
        s.arc = kBandCol[k + 1];
        b.knob(kXover1 + k, 190 + k * 118, S + 100, 66, xl[k], s, true, xmin[k], xmax[k]);
    }
    b.knob(kIsolation, 680, S + 100, 66, "ISOLATION", ka, true, "0", "100");
    b.knob(kMasterRelease, 810, S + 100, 66, "MASTER REL", kc, true, "0.1", "2k");
    b.panel(CRect(912, S, 1558, S2), "BEHAVIOUR", col::amber, 13.0);
    const auto row = [&b](int p, const char* name, double y, CColor c) {
        b.label(CRect(926, y + 6, 1090, y + 28), name, 11.0, col::label, kLeftText);
        b.selector(p, CRect(1092, y, 1544, y + 34), 3, 5.0, 11.0, c);
    };
    row(kRelBehavior, "RELEASE BEHAVIOR", S + 40, col::cyan);
    row(kProfile, "PROFILE", S + 94, col::amber);
    row(kDomain, "DOMAIN", S + 148, col::cyan);

    // ================= dither / quantize / shaping   |   output
    const double D = S2 + 12, D2 = Y1 - 74;
    b.panel(CRect(120, D, 900, D2), "DITHER  -  QUANTIZE  -  NOISE SHAPING", col::cyan, 13.0);
    b.label(CRect(136, D + 36, 380, D + 52), "DITHER", 10.5, col::label);
    b.selector(kDither, CRect(136, D + 56, 380, D + 88), 3, 4.0, 10.5, col::cyan);
    b.label(CRect(392, D + 36, 600, D + 52), "QUANTIZE", 10.5, col::label);
    b.selector(kQuantize, CRect(392, D + 56, 600, D + 88), 3, 4.0, 10.5, col::amber);
    b.label(CRect(612, D + 36, 884, D + 52), "NOISE SHAPING", 10.5, col::label);
    b.selector(kShaping, CRect(612, D + 56, 884, D + 88), 4, 4.0, 10.5, col::cyan);
    b.label(CRect(136, D + 96, 884, D + 112), "use only on the very last export: 16-bit + dither + shaping for CD, 24-bit for streaming", 9.5, col::dim);
    b.panel(CRect(912, D, 1558, D2), "OUTPUT", col::cyan, 13.0);
    const auto pk = [&b, D](int slot, int hold, double x, const char* name) {
        b.label(CRect(x, D + 34, x + 150, D + 50), name, 10.5, col::label);
        b.readout(CRect(x, D + 54, x + 150, D + 82), [slot, hold](UiContext& u) {
            char s[40];
            std::snprintf(s, sizeof s, "%.1f / %.1f", std::max(-99.0, static_cast<double>(u.tele(slot))), std::max(-99.0, static_cast<double>(u.tele(hold))));
            return std::string(s);
        }, 12.0, col::cyan, true);
    };
    pk(kTIn, kTInHold, 926, "IN PEAK / HOLD");
    pk(kTOut, kTOutHold, 1086, "OUT PEAK / HOLD");
    b.label(CRect(1246, D + 34, 1396, D + 50), "SAFETY GR", 10.5, col::label);
    b.readout(CRect(1246, D + 54, 1396, D + 82), [](UiContext& u) {
        char s[24];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTFinalGr)));
        return std::string(s);
    }, 12.0, col::amber, true);
    b.action(1, CRect(1410, D + 52, 1544, D + 84), "RESET PEAKS", 10.5, CColor(255, 90, 90, 255));
    b.toggle(kBypass, CRect(1246, D + 92, 1544, D + 116), "MASTER BYPASS", 11.0, col::cyan);

    b.ctx.onUserEdit = [](UiContext& u, int p, double old) {
        std::vector<double> v(kNumParams);
        for (int i = 0; i < kNumParams; ++i) v[static_cast<std::size_t>(i)] = u.plain(i);
        for (auto [q, val] : linkedMoves(v, p, old)) u.setPlain(q, val);
    };
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::peakcitadel

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM PeakCitadel";
        i.category = "Fx|Dynamics|Mastering";
        const uint32_t p[4] = {0x48454D52, 0x5043544C, 0x5B19C7E4, 0x00000001}, c[4] = {0x48454D52, 0x5043544C, 0x5B19C7E4, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::peakcitadel::params();
        i.presets = hem::peakcitadel::presets();
        i.makeEngine = [] { return std::make_unique<hem::peakcitadel::PeakCitadelEngine>(); };
        i.buildUi = &hem::peakcitadel::buildUi;
        i.help = {
            "PEAKCITADEL  -  a look-ahead limiter: makes the mix louder while no peak ever goes over the OUTPUT CEILING.",
            "Starts with THRESHOLD 0 = no extra loudness. Pull THRESHOLD down (e.g. -6) = 6 dB louder, the limiter holds the peaks.",
            "OUTPUT CEILING: the highest a peak may reach (-1 dBFS is safe for streaming). LINK moves THRESHOLD and CEILING together.",
            "MODE: BASIC = one simple limiter. ADVANCED = band GAINs only change what the limiter listens to.",
            "MULTIBAND = 5 bands; the limiting is shared out. SHARE high = that band gives way more (0 everywhere = all equal).",
            "ISOLATION 0 = every band ducks the same (safe), 100 = the bands with the most SHARE and energy do the work.",
            "Per band: GAIN (+/-18 dB), RELEASE (or LINK = MASTER RELEASE), IN / GR / OUT meters. Drag 1-4 on the screen for the crossovers.",
            "RELEASE BEHAVIOR: MANUAL = set times, AUTO = quick peaks recover fast, AUTO 2 = heavy limiting recovers slower.",
            "PROFILE: TRANSPARENT (5 ms look-ahead), PUNCH (1.5 ms, keeps the attack), AGGRESSIVE (0.5 ms + soft clip in front).",
            "DOMAIN: DIGITAL = sample peaks, TRUE PEAK = also between samples (streaming), ANALOG = soft rounded knee.",
            "DITHER / QUANTIZE / NOISE SHAPING: only for the final export (16-bit CD: TYPE A + MEDIUM). Latency is 6 ms, reported to the DAW.",
        };
        using namespace hem::peakcitadel;
        // limit hard, unlink bands 1-4 so each RELEASE (and LINK) is heard, give the bands unequal SHAREs so ISOLATION acts
        i.testSetup = {{kThreshold, -12.0}, {kIsolation, 50.0}, {bp(0, kBShare), 80.0}, {bp(1, kBShare), 30.0}, {bp(2, kBShare), 60.0},
                       {bp(3, kBShare), 20.0}, {bp(4, kBShare), 50.0}, {bp(0, kBLink), 0.0}, {bp(1, kBLink), 0.0}, {bp(2, kBLink), 0.0},
                       {bp(3, kBLink), 0.0}, {bp(4, kBLink), 0.0}, {kRelBehavior, kManual}};
        // LINK only moves other controls (linkedMoves, test peakcitadel_link); MASTER RELEASE (bands unlinked here) and the
        // word-length stage (-100 dB changes) are proven in peakcitadel_release_behaviour_and_master_release / peakcitadel_dither_quantize_shaping
        i.testSkip = {kLink, kMasterRelease, kDither, kQuantize, kShaping};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM PeakCitadel", 0x48454D52, 0x5043544C, 0x5B19C7E4, 0x00000001, 0x48454D52, 0x5043544C, 0x5B19C7E4, 0x00000002,
                 "Fx|Dynamics|Mastering")
