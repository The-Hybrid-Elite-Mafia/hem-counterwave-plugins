// HEM MixBond - plugin definition: ids, faceplate and help page (Plate Vault "HEM MixBond - Stereo Bus Compression").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MixBondEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::mixbond {
namespace {

std::string fmtDb(float db) {
    if (db < -99.0f) return "-inf dB";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("MIXBOND", "STEREO BUS COMPRESSION", "CONSOLE-STYLE GLUE  -  AUTO RELEASE  -  SIDE-CHAIN  -  AUTO FADE");
    b.toolBar(CRect(1180, 186, 1552, 218));

    // ================= row A: THRESHOLD | GR needle + ATTACK / RELEASE / RATIO | MAKEUP
    const double aT = 250, aB = 600;
    KnobStyle big;
    big.tickCount = 13;
    b.panel(CRect(120, aT, 420, aB), "THRESHOLD", col::cyan, 18.0);
    b.knob(kThreshold, 270, 420, 170, "", big, true, "-15", "+15");
    b.readout(CRect(140, aB - 44, 400, aB - 16), [](UiContext& c) {
        char s[40];
        std::snprintf(s, sizeof s, "acts above %.1f dBFS", c.plain(kThreshold) + kThresholdOffset);
        return std::string(s);
    }, 12.5, col::dim, false);

    b.panel(CRect(1258, aT, 1558, aB), "MAKEUP", col::amber, 18.0);
    b.knob(kMakeup, 1408, 420, 170, "", big, true, "-5", "+15");

    b.panel(CRect(432, aT, 1246, aB), "", col::cyan);
    NeedleStyle gr;
    gr.reduction = true;
    gr.dbMax = 20.0;
    gr.marks = {0, 2, 4, 6, 8, 10, 14, 20};
    gr.title = "GR  dB";
    b.label(CRect(452, aT + 14, 596, aT + 40), "GAIN REDUCTION", 15.0, col::cyan, kLeftText, true);
    b.needle(kTGr, CRect(604, aT + 14, 1074, aT + 214), gr);
    b.readout(CRect(1100, aT + 222, 1226, aT + 250), [](UiContext& c) {
        char s[32];
        std::snprintf(s, sizeof s, "max -%.1f", static_cast<double>(c.tele(kTGrMax)));
        return std::string(s);
    }, 12.5, col::amber, false);
    b.label(CRect(452, aT + 222, 640, aT + 248), "ATTACK  (ms)", 14.0, col::label, kLeftText);
    b.selector(kAttack, CRect(452, aT + 250, 1226, aT + 286), 6, 8.0, 15.0, col::cyan);
    b.label(CRect(452, aT + 292, 640, aT + 312), "RELEASE  (s)", 14.0, col::label, kLeftText);
    b.selector(kRelease, CRect(452, aT + 312, 950, aT + 342), 5, 8.0, 14.0, col::cyan);
    b.label(CRect(966, aT + 292, 1226, aT + 312), "RATIO", 14.0, col::label, kLeftText);
    b.selector(kRatio, CRect(966, aT + 312, 1226, aT + 342), 3, 8.0, 15.0, col::amber, {"2:1", "4:1", "10:1"});

    // ================= row B: SIDECHAIN | FADE | MIX | OUTPUT TRIM | ANALOG + COMP | MASTER BYPASS
    const double bT = 612, bB = 880;
    // side-chain
    b.panel(CRect(120, bT, 470, bB), "SIDECHAIN", col::cyan, 17.0);
    b.label(CRect(140, bT + 40, 300, bT + 60), "SIDECHAIN HP", 13.0, col::label, kLeftText);
    b.toggle(kScHpf, CRect(140, bT + 66, 230, bT + 100), "HP", 14.0, col::amber);
    KnobStyle sk;
    sk.tickCount = 7;
    b.knob(kScHpfFreq, 340, bT + 108, 78, "", sk, false, "20", "500");
    b.valueBox(kScHpfFreq, CRect(390, bT + 66, 462, bT + 94), 12.5);
    b.label(CRect(140, bT + 164, 300, bT + 184), "EXTERNAL SC", 13.0, col::label, kLeftText);
    b.select(kExtSc, 0.0, CRect(140, bT + 190, 222, bT + 224), "OFF", 14.0, col::cyan);
    b.select(kExtSc, 1.0, CRect(230, bT + 190, 312, bT + 224), "ON", 14.0, col::amber);
    b.readout(CRect(318, bT + 190, 462, bT + 224), [](UiContext& c) {
        if (c.plain(kExtSc) < 0.5) return std::string("key: this bus");
        return c.tele(kTKeyExt) > 0.5f ? std::string("key: side-chain") : std::string("no SC signal");
    }, 11.5, col::dim, false);

    // fade
    b.panel(CRect(482, bT, 760, bB), "AUTO FADE", col::amber, 17.0);
    KnobStyle fk;
    fk.tickCount = 7;
    b.knob(kFadeTime, 580, bT + 130, 104, "FADE TIMER", fk, true, "1 s", "60 s");
    b.select(kFade, 0.0, CRect(660, bT + 70, 744, bT + 104), "OFF", 14.0, col::cyan);
    b.select(kFade, 1.0, CRect(660, bT + 112, 744, bT + 146), "ON", 14.0, col::amber);
    b.live(CRect(660, bT + 160, 744, bT + 182), [](CDrawContext* c, const CRect& r, UiContext& u) {
        recess(c, r, 3.0);
        const CRect in = CRect(r).inset(3, 3);
        c->setFillColor(col::amber);
        c->drawRect(CRect(in.left, in.top, in.left + in.getWidth() * std::clamp(static_cast<double>(u.tele(kTFade)), 0.0, 1.0), in.bottom), kDrawFilled);
    }, [](UiContext& u) { return std::round(u.tele(kTFade) * 200.0); });
    b.readout(CRect(500, bB - 40, 744, bB - 14), [](UiContext& c) {
        const float g = c.tele(kTFade);
        if (g >= 0.999f && c.tele(kTFading) < 0.5f) return std::string("level: full");
        char s[40];
        std::snprintf(s, sizeof s, "%s %.0f %%", c.tele(kTFading) > 0.5f ? "fading out" : "fading in", static_cast<double>(g) * 100.0);
        return std::string(s);
    }, 12.0, col::dim, false);

    // mix + trim
    b.panel(CRect(772, bT, 1210, bB), "", col::cyan);
    KnobStyle mk;
    b.knob(kMix, 880, bT + 120, 110, "MIX", mk, true, "DRY", "WET");
    KnobStyle tk;
    tk.bipolar = true;
    b.knob(kTrim, 1100, bT + 120, 110, "OUTPUT TRIM", tk, true, "-18", "+18");

    // analog / comp / master bypass
    b.panel(CRect(1222, bT, 1558, bB), "", col::cyan);
    b.label(CRect(1240, bT + 14, 1380, bT + 34), "ANALOG", 13.0, col::label, kLeftText);
    b.select(kAnalog, 0.0, CRect(1240, bT + 40, 1310, bT + 72), "OFF", 13.0, col::cyan);
    b.select(kAnalog, 1.0, CRect(1318, bT + 40, 1388, bT + 72), "ON", 13.0, col::amber);
    b.label(CRect(1400, bT + 14, 1540, bT + 34), "COMP", 13.0, col::label, kLeftText);
    b.select(kCompIn, 1.0, CRect(1400, bT + 40, 1470, bT + 72), "IN", 13.0, col::cyan);
    b.select(kCompIn, 0.0, CRect(1478, bT + 40, 1548, bT + 72), "OUT", 13.0, col::amber);
    b.toggle(kMasterBypass, CRect(1240, bT + 96, 1540, bT + 170), "MASTER BYPASS", 20.0, col::amber);
    // small IN / OUT peak meters
    MeterStyle ms;
    ms.dbMin = -48;
    ms.dbMax = 0;
    ms.segments = 24;
    ms.horizontal = true;
    b.label(CRect(1240, bT + 186, 1282, bT + 204), "IN", 12.0, col::dim, kLeftText);
    b.meter(kTInL, CRect(1282, bT + 188, 1480, bT + 198), ms);
    b.meter(kTInR, CRect(1282, bT + 200, 1480, bT + 210), ms);
    b.label(CRect(1240, bT + 220, 1282, bT + 238), "OUT", 12.0, col::dim, kLeftText);
    b.meter(kTOutL, CRect(1282, bT + 222, 1480, bT + 232), ms);
    b.meter(kTOutR, CRect(1282, bT + 234, 1480, bT + 244), ms);
    b.readout(CRect(1484, bT + 186, 1550, bT + 210), [](UiContext& c) { return fmtDb(c.tele(kTInHold)); }, 10.5, col::dim, false);
    b.readout(CRect(1484, bT + 220, 1550, bT + 244), [](UiContext& c) { return fmtDb(c.tele(kTOutHold)); }, 10.5, col::cyan, false);

    // ---- studio bar + help page (added last so it covers the plate)
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::mixbond

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM MixBond";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x4D584244, 0x2C61E5A7, 0x00000001}, c[4] = {0x48454D52, 0x4D584244, 0x2C61E5A7, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::mixbond::params();
        i.presets = hem::mixbond::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::mixbond::MixBondEngine>(); };
        i.buildUi = &hem::mixbond::buildUi;
        i.help = {
            "MIXBOND  -  stereo bus compressor. Put it on a mix bus, a drum bus or the master to glue parts together.",
            "THRESHOLD: where squeezing starts. 0 on the knob = -15 dBFS; turn left to squeeze more, right for less.",
            "GAIN REDUCTION needle: how many dB it is turning the bus down right now (2-4 dB is classic glue).",
            "ATTACK: how fast it grabs. 0.1-1 ms tames peaks; 10-30 ms lets the drum hits punch through first.",
            "RELEASE: how fast it lets go. AUTO lets short hits recover fast and holds steady under long loud parts.",
            "RATIO: how hard it squeezes above the threshold. 2:1 gentle glue, 4:1 firm, 10:1 almost a limiter.",
            "MAKEUP: turns the bus back up after squeezing. Match the level with BYPASS so you hear the glue, not loudness.",
            "SIDECHAIN HP: stops the 808 and kick from pumping everything (try 60-120 Hz).",
            "EXTERNAL SC: lets another track (send it to the side-chain input) push this bus down, e.g. the kick.",
            "AUTO FADE: switch FADE ON and the bus fades out over FADE TIMER seconds; switch it OFF to fade back in.",
            "MIX: blend the squeezed sound with the untouched one (parallel / New York compression).",
            "OUTPUT TRIM: final level. ANALOG: a touch of warm console colour. COMP IN/OUT: compressor only on/off.",
            "MASTER BYPASS: everything off with a 10 ms crossfade, no clicks.",
            "UNDO / REDO step back through your knob moves. SIZE changes the window size. Click this page to close it.",
        };
        using namespace hem::mixbond;
        // generic test signal must cross the threshold so ATTACK / RELEASE / RATIO / SC HP have something to change
        i.testSetup = {{kThreshold, -6.0}, {kScHpf, 1.0}, {kAnalog, 1.0}, {kMix, 70.0}};
        // EXTERNAL SC listens to the side-chain, which the generic test leaves silent, so it falls back to the bus
        // (same sound): proven by mixbond_external_key. FADE is a slow timer: proven by mixbond_fade.
        i.testSkip = {kExtSc, kFade, kFadeTime};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM MixBond", 0x48454D52, 0x4D584244, 0x2C61E5A7, 0x00000001, 0x48454D52, 0x4D584244, 0x2C61E5A7, 0x00000002,
                 "Fx|Dynamics")
