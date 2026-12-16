// HEM Tube Compressor - plugin definition: ids, faceplate and help page (Plate Vault "HEM TUBE COMPRESSOR").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackCompUi.h"
#include "RackFactory.h"
#include "TubeCompressorEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;
using namespace hem::rackcomp;

namespace hem::tubecomp {
namespace {

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("TUBE COMPRESSOR", "WARM TUBE DYNAMICS", "VARI-MU / OPTO / FET  -  TUBE DRIVE  -  2x OVERSAMPLING  -  AUTO GAIN");

    // ================= row T: POWER | BYPASS | TUBE / OPTO / FET | OVERSAMPLE | AUTO GAIN | SETTINGS
    const double tT = 246, tB = 312;
    b.panel(CRect(120, tT, 1558, tB), "", col::cyan);
    b.power(kPower, 160, (tT + tB) / 2, 34, col::amber);
    b.label(CRect(184, tT + 20, 250, tT + 46), "POWER", 13.0, col::label, kLeftText);
    b.toggle(kBypass, CRect(262, tT + 14, 382, tB - 14), "BYPASS", 14.0, col::amber);
    b.label(CRect(410, tT + 20, 520, tT + 46), "CHARACTER", 13.0, col::dim, kRightText);
    b.select(kCharacter, kTube, CRect(530, tT + 14, 630, tB - 14), "TUBE", 14.0, col::amber);
    b.select(kCharacter, kOpto, CRect(638, tT + 14, 738, tB - 14), "OPTO", 14.0, col::amber);
    b.select(kCharacter, kFet, CRect(746, tT + 14, 846, tB - 14), "FET", 14.0, col::cyan);
    b.toggle(kOversample, CRect(890, tT + 14, 1040, tB - 14), "OVERSAMPLE", 14.0, col::cyan);
    b.live(CRect(1046, tT + 18, 1076, tB - 18), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, col::cyan, u.plain(kOversample) > 0.5);
    }, [](UiContext& u) { return u.plain(kOversample) > 0.5 ? 1.0 : 0.0; });
    b.toggle(kAutoGain, CRect(1100, tT + 14, 1250, tB - 14), "AUTO GAIN", 14.0, col::cyan);
    b.readout(CRect(1256, tT + 20, 1370, tB - 20), [](UiContext& c) {
        char s[32];
        std::snprintf(s, sizeof s, "%+.1f dB", static_cast<double>(c.tele(kTAutoGain)));
        return std::string(s);
    }, 13.0, col::cyan, false);
    UiContext* ctx = &b.ctx;
    auto* gear = new Button(CRect(1400, tT + 14, 1540, tB - 14), b.ctx, Button::Mode::Local, -1, 0, "SETTINGS", 14.0, col::cyan);
    gear->onPress = [ctx] { ctx->helpShown = !ctx->helpShown; };
    gear->litWhen = [ctx] { return ctx->helpShown; };
    b.add(gear);

    // ================= row A: INPUT L/R | VU L | tubes | VU R | OUTPUT L/R
    const double aT = 324, aB = 612;
    ui::ledMeters(b, CRect(120, aT, 216, aB), false);
    b.panel(CRect(228, aT, 568, aB), "VU L", col::cyan, 16.0);
    ui::vu(b, kTVuOutL, CRect(238, aT + 40, 558, aT + 232), "VU");
    b.panel(CRect(580, aT, 1098, aB), "TUBES", col::amber, 16.0);
    ui::lamp(b, CRect(600, aT + 40, 740, aT + 236), kTGlow, CColor(255, 120, 30, 255), "V1  12AX7");
    ui::lamp(b, CRect(764, aT + 30, 914, aT + 236), kTGlow, CColor(255, 160, 60, 255), "GAIN CELL");
    ui::lamp(b, CRect(938, aT + 40, 1078, aT + 236), kTGlow, CColor(255, 120, 30, 255), "V2  12AX7");
    b.readout(CRect(600, aT + 244, 1078, aT + 274), [](UiContext& c) {
        char s[120];
        static const char* ch[3] = {"VARI-MU TUBE", "OPTO CELL", "FET"};
        const int k = std::clamp(static_cast<int>(std::lround(c.plain(kCharacter))), 0, 2);
        if (c.plain(kPower) < 0.5) return std::string("POWER OFF  -  signal passes untouched");
        std::snprintf(s, sizeof s, "%s  -  drive %.1f  -  reduction %.1f dB%s", ch[k], c.plain(kDrive), static_cast<double>(c.tele(kTGr)),
                      c.plain(kBypass) > 0.5 ? "  (gain cell bypassed)" : "");
        return std::string(s);
    }, 13.5, col::amber, true);
    b.panel(CRect(1110, aT, 1450, aB), "VU R", col::cyan, 16.0);
    ui::vu(b, kTVuOutR, CRect(1120, aT + 40, 1440, aT + 232), "VU");
    ui::ledMeters(b, CRect(1462, aT, 1558, aB), true);

    // ================= row B: THRESHOLD RATIO ATTACK RELEASE KNEE DRIVE MIX
    const double bT = 624, bB = 830;
    b.panel(CRect(120, bT, 1558, bB), "", col::cyan);
    const double cy = 726, d = 100;
    const double step = (1558.0 - 120.0) / 7.0;
    const auto cx = [&](int i) { return 120.0 + step * (i + 0.5); };
    KnobStyle k;
    b.knob(kThreshold, cx(0), cy, d, "THRESHOLD", k, true, "-50", "0");
    KnobStyle ak;
    ak.arc = col::amber;
    b.knob(kRatio, cx(1), cy, d, "RATIO", ak, true, "1.5:1", "20:1");
    b.knob(kAttack, cx(2), cy, d, "ATTACK", k, true, "0.1 ms", "100 ms");
    b.knob(kRelease, cx(3), cy, d, "RELEASE", k, true, "30 ms", "2.5 s");
    b.knob(kKnee, cx(4), cy, d, "KNEE", k, true, "SOFT", "HARD");
    b.knob(kDrive, cx(5), cy, d, "DRIVE", ak, true, "0", "10");
    b.knob(kMix, cx(6), cy, d, "MIX", ak, true, "0%", "100%");

    // ================= row C: GAIN REDUCTION 0..20
    const double cT = 842, cB = 1020;
    ui::grBar(b, CRect(120, cT, 1558, cT + 100), 20.0, {0, 1, 2, 3, 4, 6, 8, 10, 12, 15, 20}, false);
    b.panel(CRect(120, cT + 110, 1558, cB), "", col::cyan);
    b.readout(CRect(140, cT + 122, 1538, cB - 10), [](UiContext& c) {
        char s[160];
        std::snprintf(s, sizeof s, "in %s   -   out %s   -   VU L %+.1f   VU R %+.1f   -   latency %d samples%s", ui::fmtDb(c.tele(kTInHold)).c_str(),
                      ui::fmtDb(c.tele(kTOutHold)).c_str(), static_cast<double>(c.tele(kTVuOutL)), static_cast<double>(c.tele(kTVuOutR)),
                      static_cast<int>(c.tele(kTLatency)), c.plain(kOversample) > 0.5 ? " (2x oversampling)" : "");
        return std::string(s);
    }, 14.0, col::cyan, true);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::tubecomp

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Tube Compressor";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x54554243, 0x9D3F6A17, 0x00000001}, c[4] = {0x48454D52, 0x54554243, 0x9D3F6A17, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::tubecomp::params();
        i.presets = hem::tubecomp::presets();
        i.sidechain = false;
        i.makeEngine = [] { return std::make_unique<hem::tubecomp::TubeCompressorEngine>(); };
        i.buildUi = &hem::tubecomp::buildUi;
        i.help = {
            "TUBE COMPRESSOR  -  warm, thick compression with real tube character: vocals, 808s, buses, banjo.",
            "POWER: the whole unit on / off (off = the track passes untouched). BYPASS: takes out only the squeezing,",
            "      the tube DRIVE stays. A/B is in the bottom bar. SETTINGS: this page.",
            "CHARACTER: TUBE = vari-mu (gentle just over the threshold, firmer the louder it gets).",
            "      OPTO = light cell (smooth, slow memory release). FET = instant grab with a little bite.",
            "THRESHOLD: where squeezing starts. Starts at 0 = nothing is touched. RATIO 1.5:1 .. 20:1.",
            "ATTACK 0.1-100 ms, RELEASE 30 ms-2.5 s. KNEE: SOFT starts gradually, HARD right at the threshold.",
            "DRIVE 0-10: tube saturation before the compressor (warm 2nd + 3rd harmonics). 0 = clean.",
            "OVERSAMPLE: runs the tube at 2x for cleaner highs when driving hard (adds 32 samples of latency).",
            "AUTO GAIN: turns the level back up by itself (what an average -18 dBFS level loses). MIX: parallel blend.",
            "VU L / VU R: output average level (0 VU = -18 dBFS). INPUT / OUTPUT: peak LEDs. Tubes glow with the drive.",
            "Click this page to close it.",
        };
        using namespace hem::tubecomp;
        // every control must be heard on the generic test signal: threshold near its average level (KNEE acts), a little
        // DRIVE so OVERSAMPLE changes the sound, a ratio well above 1
        i.testSetup = {{kThreshold, -14.0}, {kMix, 70.0}, {kDrive, 4.0}, {kKnee, 0.0}};
        i.testSkip = {};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Tube Compressor", 0x48454D52, 0x54554243, 0x9D3F6A17, 0x00000001, 0x48454D52, 0x54554243, 0x9D3F6A17, 0x00000002,
                 "Fx|Dynamics")
