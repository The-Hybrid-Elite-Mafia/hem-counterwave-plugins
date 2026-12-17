// HEM ChamberPlate - plugin definition: ids, faceplate (Plate Vault "HEM CHAMBERPLATE"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChamberPlateEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::chamberplate {
namespace {

void faderScale(UiBuilder& b, const CRect& f, double mn, double mx, const std::vector<std::pair<double, std::string>>& marks, bool left) {
    b.paint(left ? CRect(f.left - 48, f.top, f.left - 2, f.bottom) : CRect(f.right + 2, f.top, f.right + 48, f.bottom),
            [f, mn, mx, marks, left](CDrawContext* c, const CRect& r) {
                double at0 = 0.0, at1 = 0.0;
                Fader::travel(f, false, at0, at1);
                for (const auto& [m, t] : marks) {
                    const double y = at0 + (m - mn) / (mx - mn) * (at1 - at0);
                    c->setFrameColor(CColor(150, 158, 172, 200));
                    c->setLineWidth(1.0);
                    if (left) c->drawLine(CPoint(r.right - 10, y), CPoint(r.right - 2, y));
                    else c->drawLine(CPoint(r.left + 2, y), CPoint(r.left + 10, y));
                    plainText(c, left ? CRect(r.left, y - 9, r.right - 12, y + 9) : CRect(r.left + 12, y - 9, r.right, y + 9), t, 11.5,
                              col::label, left ? kRightText : kLeftText, false);
                }
            });
}

// a stereo pair of -24..+12 faders with value boxes
void faderPair(UiBuilder& b, int pl, int pr, double x0, double T, double B, CColor glow) {
    const std::vector<std::pair<double, std::string>> marks = {{12, "+12"}, {0, "0"}, {-12, "-12"}, {-24, "-24"}};
    FaderStyle fs;
    fs.glow = glow;
    fs.zeroFrac = 24.0 / 36.0;
    const CRect f1(x0 + 48, T + 22, x0 + 84, B - 44), f2(x0 + 132, T + 22, x0 + 168, B - 44);
    b.label(CRect(f1.left - 10, T, f1.right + 10, T + 20), "L", 13.0, col::label);
    b.label(CRect(f2.left - 10, T, f2.right + 10, T + 20), "R", 13.0, col::label);
    b.fader(pl, f1, fs);
    b.fader(pr, f2, fs);
    faderScale(b, f1, -24.0, 12.0, marks, true);
    faderScale(b, f2, -24.0, 12.0, marks, false);
    b.valueBox(pl, CRect(f1.left - 20, B - 38, f1.right + 20, B - 10), 12.0, glow);
    b.valueBox(pr, CRect(f2.left - 20, B - 38, f2.right + 20, B - 10), 12.0, glow);
}

void clipLadder(UiBuilder& b, int slotL, int slotR, int clipSlot, int action, const CRect& r) {
    b.label(CRect(r.left - 10, r.top - 22, r.right + 10, r.top - 4), "CLIP", 12.0, CColor(255, 80, 80, 255));
    b.live(CRect(r.left, r.top, r.left + 10, r.top + 10), [clipSlot](CDrawContext* c, const CRect& rr, UiContext& u) {
        skin::led(c, u, rr, CColor(255, 60, 60, 255), u.tele(clipSlot) > 0.5f);
    }, [clipSlot](UiContext& u) { return static_cast<double>(u.tele(clipSlot)); });
    MeterStyle m;
    m.dbMin = -18.0;
    m.dbMax = 6.0;
    m.segments = 12;
    const double w = (r.getWidth() - 4) / 2;
    const CRect ml(r.left, r.top + 16, r.left + w, r.bottom - 30), mr(r.left + w + 4, r.top + 16, r.right, r.bottom - 30);
    b.meter(slotL, ml, m);
    b.meter(slotR, mr, m);
    b.meterScale(CRect(ml.left, ml.top, mr.right, ml.bottom), m, {6, 0, -6, -12, -18}, true, 10.5);
    b.action(action, CRect(r.left - 8, r.bottom - 26, r.right + 40, r.bottom), "RESET", 10.5, CColor(255, 80, 80, 255));
}

void buildUi(UiBuilder& b) {
    b.height(1500);
    const double Y1 = b.y1();
    b.title("HEM CHAMBERPLATE", "CHAMBER & PLATE AMBIENCE", "TAPE ECHO INTO A REAL ROOM  -  THEN A VINTAGE PLATE");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc, kab = ka;
    kcb.bipolar = true;
    kab.bipolar = true;

    // ================= CHAMBER section
    const double T = 298;
    b.label(CRect(120, T, 700, T + 28), "CHAMBER   -   chamber ambience engine", 17.0, col::cyan, kLeftText, true);
    const double R1 = T + 34, R1b = T + 290;
    b.panel(CRect(120, R1, 330, R1b), "INPUT", col::cyan, 15.0);
    faderPair(b, kChInL, kChInR, 122, R1 + 34, R1b - 4, col::cyan);
    b.panel(CRect(340, R1, 760, R1b), "CHAMBER INPUT FILTER", col::cyan, 14.0);
    const double cy = R1 + 130;
    b.knob(kTopCut, 395, cy, 72, "TOP CUT", kc, true, "500", "20k");
    b.knob(kBassCut, 495, cy, 72, "BASS CUT", ka, true, "20", "300");
    b.knob(kBellFreq, 595, cy, 72, "BELL FREQ", kc, true, "200", "5k");
    b.knob(kBellGain, 700, cy, 72, "BELL GAIN", kab, true, "-12", "+12");
    b.panel(CRect(770, R1, 1060, R1b), "TAPE DELAY (ms)", col::cyan, 14.0);
    b.knob(kTapeL, 830, cy, 76, "LEFT", kc, true, "20", "500");
    b.knob(kTapeR, 1000, cy, 76, "RIGHT", ka, true, "20", "500");
    b.toggle(kTapeLink, CRect(884, R1 + 70, 946, R1 + 106), "LINK", 11.5, col::cyan);
    b.toggle(kTapeSync, CRect(884, R1 + 116, 946, R1 + 152), "SYNC", 11.5, col::amber);
    b.readout(CRect(780, R1b - 34, 1050, R1b - 8), [](UiContext& u) {
        char s[96];
        if (u.plain(kTapeSync) > 0.5)
            std::snprintf(s, sizeof s, "SYNC %.0f BPM: %.0f / %.0f ms", static_cast<double>(u.tele(kTBpm)), static_cast<double>(u.tele(kTTapeL)),
                          static_cast<double>(u.tele(kTTapeR)));
        else std::snprintf(s, sizeof s, "free time");
        return std::string(s);
    }, 11.0, col::dim, false);
    b.panel(CRect(1070, R1, 1330, R1b), "", col::cyan, 14.0);
    b.knob(kFeedback, 1115, cy, 64, "FEEDBACK", kc, true, "0", "10");
    b.knob(kTapeDrive, 1200, cy, 64, "DRIVE", ka, true, "0", "10");
    b.knob(kModulation, 1285, cy, 64, "MODULATION", kc, true, "0", "10");
    b.panel(CRect(1340, R1, 1558, R1b), "FEEDBACK FILTER", col::cyan, 13.0);
    b.knob(kFbTopCut, 1378, cy, 50, "TOP CUT", kc, true, "1k", "20k");
    b.knob(kFbBassCut, 1449, cy, 50, "BASS CUT", ka, true, "20", "300");
    b.knob(kFbMidGain, 1520, cy, 50, "MID GAIN", kcb, true, "-12", "+12");

    const double R2 = R1b + 10, R2b = R2 + 220;
    b.panel(CRect(120, R2, 300, R2b), "ROOM", col::cyan, 15.0);
    b.selector(kRoom, CRect(136, R2 + 44, 284, R2 + 84), 3, 6.0, 15.0, col::cyan, {"A", "B", "C"});
    b.readout(CRect(136, R2 + 96, 284, R2 + 124), [](UiContext& u) {
        static const char* n[3] = {"small", "medium", "large"};
        return std::string(n[std::clamp(static_cast<int>(std::lround(u.plain(kRoom))), 0, 2)]);
    }, 12.0, col::cyan, true);
    b.panel(CRect(310, R2, 800, R2b), "SPEAKER & MICS", col::cyan, 14.0);
    struct St { int p; const char* n; };
    const St st[4] = {{kSpeaker, "SPEAKER TYPE"}, {kFacing, "FACING"}, {kMicType, "MIC TYPE"}, {kMicPos, "MIC POSITION"}};
    for (int i = 0; i < 4; ++i) {
        const double x = 318 + i * 120;
        b.label(CRect(x, R2 + 44, x + 116, R2 + 62), st[i].n, 11.0, col::label);
        b.stepper(st[i].p, CRect(x + 4, R2 + 68, x + 112, R2 + 102), 11.5);
    }
    b.readout(CRect(322, R2 + 116, 790, R2 + 140), [](UiContext& u) {
        static const char* sp[3] = {"full-range speaker", "mid horn", "vintage cone"};
        static const char* fa[3] = {"facing the mics", "facing away (darker)", "facing a wall (more reflections)"};
        return std::string(sp[std::clamp(static_cast<int>(std::lround(u.plain(kSpeaker))), 0, 2)]) + ", " +
               fa[std::clamp(static_cast<int>(std::lround(u.plain(kFacing))), 0, 2)];
    }, 11.5, col::dim, false);
    b.readout(CRect(322, R2 + 146, 790, R2 + 170), [](UiContext& u) {
        static const char* mt[3] = {"dynamic mic", "condenser mic", "ribbon mic"};
        static const char* mp[3] = {"near: more direct sound", "center of the room", "far: more room"};
        return std::string(mt[std::clamp(static_cast<int>(std::lround(u.plain(kMicType))), 0, 2)]) + ", " +
               mp[std::clamp(static_cast<int>(std::lround(u.plain(kMicPos))), 0, 2)];
    }, 11.5, col::dim, false);
    b.panel(CRect(810, R2, 940, R2b), "TIME MULT", col::cyan, 13.0);
    b.knob(kTimeMult, 875, R2 + 110, 70, "", kc, true, "0.5", "4");
    b.panel(CRect(950, R2, 1060, R2b), "", col::cyan, 13.0);
    b.label(CRect(956, R2 + 20, 1054, R2 + 38), "TAPE", 12.0, col::label);
    b.toggle(kTapeOn, CRect(965, R2 + 42, 1045, R2 + 82), "ON", 13.0, col::cyan);
    b.label(CRect(956, R2 + 108, 1054, R2 + 126), "CHAMBER", 12.0, col::label);
    b.toggle(kChamberOn, CRect(965, R2 + 130, 1045, R2 + 170), "ON", 13.0, col::cyan);
    b.panel(CRect(1070, R2, 1340, R2b), "", col::cyan, 13.0);
    b.knob(kBalance, 1140, R2 + 100, 72, "CHAMBER / TAPE", kcb, true, "ROOM", "TAPE");
    b.knob(kChWetDry, 1272, R2 + 100, 72, "WET / DRY", kc, true, "DRY", "WET");
    b.panel(CRect(1350, R2, 1558, R2b), "OUTPUT", col::cyan, 13.0);
    b.knob(kChOutput, 1416, R2 + 112, 64, "", kcb, true, "-12", "+18");
    clipLadder(b, kTChL, kTChR, kTChClip, 1, CRect(1490, R2 + 60, 1520, R2b - 6));

    // ================= PLATE section
    const double P0 = R2b + 16;
    b.label(CRect(120, P0, 700, P0 + 28), "PLATE   -   plate ambience engine", 17.0, col::cyan, kLeftText, true);
    const double P1 = P0 + 34, P1b = Y1 - 74;
    b.panel(CRect(120, P1, 330, P1b), "INPUT", col::cyan, 15.0);
    faderPair(b, kPlInL, kPlInR, 122, P1 + 34, P1b - 60, col::cyan);
    b.toggle(kPlInLink, CRect(185, P1b - 52, 265, P1b - 16), "LINK", 12.0, col::cyan);
    b.panel(CRect(340, P1, 640, P1 + 150), "PLATE CHARACTER", col::cyan, 14.0);
    b.selector(kCharacter, CRect(356, P1 + 52, 624, P1 + 104), 4, 8.0, 17.0, col::cyan);
    b.readout(CRect(356, P1 + 112, 624, P1 + 138), [](UiContext& u) {
        static const char* n[4] = {"A  bright, short", "B  warm", "C  dark, long", "D  big, bright"};
        return std::string(n[std::clamp(static_cast<int>(std::lround(u.plain(kCharacter))), 0, 3)]);
    }, 12.0, col::dim, false);
    b.panel(CRect(340, P1 + 160, 640, P1b), "OUTPUT", col::cyan, 14.0);
    faderPair(b, kPlOutL, kPlOutR, 342, P1 + 194, P1b - 50, col::cyan);
    b.toggle(kPlOutLink, CRect(405, P1b - 44, 485, P1b - 10), "LINK", 12.0, col::cyan);
    clipLadder(b, kTPlL, kTPlR, kTPlClip, 2, CRect(560, P1 + 214, 594, P1b - 10));
    b.panel(CRect(650, P1, 1558, P1b), "", col::cyan, 14.0);
    struct Kn { int p; const char* n; bool amber; const char* lo; const char* hi; bool bip; };
    const Kn kn[8] = {{kDamper, "DAMPER", false, "0", "10", false},         {kPlBassCut, "BASS CUT", true, "0", "3", false},
                      {kPlDrive, "DRIVE", false, "0", "10", false},         {kNoise, "ANALOG NOISE", true, "0", "10", false},
                      {kTreble, "TREBLE", false, "-6", "+6", true},         {kPredelay, "PREDELAY", true, "0", "200 ms", false},
                      {kPlWetDry, "WET / DRY", false, "DRY", "WET", false}, {kCrosstalk, "CROSSTALK", true, "0", "10", false}};
    const double rowH = (P1b - P1) / 2.0;
    for (int i = 0; i < 8; ++i) {
        const double x = 650 + 113.5 + (i % 4) * 227, y = P1 + rowH * (i / 4) + rowH * 0.52;
        KnobStyle k = kn[i].amber ? ka : kc;
        k.bipolar = kn[i].bip;
        b.knob(kn[i].p, x, y, 92, kn[i].n, k, true, kn[i].lo, kn[i].hi);
    }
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
} // namespace hem::chamberplate

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ChamberPlate";
        i.category = "Fx|Reverb";
        const uint32_t p[4] = {0x48454D52, 0x43484D50, 0x7A2D5E31, 0x00000001}, c[4] = {0x48454D52, 0x43484D50, 0x7A2D5E31, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::chamberplate::params();
        i.presets = hem::chamberplate::presets();
        i.makeEngine = [] { return std::make_unique<hem::chamberplate::ChamberPlateEngine>(); };
        i.buildUi = &hem::chamberplate::buildUi;
        i.help = {
            "CHAMBERPLATE  -  two classic studio ambiences in a row: a tape echo into an echo chamber, then a plate.",
            "Starts dry: both WET / DRY knobs at 0 = the sound passes untouched. Turn up the one you want.",
            "CHAMBER: INPUT faders set the level going in. INPUT FILTER shapes what is sent (cut bass so 808s stay out).",
            "TAPE DELAY: LEFT / RIGHT echo times (LINK = same both sides, SYNC = lock to the song tempo).",
            "FEEDBACK = more repeats, DRIVE = tape grit, MODULATION = tape wow. FEEDBACK FILTER darkens / thins each repeat.",
            "ROOM A small / B medium / C large, TIME MULTIPLIER stretches it. SPEAKER, FACING, MIC and MIC POSITION change",
            "how the room is played and recorded. TAPE / CHAMBER ON switch each part; CHAMBER / TAPE sets the mix of the two.",
            "PLATE: CHARACTER A-D picks the plate, DAMPER shortens it (0 = longest), PREDELAY waits before it starts.",
            "BASS CUT and TREBLE shape the plate's sound, DRIVE warms it, ANALOG NOISE adds vintage hiss + hum, CROSSTALK",
            "blends the two sides. OUTPUT faders set the level (LINK moves both). CLIP lamps light over 0 dBFS, RESET clears.",
        };
        using namespace hem::chamberplate;
        i.testSetup = {{kChWetDry, 50.0}, {kPlWetDry, 50.0}, {kFeedback, 3.0}, {kModulation, 3.0}, {kTapeDrive, 2.0}, {kPlDrive, 2.0},
                       {kNoise, 9.5}, {kBellGain, 6.0}, {kPredelay, 20.0}, {kCrosstalk, 3.0}, {kBassCut, 60.0}, {kTopCut, 15000.0}, {kFbBassCut, 60.0},
                       {kFbTopCut, 12000.0}, {kPlBassCut, 1.0}};
        // LINK buttons are faceplate moves (chamberplate_links); SYNC only differs with a host tempo (chamberplate_sync)
        i.testSkip = {kTapeLink, kTapeSync};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ChamberPlate", 0x48454D52, 0x43484D50, 0x7A2D5E31, 0x00000001, 0x48454D52, 0x43484D50, 0x7A2D5E31, 0x00000002, "Fx|Reverb")
