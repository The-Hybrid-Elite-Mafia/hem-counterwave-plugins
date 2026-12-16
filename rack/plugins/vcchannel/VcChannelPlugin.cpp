// HEM VoiceCircuit Vocal Channel - plugin definition: ids, faceplate (Plate Vault "HEM VOICECIRCUIT vocal channel"),
// help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EqGraphUi.h"
#include "RackFactory.h"
#include "RackUi.h"
#include "VcChannelEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::vcch {
namespace {

double rate(UiContext& u) { return u.tele(kTRate) > 8000.0f ? u.tele(kTRate) : 48000.0; }
std::array<double, kNumParams> values(UiContext& u) {
    std::array<double, kNumParams> v{};
    for (int k = 0; k < kNumParams; ++k) v[static_cast<std::size_t>(k)] = u.plain(k);
    return v;
}
const char* kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

void knob(UiBuilder& b, int p, double cx, double cy, double d, const char* lab, CColor c, bool bip = false, const char* lo = "", const char* hi = "") {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    b.knob(p, cx, cy, d, lab, k, true, lo, hi);
}

void meterColumn(UiBuilder& b, double x0, double x1, double top, double bot, bool out) {
    b.panel(CRect(x0, top, x1, bot), out ? "OUTPUT" : "INPUT", col::cyan, 17.0);
    MeterStyle ms;
    ms.dbMin = -48;
    ms.dbMax = 0;
    ms.segments = 24;
    const double mx = x0 + 22, mt = top + 46, mb = top + 400;
    b.meter(out ? kTOutL : kTInL, CRect(mx, mt, mx + 16, mb), ms);
    b.meter(out ? kTOutR : kTInR, CRect(mx + 20, mt, mx + 36, mb), ms);
    b.meterScale(CRect(mx, mt, mx + 36, mb), ms, {0, -3, -6, -9, -12, -18, -24, -30, -36, -42, -48}, true, 11.0);
    FaderStyle fs;
    fs.glow = col::cyan;
    fs.zeroFrac = 0.5;
    const double cx = (x0 + x1) / 2;
    const double fb = bot - (out ? 160 : 48);
    b.fader(out ? kOutput : kInput, CRect(cx - 22, mb + 24, cx + 22, fb), fs);
    b.valueBox(out ? kOutput : kInput, CRect(x0 + 10, fb + 6, x1 - 10, fb + 34), 12.5);
}

void buildUi(UiBuilder& b) {
    b.height(1300);
    const double Y1 = b.y1();
    b.title("VOICECIRCUIT", "COMPLETE VOCAL CHANNEL", "GATE  -  COMP  -  DE-ESS  -  TONE  -  SATURATE  -  AIR  -  PITCH  -  FX");
    b.toolBar(CRect(262, 246, 1416, 286));
    const double top = 246, bot = Y1 - 74;
    meterColumn(b, 120, 250, top, bot, false);
    meterColumn(b, 1428, 1558, top, bot, true);
    b.toggle(kActive, CRect(1440, bot - 104, 1546, bot - 64), "ACTIVE", 14.0, col::cyan);
    b.toggle(kBypass, CRect(1440, bot - 54, 1546, bot - 14), "BYPASS", 14.0, col::amber);

    // ================= row 1: GATE | COMPRESSOR | DE-ESSER | EQ (TONE)
    const double r1T = 298, r1B = 548, kcy = r1T + 100;
    b.panel(CRect(262, r1T, 512, r1B), "GATE", col::cyan, 15.0);
    knob(b, kGateThr, 330, kcy, 58, "THRESHOLD", col::cyan, false, "OFF", "0");
    b.live(CRect(410, r1T + 50, 500, r1T + 130), [](CDrawContext* c, const CRect& r, UiContext& u) {
        const bool on = u.plain(kGateThr) > kGateOff + 0.01;
        const bool open = !on || u.tele(kTGate) > -6.0f;
        skin::led(c, u, CRect(r.left + 30, r.top + 4, r.left + 60, r.top + 34), on ? col::cyan : col::dim, on && open);
        plainText(c, CRect(r.left, r.top + 40, r.right, r.top + 58), !on ? "OFF" : open ? "OPEN" : "CLOSED", 12.0, on ? col::cyan : col::dim,
                  kCenterText, false);
    }, [](UiContext& u) { return (u.tele(kTGate) > -6.0f ? 1.0 : 0.0) + u.norm(kGateThr) * 3.0; });
    knob(b, kGateAttack, 400, r1B - 70, 40, "ATTACK", col::cyan);
    knob(b, kGateRelease, 470, r1B - 70, 40, "RELEASE", col::cyan);

    b.panel(CRect(524, r1T, 944, r1B), "COMPRESSOR", col::amber, 15.0);
    NeedleStyle gr;
    gr.dbMin = 0.0;
    gr.dbMax = 20.0;
    gr.reduction = true;
    gr.marks = {0, 4, 8, 12, 16, 20};
    gr.title = "GR";
    b.needle(kTGr, CRect(536, r1T + 40, 704, r1B - 50), gr);
    b.readout(CRect(540, r1B - 44, 700, r1B - 16), [](UiContext& u) {
        char s[40];
        std::snprintf(s, sizeof s, "GR  %.1f dB", static_cast<double>(u.tele(kTGr)));
        return std::string(s);
    }, 13.0, col::amber);
    knob(b, kCompThr, 754, kcy, 50, "THRESHOLD", col::amber, false, "-60", "0");
    knob(b, kCompRatio, 830, kcy, 50, "RATIO", col::amber, false, "1.1", "12");
    knob(b, kCompGain, 906, kcy, 50, "GAIN", col::amber, false, "0", "24");

    b.panel(CRect(956, r1T, 1226, r1B), "DE-ESSER", col::cyan, 15.0);
    knob(b, kDsFreq, 1003, kcy, 46, "FREQUENCY", col::cyan, false, "3k", "12k");
    knob(b, kDsThr, 1091, kcy, 46, "THRESHOLD", col::cyan, false, "-60", "0");
    knob(b, kDsRange, 1179, kcy, 46, "RANGE", col::cyan, false, "0", "20");
    MeterStyle dm;
    dm.dbMin = 0.0;
    dm.dbMax = 20.0;
    dm.reduction = true;
    dm.horizontal = true;
    b.label(CRect(972, r1B - 72, 1210, r1B - 56), "REDUCTION", 11.5, col::label, kLeftText);
    b.meter(kTDs, CRect(972, r1B - 52, 1130, r1B - 38), dm);
    b.readout(CRect(1136, r1B - 58, 1212, r1B - 32), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "-%.1f dB", static_cast<double>(u.tele(kTDs)));
        return std::string(s);
    }, 12.0, col::cyan);

    b.panel(CRect(1238, r1T, 1416, r1B), "EQ (TONE)", col::amber, 15.0);
    knob(b, kEqLow, 1283, kcy, 46, "LOW", col::amber, true, "-12", "+12");
    knob(b, kEqHigh, 1371, kcy, 46, "HIGH", col::amber, true, "-12", "+12");
    b.label(CRect(1246, r1B - 60, 1320, r1B - 40), "120 Hz SHELF", 10.5, col::label);
    b.label(CRect(1334, r1B - 60, 1408, r1B - 40), "8 kHz SHELF", 10.5, col::label);

    // ================= row 2: VOICE SHAPER | PITCH / FORMANT
    const double r2T = 560, r2B = 860;
    b.panel(CRect(262, r2T, 904, r2B), "VOICE SHAPER", col::cyan, 15.0);
    hem::eqs::ui::GraphConfig g;
    g.dbTop = 15.0;
    g.dbBottom = -15.0;
    g.marks = {12, 6, 0, -6, -12};
    g.spectrum = kTSpec;
    g.curve = [](UiContext& u, double f) { return VcChannelEngine::toneDb(values(u), f, rate(u)); };
    g.nodes = [](UiContext& u) {
        std::vector<hem::eqs::ui::GraphNode> v;
        const double f[5] = {kLowHz, kBodyHz, kMudHz, kPresHz, kHighHz};
        const int gp[5] = {kEqLow, kBody, -1, kPresence, kEqHigh};
        const char* nm[5] = {"LO", "B", "C", "P", "HI"};
        for (int k = 0; k < 5; ++k) {
            hem::eqs::ui::GraphNode n;
            n.f = f[k];
            n.db = gp[k] >= 0 ? u.plain(gp[k]) : -9.0 * u.plain(kClarity) / 100.0;
            n.fParam = -1;
            n.gParam = gp[k];
            n.label = nm[k];
            n.col = k == 2 ? col::amber : col::cyan;
            v.push_back(n);
        }
        return v;
    };
    g.key = [](UiContext& u) { return hem::eqs::ui::paramKey(u); };
    b.add(new hem::eqs::ui::EqGraph(CRect(274, r2T + 36, 620, r2B - 10), b.ctx, g));
    knob(b, kBody, 680, r2T + 92, 46, "BODY", col::cyan, true, "-12", "+12");
    knob(b, kPresence, 762, r2T + 92, 46, "PRESENCE", col::cyan, true, "-12", "+12");
    knob(b, kClarity, 844, r2T + 92, 46, "CLARITY", col::amber, false, "0", "100");
    knob(b, kDepth, 712, r2T + 222, 46, "DEPTH", col::cyan, false, "0", "100");
    knob(b, kWidth, 812, r2T + 222, 46, "WIDTH", col::cyan, false, "0", "200");

    b.panel(CRect(916, r2T, 1416, r2B), "PITCH / FORMANT", col::amber, 15.0);
    knob(b, kPitch, 972, r2T + 92, 52, "PITCH", col::amber, true, "-12", "+12");
    knob(b, kFormant, 1062, r2T + 92, 52, "FORMANT", col::amber, true, "-12", "+12");
    knob(b, kPfMix, 1152, r2T + 92, 52, "MIX", col::amber, false, "0", "100");
    b.toggle(kLink, CRect(1204, r2T + 60, 1272, r2T + 90), "LINK", 12.0, col::amber);
    b.live(CRect(1284, r2T + 40, 1404, r2T + 150), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 6.0);
        const bool on = std::lround(u.plain(kScale)) != kScaleOff;
        const bool voiced = u.tele(kTVoiced) > 0.5f;
        char s[48];
        plainText(c, CRect(r.left, r.top + 6, r.right, r.top + 22), "TUNER", 10.5, col::label, kCenterText, false);
        if (!on) {
            plainText(c, CRect(r.left, r.top + 34, r.right, r.top + 62), "OFF", 20.0, col::dim, kCenterText, false);
        } else {
            const int n = static_cast<int>(std::lround(u.tele(kTNote)));
            std::snprintf(s, sizeof s, "%s%d", kNoteNames[((n % 12) + 12) % 12], n / 12 - 1);
            plainText(c, CRect(r.left, r.top + 30, r.right, r.top + 62), voiced ? s : "--", 22.0, voiced ? col::cyan : col::dim, kCenterText, voiced);
            std::snprintf(s, sizeof s, "%+.0f c", static_cast<double>(u.tele(kTCorr)));
            plainText(c, CRect(r.left, r.top + 66, r.right, r.top + 84), s, 12.0, col::amber, kCenterText, false);
            // correction bar: centre = in tune, +-100 cents
            const double cx = r.getCenter().x, w = r.getWidth() / 2 - 10;
            const double x = cx + std::clamp(static_cast<double>(u.tele(kTCorr)) / 100.0, -1.0, 1.0) * w;
            c->setFillColor(col::dim);
            c->drawRect(CRect(r.left + 10, r.bottom - 16, r.right - 10, r.bottom - 12), kDrawFilled);
            c->setFillColor(col::amber);
            c->drawRect(CRect(std::min(cx, x), r.bottom - 18, std::max(cx, x) + 1, r.bottom - 10), kDrawFilled);
        }
    }, [](UiContext& u) { return u.tele(kTNote) * 7.0 + u.tele(kTCorr) + u.tele(kTVoiced) * 1000.0 + u.plain(kScale) * 31.0; });
    const double sy = r2T + 206;
    const int sp[4] = {kKey, kScale, kRange, kReference};
    const char* sl[4] = {"KEY", "SCALE", "RANGE", "REFERENCE"};
    const double sx[5] = {932, 1022, 1160, 1290, 1404};
    for (int k = 0; k < 4; ++k) {
        b.label(CRect(sx[k], sy - 28, sx[k + 1] - 10, sy - 8), sl[k], 11.5, col::label, kLeftText);
        b.stepper(sp[k], CRect(sx[k], sy - 4, sx[k + 1] - 10, sy + 30), 12.0);
    }
    b.label(CRect(932, sy + 42, 1404, sy + 62), "SCALE OFF = no correction.  KEY + SCALE pull every sung note onto the scale.", 10.5, col::label, kLeftText);

    // ================= row 3: SATURATION | AIR | FX
    const double r3T = 872, r3B = bot, k3 = r3T + 96;
    b.panel(CRect(262, r3T, 604, r3B), "SATURATION", col::amber, 15.0);
    knob(b, kSatDrive, 320, k3, 54, "DRIVE", col::amber, false, "0", "100");
    knob(b, kSatTone, 433, k3, 54, "TONE", col::amber, true, "DARK", "BRT");
    knob(b, kSatMix, 546, k3, 54, "MIX", col::amber, false, "0", "100");
    b.label(CRect(280, r3B - 62, 590, r3B - 44), "ADDED HARMONICS", 11.5, col::label, kLeftText);
    MeterStyle sm;
    sm.dbMin = -60.0;
    sm.dbMax = -6.0;
    sm.horizontal = true;
    b.meter(kTSat, CRect(280, r3B - 40, 590, r3B - 26), sm);

    b.panel(CRect(616, r3T, 904, r3B), "AIR", col::cyan, 15.0);
    knob(b, kAirAmount, 666, k3, 48, "AMOUNT", col::cyan, false, "0", "100");
    knob(b, kAirFreq, 760, k3, 48, "FREQ", col::cyan, false, "5k", "20k");
    knob(b, kAirMix, 854, k3, 48, "MIX", col::cyan, false, "0", "100");

    b.panel(CRect(916, r3T, 1416, r3B), "FX", col::amber, 15.0);
    b.selector(kFxType, CRect(1000, r3T + 8, 1400, r3T + 32), 3, 6.0, 12.0, col::amber);
    knob(b, kFxRate, 976, k3 + 10, 50, "RATE", col::amber, false, "0", "100");
    knob(b, kFxTime, 1066, k3 + 10, 50, "TIME", col::amber, false, "0", "100");
    knob(b, kFxMix, 1156, k3 + 10, 50, "MIX", col::amber, false, "0", "100");
    b.live(CRect(1214, r3T + 50, 1404, r3T + 170), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 6.0);
        const int t = static_cast<int>(std::lround(u.plain(kFxType)));
        const double rv = fxRateValue(t, u.plain(kFxRate)), tv = fxTimeValue(t, u.plain(kFxTime));
        char a[48], bb[48];
        if (t == kChorus) {
            std::snprintf(a, sizeof a, "RATE   %.2f Hz", rv);
            std::snprintf(bb, sizeof bb, "TIME   %.1f ms", tv);
        } else if (t == kDelay) {
            std::snprintf(a, sizeof a, "FEEDBACK  %.0f %%", rv);
            std::snprintf(bb, sizeof bb, "TIME   %.0f ms", tv);
        } else {
            std::snprintf(a, sizeof a, "PRE-DELAY  %.0f ms", rv);
            std::snprintf(bb, sizeof bb, "DECAY   %.2f s", tv);
        }
        const char* names[3] = {"CHORUS", "DELAY", "REVERB"};
        plainText(c, CRect(r.left, r.top + 8, r.right, r.top + 26), names[std::clamp(t, 0, 2)], 13.0, col::amber, kCenterText, true);
        plainText(c, CRect(r.left + 10, r.top + 40, r.right - 6, r.top + 60), a, 12.5, col::cyan, kLeftText, false);
        plainText(c, CRect(r.left + 10, r.top + 66, r.right - 6, r.top + 86), bb, 12.5, col::cyan, kLeftText, false);
        char m[32];
        std::snprintf(m, sizeof m, "MIX   %.0f %%", u.plain(kFxMix));
        plainText(c, CRect(r.left + 10, r.top + 92, r.right - 6, r.top + 112), m, 12.5, col::label, kLeftText, false);
    }, [](UiContext& u) { return u.plain(kFxType) * 1000.0 + u.plain(kFxRate) * 3.0 + u.plain(kFxTime) * 7.0 + u.plain(kFxMix); });

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::vcch

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM VoiceCircuit Channel";
        i.category = "Fx|Channel Strip";
        const uint32_t p[4] = {0x48454D52, 0x56434348, 0x7E1B4A93, 0x00000001}, c[4] = {0x48454D52, 0x56434348, 0x7E1B4A93, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::vcch::params();
        i.presets = hem::vcch::presets();
        i.makeEngine = [] { return std::make_unique<hem::vcch::VcChannelEngine>(); };
        i.buildUi = &hem::vcch::buildUi;
        i.help = {
            "VOICECIRCUIT VOCAL CHANNEL  -  everything a lead vocal needs in one plugin, in this order:",
            "gate, pitch / formant, compressor, de-esser, EQ, voice shaper, saturation, air, depth, width, FX.",
            "Everything starts neutral: your vocal passes unchanged until you turn something up.",
            "INPUT / OUTPUT faders: level in and out. ACTIVE off = the channel is muted. BYPASS = the untouched vocal.",
            "GATE: THRESHOLD all the way down = off. Raise it until noise between lines goes quiet. ATTACK / RELEASE = speed.",
            "COMPRESSOR: lower THRESHOLD until the needle moves 3-6 dB, RATIO = how hard, GAIN = make the level back up.",
            "DE-ESSER: FREQUENCY = where the 's' lives, THRESHOLD = when it starts, RANGE = the most it may cut.",
            "EQ (TONE): LOW (120 Hz shelf), HIGH (8 kHz shelf).  VOICE SHAPER: BODY (200 Hz), PRESENCE (3.5 kHz),",
            "      CLARITY (cuts boxiness, adds a touch of 2.5 kHz), DEPTH (steps the voice back into a room), WIDTH.",
            "SATURATION: DRIVE = warmth / grit, TONE = darker or brighter grit, MIX = how much of it.",
            "AIR: AMOUNT = sparkle on top, FREQ = where the air starts, MIX.",
            "PITCH / FORMANT: PITCH moves the notes, FORMANT the throat size, LINK = both together (chipmunk / giant).",
            "      KEY + SCALE = pitch correction to that scale (SCALE OFF = none). RANGE = your voice, REFERENCE = A4 tuning.",
            "FX: pick CHORUS, DELAY or REVERB. The screen shows what RATE and TIME mean for each. MIX = how much.",
            "33 ms of delay (pitch engine; your DAW makes it up automatically). Click this page to close it.",
        };
        using namespace hem::vcch;
        // every control audible on the test signal (a steady mix, no gaps): compressor and de-esser working, pitch and
        // formant moved, saturation, air and FX on
        i.testSetup = {{kCompThr, -12.0}, {kCompRatio, 4.0}, {kDsThr, -40.0}, {kDsRange, 12.0}, {kEqLow, 4.0}, {kEqHigh, 4.0},
                       {kSatDrive, 50.0}, {kAirAmount, 50.0}, {kPitch, 2.0}, {kFormant, 2.0}, {kBody, 4.0}, {kPresence, 4.0},
                       {kClarity, 50.0}, {kDepth, 50.0}, {kWidth, 150.0}, {kFxMix, 40.0}, {kSatTone, 50.0}, {kSatMix, 70.0},
                       {kAirMix, 70.0}, {kPfMix, 70.0}};
        // the GATE only acts in the gaps between phrases (the generic test signal has none): proven by test_vcchannel
        // "gate closes and opens". KEY / SCALE / RANGE / REFERENCE need a sung note: proven by test_vcchannel
        // "scale correction pulls a sharp note".
        i.testSkip = {kGateThr, kGateAttack, kGateRelease, kKey, kScale, kRange, kReference};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM VoiceCircuit Channel", 0x48454D52, 0x56434348, 0x7E1B4A93, 0x00000001, 0x48454D52, 0x56434348, 0x7E1B4A93, 0x00000002,
                 "Fx|Channel Strip")
