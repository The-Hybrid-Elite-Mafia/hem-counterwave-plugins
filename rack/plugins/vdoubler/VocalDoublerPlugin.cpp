// HEM Vocal Doubler - plugin definition: ids, faceplate (Plate Vault "VOCAL DOUBLER"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "VocalDoublerEngine.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::vdoubler {
namespace {

void vu(UiBuilder& b, int slot, const CRect& r) {
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 3.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    v.title = "VU";
    b.needle(slot, r, v);
}

void buildUi(UiBuilder& b) {
    b.height(1200);
    const double Y1 = b.y1();
    b.title("VOCAL DOUBLER", "TWO-VOICE DOUBLE TRACKER", "NATURAL / WIDE / OCTAVE / HARMONY  -  DETUNE  -  FORMANT");

    // ================= row A: VU IN | status | VU OUT
    const double aT = 246, aB = 430;
    b.panel(CRect(120, aT, 560, aB), "VU  INPUT", col::cyan, 15.0);
    vu(b, kTVuIn, CRect(150, aT + 34, 530, aB - 10));
    b.panel(CRect(1118, aT, 1558, aB), "VU  OUTPUT", col::cyan, 15.0);
    vu(b, kTVuOut, CRect(1148, aT + 34, 1528, aB - 10));
    b.panel(CRect(572, aT, 1106, aB), "", col::amber);
    b.readout(CRect(584, aT + 20, 1094, aT + 56), [](UiContext& c) { return "MODE  " + c.text(kMode); }, 22.0, col::amber, false);
    b.readout(CRect(584, aT + 70, 1094, aT + 100), [](UiContext& c) {
        char s[128];
        const int m = static_cast<int>(std::lround(c.plain(kMode)));
        static const char* sh[4] = {"unison", "unison, hard L / R", "-12 / +12 semitones", "+4 / +7 semitones"};
        std::snprintf(s, sizeof s, "voices %s   -   detune +-%.1f cents", sh[std::clamp(m, 0, 3)], c.plain(kDetune));
        return std::string(s);
    }, 14.0, col::label, false);
    b.readout(CRect(584, aT + 108, 1094, aT + 138), [](UiContext& c) {
        char s[128];
        const double o = c.plain(kOffset);
        std::snprintf(s, sizeof s, "voice 1 at %.1f ms   -   voice 2 at %.1f ms   -   mix %.0f %%", o, o * 1.5 + 4.0, c.plain(kMix));
        return std::string(s);
    }, 14.0, col::label, false);
    b.readout(CRect(584, aT + 146, 1094, aT + 174), [](UiContext& c) {
        char s[96];
        std::snprintf(s, sizeof s, "formant %+.1f st  (blend %.0f %%)", c.plain(kFormant), c.plain(kBlend));
        return std::string(s);
    }, 14.0, col::dim, false);

    // ================= row B: VOICE 1 | VOICE 2 | waveform + PAN 1 PAN 2 OFFSET | WIDTH | MIX
    const double bT = 442, bB = 790;
    KnobStyle vk;
    vk.arc = col::cyan;
    vk.bipolar = true;
    const auto voice = [&](double x0, int lvl, int solo, int mute, const char* name) {
        b.panel(CRect(x0, bT, x0 + 210, bB), "", col::cyan);
        b.knob(lvl, x0 + 105, bT + 120, 120, name, vk, true, "-12", "+12");
        b.toggle(solo, CRect(x0 + 20, bB - 62, x0 + 100, bB - 20), "SOLO", 14.0, col::cyan);
        b.toggle(mute, CRect(x0 + 110, bB - 62, x0 + 190, bB - 20), "MUTE", 14.0, col::amber);
    };
    voice(120, kVoice1, kSolo1, kMute1, "VOICE 1");
    voice(342, kVoice2, kSolo2, kMute2, "VOICE 2");
    b.panel(CRect(564, bT, 1114, bB), "", col::cyan);
    b.live(CRect(580, bT + 14, 1098, bT + 170), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        const double mid = r.top + r.getHeight() * 0.5, h = r.getHeight() * 0.23;
        const double cyMid = r.top + r.getHeight() * 0.27, amMid = r.top + r.getHeight() * 0.73;
        for (int k = 0; k < kWaveN; ++k) {
            const double x = r.left + 8 + (r.getWidth() - 16) * k / (static_cast<double>(kWaveN) - 1.0);
            const double a = std::min(1.0, static_cast<double>(u.tele(kTWave + k)) * 1.6) * h;
            const double w = std::min(1.0, static_cast<double>(u.tele(kTWave + kWaveN + k)) * 1.6) * h;
            c->setFrameColor(col::cyan);
            c->setLineWidth(2.0);
            c->drawLine(CPoint(x, cyMid - a), CPoint(x, cyMid + a));
            c->setFrameColor(col::amber);
            c->drawLine(CPoint(x, amMid - w), CPoint(x, amMid + w));
        }
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        c->drawLine(CPoint(r.left + 6, mid), CPoint(r.right - 6, mid));
        plainText(c, CRect(r.left + 10, r.top + 4, r.left + 120, r.top + 20), "LEAD", 11.0, col::cyan, kLeftText, false);
        plainText(c, CRect(r.left + 10, mid + 4, r.left + 120, mid + 20), "DOUBLES", 11.0, col::amber, kLeftText, false);
    }, [](UiContext& u) {
        double k = 0.0;
        for (int i = 0; i < kWaveN * 2; i += 7) k += u.tele(kTWave + i) * (i + 1);
        return k;
    });
    KnobStyle pk;
    pk.arc = col::cyan;
    pk.bipolar = true;
    b.knob(kPan1, 680, bT + 250, 60, "PAN 1", pk, true, "L", "R");
    b.knob(kPan2, 839, bT + 250, 60, "PAN 2", pk, true, "L", "R");
    KnobStyle ok;
    ok.arc = col::amber;
    b.knob(kOffset, 998, bT + 250, 60, "OFFSET", ok, true, "0 ms", "50 ms");
    b.panel(CRect(1126, bT, 1336, bB), "", col::cyan);
    KnobStyle wk;
    wk.arc = col::cyan;
    wk.origin = 0.5;
    b.knob(kWidth, 1231, bT + 120, 120, "WIDTH", wk, true, "0%", "200%");
    b.toggle(kSpread, CRect(1156, bB - 62, 1306, bB - 20), "SPREAD", 14.0, col::cyan);
    b.panel(CRect(1348, bT, 1558, bB), "", col::amber);
    KnobStyle mk;
    mk.arc = col::amber;
    b.knob(kMix, 1453, bT + 120, 120, "MIX", mk, true, "0%", "100%");
    b.toggle(kPhase, CRect(1378, bB - 62, 1528, bB - 20), "PHASE", 14.0, col::amber);

    // ================= row C: MODE | MODULATION | FORMANT
    const double cT = 802, cB = Y1 - 74;
    b.panel(CRect(120, cT, 420, cB), "MODE", col::amber, 16.0);
    b.selector(kMode, CRect(150, cT + 42, 390, cB - 14), 1, 6.0, 14.0, col::amber);
    b.panel(CRect(432, cT, 1110, cB), "MODULATION", col::cyan, 16.0);
    KnobStyle ck;
    ck.arc = col::cyan;
    b.knob(kRate, 545, cT + 112, 76, "RATE", ck, true, "0.1 Hz", "10 Hz");
    b.knob(kDepth, 771, cT + 112, 76, "DEPTH", ck, true, "0%", "100%");
    b.knob(kDetune, 997, cT + 112, 76, "DETUNE", ck, true, "0 ct", "50 ct");
    b.panel(CRect(1122, cT, 1558, cB), "FORMANT", col::amber, 16.0);
    KnobStyle fk;
    fk.arc = col::amber;
    fk.bipolar = true;
    b.knob(kFormant, 1230, cT + 112, 76, "SHIFT", fk, true, "-12", "+12");
    KnobStyle bk;
    bk.arc = col::amber;
    b.knob(kBlend, 1450, cT + 112, 76, "BLEND", bk, true, "0%", "100%");

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::vdoubler

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Vocal Doubler";
        i.category = "Fx|Modulation";
        const uint32_t p[4] = {0x48454D52, 0x56444242, 0x6D19A3E5, 0x00000001}, c[4] = {0x48454D52, 0x56444242, 0x6D19A3E5, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::vdoubler::params();
        i.presets = hem::vdoubler::presets();
        i.makeEngine = [] { return std::make_unique<hem::vdoubler::VocalDoublerEngine>(); };
        i.buildUi = &hem::vdoubler::buildUi;
        i.help = {
            "VOCAL DOUBLER  -  turns one vocal take into a double-tracked one (two extra voices around the lead).",
            "MIX: starts at 0 = just your lead. Turn it up to bring the two doubles in under the lead.",
            "VOICE 1 / VOICE 2: each double's level (+-12 dB), with SOLO (hear only that voice) and MUTE.",
            "PAN 1 / PAN 2: where each double sits (L .. R). OFFSET: how late the doubles come in (0-50 ms).",
            "WIDTH: how wide the doubles spread (0 = mono, 200 % = extra wide). SPREAD: each voice also leaks to the",
            "      other side a little later (bigger, softer). PHASE: flips the doubles (try it if the sound gets thin).",
            "MODE: NATURAL (like singing it twice), WIDE (hard left / right), OCTAVE (one octave down + one up),",
            "      HARMONY (a third and a fifth above).",
            "MODULATION: RATE + DEPTH = a slow drift in timing, DETUNE = how far out of tune the doubles sing (cents).",
            "FORMANT: SHIFT changes the doubles' throat (- deeper, + smaller) without changing the notes;",
            "      BLEND = how much of that re-shaped voice the doubles use.",
            "The screen shows the lead (cyan) and the doubles (amber). About 32 ms of delay, made up by your DAW.",
            "Click this page to close it.",
        };
        using namespace hem::vdoubler;
        // the doubles must be heard; wobble and detune on so RATE / DEPTH / DETUNE all act; formant fully blended
        i.testSetup = {{kMix, 70.0}, {kDepth, 40.0}, {kDetune, 15.0}, {kFormant, 3.0}, {kBlend, 60.0}};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Vocal Doubler", 0x48454D52, 0x56444242, 0x6D19A3E5, 0x00000001, 0x48454D52, 0x56444242, 0x6D19A3E5, 0x00000002, "Fx|Modulation")
