// HEM Stereo Delay - plugin definition: ids, faceplate and help page (Plate Vault "HEM STEREO DELAY").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "StereoDelayEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::stereodelay {
namespace {

std::string fmtDb(float v) {
    char s[24];
    if (v < -99.0f) return "-inf";
    std::snprintf(s, sizeof s, "%.1f dB", static_cast<double>(v));
    return s;
}

void ledMeters(UiBuilder& b, const CRect& r, bool out) {
    b.panel(r, out ? "OUT" : "IN", col::cyan, 18.0);
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 6;
    ms.segments = 33;
    ms.holdSlot = out ? kTOutHold : kTInHold;
    const double x0 = r.left + 16;
    const CRect m(x0, r.top + 44, x0 + 16, r.bottom - 46);
    b.meter(out ? kTOutL : kTInL, m, ms);
    b.meter(out ? kTOutR : kTInR, CRect(m.right + 3, m.top, m.right + 19, m.bottom), ms);
    b.meterScale(CRect(m.left, m.top, m.right + 19, m.bottom), ms, {6, 0, -6, -12, -18, -24, -30, -36, -48, -60}, true, 11.5);
    b.readout(CRect(r.left + 6, r.bottom - 38, r.right - 6, r.bottom - 10), [out](UiContext& c) { return fmtDb(c.tele(out ? kTOutHold : kTInHold)); }, 12.0);
}

// echo lamp: lights with the repeats of one side
void echoLamp(UiBuilder& b, const CRect& r, int slot, CColor col) {
    b.live(r, [slot, col](CDrawContext* c, const CRect& q, UiContext& u) { skin::led(c, u, q, col, u.tele(slot) > 0.05f); },
           [slot](UiContext& u) { return u.tele(slot) > 0.05f ? 1.0 : 0.0; });
}

std::string msText(float ms) {
    char s[24];
    if (ms >= 1000.0f) std::snprintf(s, sizeof s, "%.2f s", static_cast<double>(ms) / 1000.0);
    else std::snprintf(s, sizeof s, "%.0f ms", static_cast<double>(ms));
    return s;
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("STEREO DELAY", "TEMPO-SYNCED STEREO ECHO", "PING PONG / DUAL / WIDE  -  FILTERED, MODULATED REPEATS");

    // ================= row A: IN | TIME L | display | TIME R | OUT
    const double aT = 250, aB = 590;
    ledMeters(b, CRect(120, aT, 216, aB), false);
    KnobStyle big;
    big.tickCount = 18;
    big.arc = col::cyan;
    b.panel(CRect(228, aT, 508, aB), "TIME L", col::cyan, 18.0);
    b.knob(kTimeL, 368, 420, 170, "", big, true, "1/64", "4 BARS");
    echoLamp(b, CRect(470, aT + 10, 496, aT + 36), kTEchoL, col::cyan);
    KnobStyle bigR = big;
    bigR.arc = col::amber;
    b.panel(CRect(1170, aT, 1450, aB), "TIME R", col::amber, 18.0);
    b.knob(kTimeR, 1310, 420, 170, "", bigR, true, "1/64", "4 BARS");
    echoLamp(b, CRect(1412, aT + 10, 1438, aT + 36), kTEchoR, col::amber);
    ledMeters(b, CRect(1462, aT, 1558, aB), true);

    // centre display: < 1/8 SYNC > (steps TIME L), routing, delay mode, the echo times
    b.panel(CRect(520, aT, 1158, aB), "DELAY", col::amber, 16.0);
    b.paint(CRect(540, aT + 40, 1138, aT + 118), [](CDrawContext* c, const CRect& r) { recess(c, r, 10.0); });
    {
        UiContext* ctx = &b.ctx;
        auto* prev = new Button(CRect(556, aT + 54, 606, aT + 104), b.ctx, Button::Mode::Local, -1, 0, "<", 22.0, col::cyan);
        prev->onPress = [ctx] { ctx->set(kTimeL, std::max(0.0, ctx->norm(kTimeL) - 1.0 / (kNumDivs - 1))); };
        auto* next = new Button(CRect(1072, aT + 54, 1122, aT + 104), b.ctx, Button::Mode::Local, -1, 0, ">", 22.0, col::cyan);
        next->onPress = [ctx] { ctx->set(kTimeL, std::min(1.0, ctx->norm(kTimeL) + 1.0 / (kNumDivs - 1))); };
        b.add(prev);
        b.add(next);
    }
    b.readout(CRect(616, aT + 52, 1062, aT + 106), [](UiContext& c) {
        const auto& p = c.info().params;
        std::string s = p[kTimeL].format(c.plain(kTimeL));
        if (static_cast<int>(std::lround(c.plain(kTimeR))) != static_cast<int>(std::lround(c.plain(kTimeL))))
            s += " | " + p[kTimeR].format(c.plain(kTimeR));
        return s + (c.plain(kSync) > 0.5 ? "   SYNC" : "   FREE");
    }, 30.0, col::cyan, false);
    b.select(kRouting, kStereo, CRect(560, aT + 132, 840, aT + 170), "STEREO", 15.0, col::cyan);
    b.select(kRouting, kPingPong, CRect(848, aT + 132, 1128, aT + 170), "PING PONG", 15.0, col::amber);
    b.label(CRect(540, aT + 180, 1138, aT + 200), "DELAY MODE", 13.0, col::dim);
    const char* modes[4] = {"NORMAL", "PING PONG", "DUAL", "WIDE"};
    for (int m = 0; m < 4; ++m)
        b.select(kMode, m, CRect(560 + m * 144, aT + 204, 560 + m * 144 + 136, aT + 242), modes[m], 14.0, m == 0 ? col::cyan : col::amber);
    b.readout(CRect(540, aT + 256, 1138, aT + 286), [](UiContext& c) {
        char s[120];
        std::snprintf(s, sizeof s, "L %s   -   R %s   -   %.1f BPM%s", msText(c.tele(kTMsL)).c_str(), msText(c.tele(kTMsR)).c_str(),
                      static_cast<double>(c.tele(kTBpm)), c.plain(kSync) > 0.5 && c.tele(kTHostBpm) > 0.0f ? " (host)" : "");
        return std::string(s);
    }, 14.0, col::amber, true);
    b.label(CRect(540, aT + 294, 1138, aT + 322), "PING PONG mode always bounces; ROUTING crosses the repeats in the other modes", 11.5, col::dim);

    // ================= row B: FEEDBACK L / R | TEMPO / SYNC | FILTER
    const double bT = 602, bB = 800;
    b.panel(CRect(120, bT, 600, bB), "FEEDBACK", col::cyan, 15.0);
    KnobStyle fk;
    fk.arc = col::cyan;
    b.knob(kFeedbackL, 250, bT + 98, 100, "L", fk, true, "0%", "100%");
    KnobStyle fkr;
    fkr.arc = col::amber;
    b.knob(kFeedbackR, 470, bT + 98, 100, "R", fkr, true, "0%", "100%");

    b.panel(CRect(612, bT, 1066, bB), "TEMPO / SYNC", col::amber, 15.0);
    b.toggle(kSync, CRect(640, bT + 56, 780, bT + 100), "SYNC", 16.0, col::cyan);
    b.label(CRect(640, bT + 112, 780, bT + 132), "host tempo", 12.0, col::dim);
    b.paint(CRect(806, bT + 46, 1046, bT + 150), [](CDrawContext* c, const CRect& r) { recess(c, r, 8.0); });
    b.readout(CRect(816, bT + 56, 990, bT + 140), [](UiContext& c) {
        char s[24];
        std::snprintf(s, sizeof s, "%.1f", c.plain(kBpm));
        return std::string(s);
    }, 34.0, col::amber, false);
    {
        UiContext* ctx = &b.ctx;
        const auto bump = [ctx](double dv) {
            const Param& p = ctx->info().params[kBpm];
            ctx->set(kBpm, p.toNorm(std::clamp(std::round((ctx->plain(kBpm) + dv) * 10.0) / 10.0, p.min, p.max)));
        };
        auto* up = new Button(CRect(998, bT + 54, 1036, bT + 94), b.ctx, Button::Mode::Local, -1, 0, "+", 18.0, col::amber);
        up->onPress = [bump] { bump(1.0); };
        auto* dn = new Button(CRect(998, bT + 102, 1036, bT + 142), b.ctx, Button::Mode::Local, -1, 0, "-", 18.0, col::amber);
        dn->onPress = [bump] { bump(-1.0); };
        b.add(up);
        b.add(dn);
    }
    b.label(CRect(806, bT + 156, 1046, bT + 178), "BPM (used when SYNC is off)", 11.5, col::dim);

    b.panel(CRect(1078, bT, 1558, bB), "FILTER", col::cyan, 15.0);
    b.knob(kHpf, 1208, bT + 98, 100, "HPF", fk, true, "OFF", "1k");
    b.knob(kLpf, 1428, bT + 98, 100, "LPF", fk, true, "1k", "OFF");

    // ================= row C: MIX WIDTH MOD DEPTH MOD RATE DIFFUSION DAMPING
    const double cT = 812, cB = 1020;
    b.panel(CRect(120, cT, 1558, cB), "", col::cyan);
    const double cy = 920, d = 100;
    const double step = (1558.0 - 120.0) / 6.0;
    const auto cx = [&](int i) { return 120.0 + step * (i + 0.5); };
    KnobStyle am;
    am.arc = col::amber;
    KnobStyle wk;
    wk.arc = col::cyan;
    wk.origin = 0.5; // 100 % = as recorded
    b.knob(kMix, cx(0), cy, d, "MIX", am, true, "DRY", "WET");
    b.knob(kWidth, cx(1), cy, d, "WIDTH", wk, true, "MONO", "200%");
    b.knob(kModDepth, cx(2), cy, d, "MOD DEPTH", fk, true, "0", "100%");
    b.knob(kModRate, cx(3), cy, d, "MOD RATE", fk, true, "0.01", "5 Hz");
    b.knob(kDiffusion, cx(4), cy, d, "DIFFUSION", am, true, "0", "100%");
    b.knob(kDamping, cx(5), cy, d, "DAMPING", am, true, "0", "100%");

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::stereodelay

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Stereo Delay";
        i.category = "Fx|Delay";
        const uint32_t p[4] = {0x48454D52, 0x53444C59, 0xB2E6170D, 0x00000001}, c[4] = {0x48454D52, 0x53444C59, 0xB2E6170D, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::stereodelay::params();
        i.presets = hem::stereodelay::presets();
        i.makeEngine = [] { return std::make_unique<hem::stereodelay::StereoDelayEngine>(); };
        i.buildUi = &hem::stereodelay::buildUi;
        i.help = {
            "STEREO DELAY  -  tempo-synced echoes: vocal throws, banjo / slide / fiddle repeats, ping pong, ambient washes.",
            "TIME L / TIME R: echo length as a note value (1/64 .. 4 bars; T = triplet, D = dotted). The display's < >",
            "      steps TIME L. SYNC on = follows your song's tempo; off = uses the BPM box (+ / - to change it).",
            "FEEDBACK L / R: how many repeats (0 = one echo, 100 % = holds forever without running away).",
            "STEREO / PING PONG: repeats stay on their side, or bounce across.",
            "DELAY MODE: NORMAL = stereo in. PING PONG = classic left-right bounce. DUAL = two separate echoes of the mono",
            "      sum (different times = wide). WIDE = NORMAL with the right side 12 ms later and opposite wobble.",
            "FILTER: HPF / LPF shape every repeat (OFF at their ends). DAMPING: each repeat darker than the last.",
            "DIFFUSION: smears the repeats into a soft cloud. MOD DEPTH / RATE: tape-style wobble on the repeats.",
            "WIDTH: stereo width of the echoes (MONO .. 200 %). MIX: starts at DRY (0) = no echo; 50 % = full dry + full echo.",
            "IN / OUT: peak meters. The lamps by TIME L / R light with the repeats. Click this page to close it.",
        };
        using namespace hem::stereodelay;
        // the echoes must be heard: some MIX and FEEDBACK, a short time so they land inside the test signal, a
        // filter in the loop so HPF / LPF moves are audible from either end
        i.testSetup = {{kMix, 50.0}, {kFeedbackL, 40.0}, {kFeedbackR, 40.0}, {kTimeL, 4}, {kTimeR, 6}, {kSync, 0.0}, {kModDepth, 30.0}};
        // SYNC only matters when the host reports a tempo, which the generic test host does not: proven by
        // delay_sync_follows_host_tempo
        i.testSkip = {kSync};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Stereo Delay", 0x48454D52, 0x53444C59, 0xB2E6170D, 0x00000001, 0x48454D52, 0x53444C59, 0xB2E6170D, 0x00000002, "Fx|Delay")
