// HEM MasterCouncil - plugin definition: ids, faceplate (Plate Vault "HEM MASTERCOUNCIL"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterCouncilEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::mastercouncil {
namespace {

constexpr double kModW = 280.0, kGap = 9.5, kX0 = 120.0;
double mx(int m) { return kX0 + m * (kModW + kGap); }

void header(UiBuilder& b, int m, double top, const char* name, CColor c) {
    const double x = mx(m);
    b.panel(CRect(x, top, x + kModW, top + 760), name, c, 18.0);
    b.toggle(hdr(m, kPower), CRect(x + kModW - 46, top + 6, x + kModW - 10, top + 32), "\xE2\x8F\xBB", 15.0, c);
    const double y = top + 40, h = 26;
    b.toggle(hdr(m, kEnable), CRect(x + 8, y, x + 58, y + h), "ENABLE", 9.0, c);
    auto* ex = new Button(CRect(x + 61, y, x + 111, y + h), b.ctx, Button::Mode::Local, -1, 0, "EXPAND", 9.0, c);
    ex->onPress = [&ctx = b.ctx, m] { ctx.setPlain(kTap, std::lround(ctx.plain(kTap)) == m + 1 ? 0.0 : m + 1.0); };
    ex->litWhen = [&ctx = b.ctx, m] { return std::lround(ctx.plain(kTap)) == m + 1; };
    b.add(ex);
    b.selector(hdr(m, kProcMode), CRect(x + 114, y, x + 228, y + h), 3, 2.0, 9.0, c, {"STEREO", "DUAL", "M/S"});
    b.toggle(hdr(m, kLink), CRect(x + 231, y, x + 272, y + h), "LINK", 9.0, c);
}

void quick(UiBuilder& b, int p, const CRect& r, double v, const char* text) {
    b.add(new Button(r, b.ctx, Button::Mode::Select, p, v, text, 9.5, col::cyan));
}

void hmeter(UiBuilder& b, int slot, const CRect& r, double mn, double mxDb, bool red = false) {
    MeterStyle m;
    m.dbMin = mn;
    m.dbMax = mxDb;
    m.horizontal = true;
    m.segments = 24;
    m.reduction = red;
    b.meter(slot, r, m);
}

void buildUi(UiBuilder& b) {
    b.height(1460);
    const double Y1 = b.y1();
    b.title("HEM MASTERCOUNCIL", "MODULAR MASTERING CHAIN", "INPUT  -  TONE  -  DYNAMICS  -  FILTER  -  OUTPUT");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka, kg;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    kg.arc = CColor(40, 230, 140, 255);
    KnobStyle kcb = kc, kab = ka;
    kcb.bipolar = true;
    kab.bipolar = true;
    const double T = 298, C = T + 76; // module tops, content start

    // ================= INPUT
    header(b, kModIn, T, "INPUT", col::cyan);
    {
        const double x = mx(kModIn);
        b.knob(kInGain, x + 70, C + 74, 84, "INPUT GAIN", kcb, true, "-24", "+24");
        b.label(CRect(x + 140, C + 6, x + 270, C + 22), "TAPE EQ        SPEED", 10.0, col::label);
        b.selector(kTapeEq, CRect(x + 140, C + 26, x + 212, C + 120), 1, 4.0, 9.0, col::cyan, {"FLAT", "NAB>IEC", "IEC>NAB"});
        b.selector(kTapeSpeed, CRect(x + 216, C + 26, x + 272, C + 86), 1, 4.0, 9.5, col::cyan, {"7.5 IPS", "15 IPS"});
        b.label(CRect(x + 10, C + 168, x + 160, C + 184), "L/R POLARITY", 10.5, col::label);
        b.selector(kPolarity, CRect(x + 14, C + 188, x + 156, C + 252), 2, 4.0, 10.0, col::cyan, {"NONE", "L \xC3\x98", "R \xC3\x98", "BOTH"});
        b.label(CRect(x + 170, C + 168, x + 270, C + 184), "SWAP", 10.5, col::label);
        b.toggle(kSwap, CRect(x + 176, C + 196, x + 264, C + 232), "L \xE2\x86\x94 R", 12.0, col::cyan);
        b.knob(kBalance, x + 80, C + 360, 84, "BALANCE", kcb, true, "L", "R");
        b.label(CRect(x + 170, C + 280, x + 270, C + 296), "PHASE", 10.5, col::label);
        b.selector(kPhase, CRect(x + 176, C + 300, x + 266, C + 410), 1, 5.0, 10.0, col::cyan);
        b.label(CRect(x + 10, C + 470, x + 270, C + 520), "mode applies to gain, tape EQ and balance", 9.0, col::dim);
    }

    // ================= TONE
    header(b, kModTone, T, "TONE", col::amber);
    {
        const double x = mx(kModTone);
        static const char* bn[4] = {"LOW", "LOW-MID", "HIGH-MID", "HIGH"};
        static const char* fl[4][2] = {{"20", "500"}, {"50", "2k"}, {"500", "10k"}, {"1.5k", "20k"}};
        for (int bd = 0; bd < 4; ++bd) {
            const double y = C + bd * 168;
            b.paint(CRect(x + 6, y, x + kModW - 6, y + 162), [](CDrawContext* c, const CRect& r) { recess(c, r, 6.0); });
            b.label(CRect(x + 10, y + 4, x + 120, y + 20), bn[bd], 11.0, col::amber);
            b.knob(bandParam(bd, kBFreq), x + 46, y + 72, 52, "FREQ", ka, true, fl[bd][0], fl[bd][1]);
            b.knob(bandParam(bd, kBGain), x + 116, y + 72, 52, "GAIN", kab, true, "-18", "+18");
            b.selector(bandParam(bd, kBShape), CRect(x + 152, y + 6, x + 222, y + 156), 1, 2.0, 8.5, col::amber);
            b.toggle(bandParam(bd, kBOn), CRect(x + 226, y + 30, x + 272, y + 66), "ON", 10.0, col::amber);
            b.toggle(bandParam(bd, kBSolo), CRect(x + 226, y + 84, x + 272, y + 120), "SOLO", 10.0, col::amber);
        }
    }

    // ================= DYNAMICS
    const CColor green(40, 230, 140, 255);
    header(b, kModDyn, T, "DYNAMICS", green);
    {
        const double x = mx(kModDyn);
        b.label(CRect(x + 10, C, x + 270, C + 16), "CHARACTER", 10.5, col::label);
        b.selector(kDynCharacter, CRect(x + 14, C + 20, x + 266, C + 50), 3, 4.0, 11.0, green);
        b.label(CRect(x + 10, C + 60, x + 270, C + 76), "RELEASE", 10.5, col::label);
        b.selector(kDynRelease, CRect(x + 14, C + 80, x + 266, C + 108), 6, 3.0, 11.0, green);
        b.knob(kDynRatio, x + 44, C + 162, 50, "RATIO", kg, true, "1", "20");
        b.knob(kDynAmount, x + 108, C + 162, 50, "AMOUNT", kg, true, "0", "100");
        b.knob(kDynMakeup, x + 44, C + 300, 50, "MAKEUP", kcb, true, "-24", "+24");
        b.knob(kDynMix, x + 108, C + 300, 50, "MIX", kg, true, "0", "100");
        b.label(CRect(x + 160, C + 118, x + 270, C + 134), "GR", 10.5, col::label);
        {
            MeterStyle r;
            r.dbMin = 0.0;
            r.dbMax = 24.0;
            r.reduction = true;
            b.meter(kTGr, CRect(x + 180, C + 140, x + 202, C + 340), r);
            b.meterScale(CRect(x + 180, C + 140, x + 202, C + 340), r, {0, 3, 6, 12, 18, 24}, true, 9.0);
        }
        b.paint(CRect(x + 8, C + 370, x + kModW - 8, C + 676), [](CDrawContext* c, const CRect& r) { recess(c, r, 6.0); });
        b.label(CRect(x + 14, C + 376, x + 200, C + 392), "SIDECHAIN", 11.0, green);
        b.selector(kScType, CRect(x + 16, C + 400, x + 200, C + 430), 3, 4.0, 10.5, green);
        b.toggle(kScListen, CRect(x + 206, C + 400, x + 266, C + 430), "LISTEN", 9.5, col::amber);
        b.knob(kScFreq, x + 56, C + 500, 56, "FREQ", kg, true, "20", "20k");
        b.knob(kScGain, x + 140, C + 500, 56, "GAIN", kcb, true, "-18", "+18");
        b.knob(kScQ, x + 224, C + 500, 56, "Q", kg, true, "0.1", "10");
        b.label(CRect(x + 14, C + 600, x + 266, C + 640), "GAIN is for the BELL; HP / LP use FREQ + Q", 9.0, col::dim);
    }

    // ================= FILTER
    header(b, kModFilter, T, "FILTER", col::cyan);
    {
        const double x = mx(kModFilter);
        b.knob(kHighPass, x + 80, C + 80, 90, "HIGH PASS", kc, true, "OFF", "300");
        static const double hpv[8] = {10, 20, 30, 50, 80, 120, 180, 300};
        static const char* hpt[8] = {"OFF", "20 Hz", "30 Hz", "50 Hz", "80 Hz", "120 Hz", "180 Hz", "300 Hz"};
        for (int k = 0; k < 8; ++k) quick(b, kHighPass, CRect(x + 176, C + 6 + k * 24, x + 266, C + 28 + k * 24), hpv[k], hpt[k]);
        b.label(CRect(x + 10, C + 214, x + 270, C + 230), "PRESENCE", 11.0, col::cyan);
        b.knob(kPresFreq, x + 76, C + 290, 62, "FREQ", kc, true, "500", "10k");
        b.knob(kPresGain, x + 196, C + 290, 62, "GAIN", kcb, true, "-18", "+18");
        b.knob(kLowPass, x + 80, C + 470, 90, "LOW PASS", kc, true, "5k", "OPEN");
        static const double lpv[7] = {5000, 8000, 10000, 14000, 18000, 20000, kLpOff};
        static const char* lpt[7] = {"5 kHz", "8 kHz", "10 kHz", "14 kHz", "18 kHz", "20 kHz", "OPEN"};
        for (int k = 0; k < 7; ++k) quick(b, kLowPass, CRect(x + 176, C + 396 + k * 24, x + 266, C + 418 + k * 24), lpv[k], lpt[k]);
    }

    // ================= OUTPUT
    header(b, kModOut, T, "OUTPUT", col::cyan);
    {
        const double x = mx(kModOut);
        b.knob(kWidth, x + 70, C + 80, 84, "WIDTH", kc, true, "0", "200");
        b.label(CRect(x + 140, C + 6, x + 270, C + 22), "MONITOR", 10.5, col::label);
        b.selector(kMonitor, CRect(x + 140, C + 28, x + 270, C + 120), 3, 3.0, 9.5, col::cyan);
        FaderStyle fs;
        fs.glow = col::cyan;
        fs.zeroFrac = 12.0 / 36.0;
        b.label(CRect(x + 20, C + 210, x + 110, C + 226), "L  /  M", 11.0, col::label);
        b.label(CRect(x + 170, C + 210, x + 260, C + 226), "R  /  S", 11.0, col::label);
        b.fader(kOutL, CRect(x + 46, C + 236, x + 86, C + 600), fs);
        b.fader(kOutR, CRect(x + 194, C + 236, x + 234, C + 600), fs);
        b.valueBox(kOutL, CRect(x + 16, C + 610, x + 116, C + 638), 12.0, col::cyan);
        b.valueBox(kOutR, CRect(x + 164, C + 610, x + 264, C + 638), 12.0, col::cyan);
        b.toggle(hdr(kModOut, kLink), CRect(x + 118, C + 400, x + 162, C + 436), "LINK", 10.0, col::cyan);
    }

    // ================= METER BRIDGE
    const double M = T + 772, MB = Y1 - 130;
    b.panel(CRect(120, M, 1558, MB), "METER BRIDGE", col::cyan, 16.0);
    b.label(CRect(136, M + 36, 330, M + 52), "METER TYPE", 10.5, col::label);
    b.selector(kMeterType, CRect(140, M + 58, 330, M + 150), 1, 4.0, 10.5, col::cyan);
    const auto bridge = [&](double x0, const char* name, int a, int bb) {
        b.label(CRect(x0, M + 30, x0 + 300, M + 46), name, 11.0, col::label);
        hmeter(b, a, CRect(x0 + 20, M + 60, x0 + 300, M + 80), -48.0, 6.0);
        hmeter(b, bb, CRect(x0 + 20, M + 92, x0 + 300, M + 112), -48.0, 6.0);
        b.readout(CRect(x0, M + 58, x0 + 18, M + 82), [](UiContext& u) { return std::string(std::lround(u.plain(kMeterType)) == kCorrelation ? "M" : "L"); },
                  10.0, col::dim, false);
        b.readout(CRect(x0, M + 90, x0 + 18, M + 114), [](UiContext& u) { return std::string(std::lround(u.plain(kMeterType)) == kCorrelation ? "S" : "R"); },
                  10.0, col::dim, false);
    };
    bridge(350, "INPUT", kTInA, kTInB);
    b.label(CRect(670, M + 30, 900, M + 46), "GR", 11.0, col::label);
    hmeter(b, kTGr, CRect(680, M + 76, 900, M + 96), 0.0, 24.0, true);
    bridge(920, "OUTPUT", kTOutA, kTOutB);
    b.readout(CRect(350, M + 120, 660, M + 144), [](UiContext& u) {
        const int t = static_cast<int>(std::lround(u.plain(kTap)));
        static const char* n[6] = {"plugin in / out", "INPUT module", "TONE module", "DYNAMICS module", "FILTER module", "OUTPUT module"};
        char s[64];
        std::snprintf(s, sizeof s, "tap: %s   peak in %.1f", n[std::clamp(t, 0, 5)], std::max(-99.0, static_cast<double>(u.tele(kTInPk))));
        return std::string(s);
    }, 10.0, col::dim, false);
    b.readout(CRect(920, M + 120, 1230, M + 144), [](UiContext& u) {
        char s[40];
        std::snprintf(s, sizeof s, "peak out %.1f dBFS", std::max(-99.0, static_cast<double>(u.tele(kTOutPk))));
        return std::string(s);
    }, 10.0, col::dim, false);
    b.action(1, CRect(680, M + 116, 800, M + 144), "RESET", 10.0, CColor(255, 90, 90, 255));
    b.label(CRect(1250, M + 30, 1540, M + 46), "CORRELATION", 11.0, col::label);
    b.live(CRect(1260, M + 56, 1540, M + 90), [](CDrawContext* c, const CRect& r, UiContext& u) {
        recess(c, r, 4.0);
        const double v = u.tele(kTCorr);
        const double mid = (r.left + r.right) / 2, half = (r.getWidth() - 12) / 2;
        c->setFillColor(v < 0.0 ? CColor(255, 70, 60, 255) : col::cyan);
        const double x = mid + v * half;
        c->drawRect(CRect(std::min(mid, x), r.top + 6, std::max(mid, x), r.bottom - 6), kDrawFilled);
        c->setFrameColor(CColor(200, 200, 210, 200));
        c->drawLine(CPoint(mid, r.top + 3), CPoint(mid, r.bottom - 3));
    }, [](UiContext& u) { return std::round(u.tele(kTCorr) * 100.0); });
    b.readout(CRect(1260, M + 94, 1540, M + 118), [](UiContext& u) {
        char s[24];
        std::snprintf(s, sizeof s, "-1      %+.2f      +1", static_cast<double>(u.tele(kTCorr)));
        return std::string(s);
    }, 11.0, col::cyan, false);
    b.label(CRect(1250, M + 128, 1340, M + 146), "INSTANCE", 10.0, col::label);
    b.stepper(kInstance, CRect(1340, M + 122, 1540, M + 150), 12.0);

    b.panel(CRect(1340, Y1 - 120, 1558, Y1 - 76), "", col::cyan, 12.0);
    b.toggle(kBypass, CRect(1350, Y1 - 116, 1548, Y1 - 80), "MASTER BYPASS", 13.0, col::cyan);
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
    b.ctx.onUserEdit = [](UiContext& u, int p, double old) {
        std::vector<double> v(u.info().params.size());
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = u.plain(static_cast<int>(i));
        for (const auto& [i, x] : linkedMoves(v, p, old)) u.setPlain(i, x);
    };
}

} // namespace
} // namespace hem::mastercouncil

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM MasterCouncil";
        i.category = "Fx|Mastering";
        const uint32_t p[4] = {0x48454D52, 0x4D434E4C, 0x47E1A0D3, 0x00000001}, c[4] = {0x48454D52, 0x4D434E4C, 0x47E1A0D3, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::mastercouncil::params();
        i.presets = hem::mastercouncil::presets();
        i.makeEngine = [] { return std::make_unique<hem::mastercouncil::MasterCouncilEngine>(); };
        i.buildUi = &hem::mastercouncil::buildUi;
        i.help = {
            "MASTERCOUNCIL  -  a full mastering chain in five modules: INPUT > TONE > DYNAMICS > FILTER > OUTPUT.",
            "Starts neutral: everything passes unchanged. Each module: power button (in / out of the chain),",
            "ENABLE (off = standby: it keeps running so you can compare without a jump), EXPAND (the METER BRIDGE",
            "then shows that module's own in / out), STEREO / DUAL / M/S and LINK (see the manual: work on L+R, L and R",
            "separately, or mid and side; with LINK off only L or M is processed).",
            "INPUT: gain, TAPE EQ (fix a NAB / IEC playback mismatch), polarity, swap, balance, 90-degree PHASE.",
            "TONE: four bands with shape, ON and SOLO (listen to just that band).",
            "DYNAMICS: A = clean, B = smooth optical, LIMIT = peak catcher. AMOUNT sets how hard. SIDECHAIN filter + LISTEN.",
            "FILTER: HIGH PASS (rumble), PRESENCE, LOW PASS. Quick buttons set common values.",
            "OUTPUT: WIDTH, MONITOR (check L, R, mid, mono, side - set back to STEREO before bouncing!), L / R faders + link.",
            "METER BRIDGE: PPM (peaks), VU (average), CORRELATION (shows mid / side levels). Correlation: +1 mono, -1 out of phase.",
        };
        using namespace hem::mastercouncil;
        i.testSetup = {{kInGain, 2.0}, {kTapeEq, kNabToIec}, {kBalance, -20.0}, {bandParam(0, kBGain), 4.0}, {bandParam(1, kBGain), 4.0},
                       {bandParam(2, kBGain), 4.0}, {bandParam(3, kBGain), 4.0}, {kDynAmount, 60.0}, {kDynMakeup, 2.0}, {kDynMix, 80.0},
                       {kScFreq, 200.0}, {kScGain, 6.0}, {kHighPass, 60.0}, {kPresGain, 4.0}, {kLowPass, 12000.0}, {kWidth, 120.0},
                       {kOutL, -2.0}, {kOutR, -3.0}, {hdr(kModOut, kLink), 0.0},
                       // unlinked, so switching a linear module to M/S (mid only) is heard
                       {hdr(kModTone, kLink), 0.0}, {hdr(kModFilter, kLink), 0.0}};
        // LINK in STEREO mode only matters to the dynamics' detector and the output faders (mastercouncil_modes,
        // mastercouncil_link); the sidechain BELL GAIN only acts in BELL mode (mastercouncil_sidechain)
        i.testSkip = {hdr(kModIn, kLink), hdr(kModTone, kLink), hdr(kModFilter, kLink), hdr(kModOut, kLink), kScGain};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM MasterCouncil", 0x48454D52, 0x4D434E4C, 0x47E1A0D3, 0x00000001, 0x48454D52, 0x4D434E4C, 0x47E1A0D3, 0x00000002, "Fx|Mastering")
