// HEM LevelPilot - plugin definition: ids, faceplate and help page (Plate Vault "HEM LevelPilot - Automatic Vocal Leveling").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LevelPilotEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::levelpilot {
namespace {

std::string fmt(const char* f, double v) {
    char b[96];
    std::snprintf(b, sizeof b, f, v);
    return b;
}

// a round status lamp with its caption underneath
void lamp(UiBuilder& b, double cx, double cy, int slot, CColor on, const std::string& caption) {
    b.live(CRect(cx - 11, cy - 11, cx + 11, cy + 11), [slot, on](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const bool lit = u.tele(slot) > 0.5f;
        if (lit)
            for (int i = 3; i >= 1; --i) {
                c->setFillColor(col::alpha(on, 40 * (4 - i)));
                c->drawEllipse(CRect(r).inset(3 - i, 3 - i), kDrawFilled);
            }
        c->setFillColor(lit ? on : CColor(40, 44, 50, 255));
        c->drawEllipse(CRect(r).inset(4, 4), kDrawFilled);
        c->setFrameColor(CColor(0, 0, 0, 200));
        c->setLineWidth(1.2);
        c->drawEllipse(CRect(r).inset(4, 4), kDrawStroked);
    }, [slot](UiContext& u) { return u.tele(slot) > 0.5f ? 1.0 : 0.0; });
    b.label(CRect(cx - 60, cy + 13, cx + 60, cy + 30), caption, 11.5, col::label);
}

// dB marks beside a vertical fader (matches the Fader's own geometry: cap length = 0.6 x width)
void faderScale(UiBuilder& b, const CRect& f, double mn, double mx, const std::vector<double>& marks, bool left) {
    b.paint(left ? CRect(f.left - 46, f.top, f.left - 2, f.bottom) : CRect(f.right + 2, f.top, f.right + 46, f.bottom),
            [f, mn, mx, marks, left](CDrawContext* c, const CRect& r) {
                const double capL = f.getWidth() * 0.6, len = f.getHeight() - capL;
                for (double m : marks) {
                    const double y = f.bottom - capL / 2 - (m - mn) / (mx - mn) * len;
                    c->setFrameColor(CColor(150, 158, 172, 200));
                    c->setLineWidth(1.0);
                    if (left) c->drawLine(CPoint(r.right - 10, y), CPoint(r.right - 2, y));
                    else c->drawLine(CPoint(r.left + 2, y), CPoint(r.left + 10, y));
                    plainText(c, left ? CRect(r.left, y - 8, r.right - 12, y + 8) : CRect(r.left + 12, y - 8, r.right, y + 8),
                              m > 0 ? "+" + std::to_string(static_cast<int>(m)) : std::to_string(static_cast<int>(m)), 11.5, col::label,
                              left ? kRightText : kLeftText, false);
                }
            });
}

// dB marks under a horizontal slider
void sliderScale(UiBuilder& b, const CRect& f, double mn, double mx, const std::vector<double>& marks) {
    b.paint(CRect(f.left, f.bottom + 2, f.right, f.bottom + 22), [f, mn, mx, marks](CDrawContext* c, const CRect& r) {
        const double capL = f.getHeight() * 0.6, len = f.getWidth() - capL;
        for (double m : marks) {
            const double x = f.left + capL / 2 + (m - mn) / (mx - mn) * len;
            plainText(c, CRect(x - 20, r.top, x + 20, r.bottom), std::to_string(static_cast<int>(m)), 11.5, col::label, kCenterText, false);
        }
    });
}

void buildUi(UiBuilder& b) {
    b.height(1100);
    const double Y1 = b.y1();
    b.title("LEVELPILOT", "AUTOMATIC VOCAL LEVELING", "LOOK-AHEAD RIDE  -  MUSIC-AWARE  -  BLEED GUARD  -  HOST AUTOMATION");
    b.toolBar(CRect(1090, 186, 1430, 218));
    b.toggle(kBypass, CRect(1440, 186, 1552, 218), "BYPASS", 14.0, col::amber);

    const double T = 250, B = 790;
    // ================= DETECTION
    b.panel(CRect(120, T, 560, B), "DETECTION", col::cyan, 18.0);
    b.label(CRect(140, T + 40, 300, T + 62), "TARGET", 15.0, col::label, kLeftText);
    b.valueBox(kTarget, CRect(420, T + 38, 540, T + 66), 15.0);
    const CRect ts(140, T + 76, 540, T + 112);
    FaderStyle hs;
    hs.horizontal = true;
    b.fader(kTarget, ts, hs);
    sliderScale(b, ts, -42.0, 0.0, {-42, -36, -30, -24, -18, -12, -6, 0});
    // live: where the vocal is now (amber tick) and where it is being pulled to (cyan tick)
    b.live(CRect(ts.left, ts.bottom + 24, ts.right, ts.bottom + 44), [ts](CDrawContext* c, const CRect& r, UiContext& u) {
        const double capL = ts.getHeight() * 0.6, len = ts.getWidth() - capL;
        auto xAt = [&](double db) { return ts.left + capL / 2 + (std::clamp(db, -42.0, 0.0) + 42.0) / 42.0 * len; };
        recess(c, r, 3.0);
        const double lv = u.tele(kTLevel);
        if (lv > -60.0) {
            c->setFillColor(col::amber);
            c->drawRect(CRect(r.left + 3, r.top + 6, xAt(lv), r.bottom - 6), kDrawFilled);
        }
        c->setFillColor(col::cyan);
        const double tx = xAt(u.tele(kTTargetEff));
        c->drawRect(CRect(tx - 1.5, r.top + 2, tx + 1.5, r.bottom - 2), kDrawFilled);
    }, [](UiContext& u) { return std::round(u.tele(kTLevel) * 2.0) * 1000.0 + std::round(u.tele(kTTargetEff) * 2.0); });
    b.label(CRect(140, T + 160, 540, T + 178), "amber = vocal level now   -   cyan line = where LevelPilot is steering it", 11.0, col::dim);

    KnobStyle bi;
    bi.bipolar = true;
    bi.tickCount = 9;
    b.knob(kVoiceDetect, 240, T + 290, 100, "VOICE DETECT", bi, true, "-12", "+12");
    b.knob(kMusicDetect, 440, T + 290, 100, "MUSIC DETECT", bi, true, "-12", "+12");
    b.select(kSpeed, kFast, CRect(140, T + 430, 210, T + 470), "FAST", 14.0, col::cyan);
    b.select(kSpeed, kSlow, CRect(218, T + 430, 288, T + 470), "SLOW", 14.0, col::cyan);
    lamp(b, 330, T + 444, kTSide, CColor(80, 230, 120, 255), "SIDECHAIN");
    lamp(b, 400, T + 444, kTMusicInf, CColor(80, 230, 120, 255), "MUSIC INFL.");
    lamp(b, 466, T + 444, kTRiding, col::cyan, "RIDING");
    lamp(b, 526, T + 444, kTResting, col::amber, "RESTING");
    b.readout(CRect(140, T + 490, 540, T + 520), [](UiContext& c) {
        if (c.tele(kTSide) < 0.5f) return std::string("music: no side-chain (MUSIC DETECT idle)");
        return fmt("music on the side-chain: %.1f dBFS", c.tele(kTMusic));
    }, 12.0, col::dim, false);

    // ================= GAIN LIMITS
    b.panel(CRect(572, T, 900, B), "GAIN LIMITS", col::cyan, 18.0);
    const std::vector<double> m12 = {12, 9, 6, 3, 0, -3, -6, -9, -12};
    b.label(CRect(584, T + 40, 734, T + 60), "MAX GAIN", 13.0, col::label);
    b.label(CRect(738, T + 40, 888, T + 60), "MIN GAIN", 13.0, col::label);
    b.valueBox(kMaxGain, CRect(614, T + 62, 704, T + 88), 13.0, col::cyan);
    b.valueBox(kMinGain, CRect(768, T + 62, 858, T + 88), 13.0, col::amber);
    FaderStyle lim;
    lim.glow = col::amber;
    lim.zeroFrac = 0.5;
    const CRect fMax(659, T + 96, 699, T + 400), fMin(813, T + 96, 853, T + 400);
    b.fader(kMaxGain, fMax, lim);
    b.fader(kMinGain, fMin, lim);
    faderScale(b, fMax, -12, 12, m12, true);
    faderScale(b, fMin, -12, 12, m12, true);
    b.knob(kIdleGain, 660, T + 470, 76, "IDLE GAIN", bi, true, "-12", "+12");
    b.label(CRect(754, T + 418, 888, T + 438), "SPAN", 14.0, col::label);
    b.readout(CRect(764, T + 444, 878, T + 480), [](UiContext& c) {
        return fmt("%.1f dB", std::fabs(c.plain(kMaxGain) - c.plain(kMinGain)));
    }, 17.0, col::cyan, true);

    // ================= MOTOR RIDE
    b.panel(CRect(912, T, 1200, B), "MOTOR RIDE", col::cyan, 18.0);
    b.readout(CRect(996, T + 40, 1116, T + 72), [](UiContext& c) { return fmt("%+.1f dB", c.tele(kTRide)); }, 17.0, col::cyan, true);
    FaderStyle ride;
    ride.glow = col::cyan;
    ride.zeroFrac = 0.5;
    ride.slot = kTRide;
    ride.teleMin = -12.0;
    ride.teleMax = 12.0;
    const CRect fr(1030, T + 86, 1082, T + 500);
    b.fader(kRide, fr, ride);
    faderScale(b, fr, -12, 12, m12, true);
    b.readout(CRect(924, T + 506, 1188, T + 528), [](UiContext& c) {
        const int a = static_cast<int>(std::lround(c.plain(kAutomation)));
        return std::string(a == kAutoRead ? "READ: fader plays host automation" : a == kAutoWrite ? "WRITE: rides go to host automation"
                                                                                                   : "riding live");
    }, 11.0, col::dim, false);

    // ================= OUTPUT
    b.panel(CRect(1212, T, 1558, B), "OUTPUT", col::cyan, 18.0);
    KnobStyle ok = bi;
    ok.arc = col::cyan;
    b.knob(kOutTrim, 1385, T + 140, 130, "OUTPUT TRIM", ok, true, "-12", "+12");
    lamp(b, 1385, T + 262, kTClip, CColor(240, 40, 30, 255), "CLIP");
    b.label(CRect(1232, T + 316, 1538, T + 336), "LOW LATENCY", 14.0, col::label);
    b.select(kLowLatency, 0.0, CRect(1290, T + 344, 1380, T + 376), "OFF", 13.0, col::cyan);
    b.select(kLowLatency, 1.0, CRect(1390, T + 344, 1480, T + 376), "ON", 13.0, col::amber);
    b.readout(CRect(1232, T + 380, 1538, T + 400), [](UiContext& c) {
        return std::string(c.plain(kLowLatency) >= 0.5 ? "no look-ahead, 0 ms delay" : "20 ms look-ahead (host compensates)");
    }, 11.0, col::dim, false);
    b.label(CRect(1232, T + 420, 1400, T + 440), "BLEED GUARD", 14.0, col::label, kLeftText);
    b.valueBox(kBleedGuard, CRect(1430, T + 416, 1538, T + 444), 13.0);
    const CRect bg(1232, T + 452, 1538, T + 484);
    b.fader(kBleedGuard, bg, hs);
    sliderScale(b, bg, -48.0, -12.0, {-48, -36, -24, -12});
    b.readout(CRect(1232, T + 516, 1538, T + 536), [](UiContext& c) { return fmt("output peak %.1f dBFS", c.tele(kTOutPk)); }, 11.5, col::dim, false);

    // ================= AUTOMATION
    b.panel(CRect(120, 802, 1558, 880), "");
    b.label(CRect(150, 822, 380, 860), "AUTOMATION", 18.0, col::label, kLeftText, true);
    b.select(kAutomation, kAutoOff, CRect(420, 820, 560, 862), "OFF", 16.0, col::cyan);
    b.select(kAutomation, kAutoWrite, CRect(580, 820, 720, 862), "WRITE", 16.0, col::amber);
    b.select(kAutomation, kAutoRead, CRect(740, 820, 880, 862), "READ", 16.0, col::cyan);
    b.label(CRect(910, 822, 1540, 860), "HOST AUTOMATION: WRITE records the ride onto the \"Ride\" lane, READ plays it back", 12.5, col::dim, kLeftText);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::levelpilot

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM LevelPilot";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x4C564C50, 0x71C2A05E, 0x00000001}, c[4] = {0x48454D52, 0x4C564C50, 0x71C2A05E, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::levelpilot::params();
        i.presets = hem::levelpilot::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::levelpilot::LevelPilotEngine>(); };
        i.buildUi = &hem::levelpilot::buildUi;
        i.help = {
            "LEVELPILOT  -  rides your vocal fader for you, word by word, so every line sits at the same level.",
            "TARGET: the level you want the vocal at (RMS dBFS). The amber bar shows the vocal now, the cyan line the goal.",
            "VOICE DETECT: + makes the detector listen more to the voice's presence band, - more to the whole signal.",
            "MUSIC DETECT: send your beat to the side-chain input; the vocal is then kept this many dB against the beat.",
            "FAST / SLOW: how quickly it rides. FAST for rap and quick lines, SLOW for smooth singing.",
            "MAX GAIN / MIN GAIN: the most it may push up or pull down. SPAN shows the range in between.",
            "IDLE GAIN: where the fader rests between phrases (when the input is under the BLEED GUARD).",
            "BLEED GUARD: anything quieter than this is treated as bleed or room noise and is NOT pushed up.",
            "MOTOR RIDE: shows the ride. In READ you can drag it or draw the 'Ride' lane in your DAW.",
            "AUTOMATION: WRITE sends every ride to your DAW's automation (arm the lane for write / touch).",
            "LOW LATENCY: OFF = it hears 20 ms ahead so it rides before the word; ON = zero delay for tracking.",
            "OUTPUT TRIM: final level. CLIP lights if the output goes over 0 dBFS.  BYPASS: off with no clicks.",
            "UNDO / REDO step back through your changes. SIZE changes the window size. Click this page to close it.",
        };
        using namespace hem::levelpilot;
        // the generic test signal must sit above the bleed guard and off the target so the ride has work to do
        i.testSetup = {{kTarget, -18.0}, {kMaxGain, 12.0}, {kMinGain, -12.0}, {kIdleGain, -6.0}};
        // IDLE GAIN only acts in the gaps between phrases, and the generic signal has none (levelpilot_bleed_guard_and_idle).
        // EXT-only, automation and look-ahead behaviour are proven by the engine tests (levelpilot_*): MUSIC DETECT
        // needs a side-chain (silent in the generic test); READ follows the Ride lane, which the generic test leaves
        // at 0 = same as no ride; Ride itself only acts in READ; WRITE sounds like OFF by design
        i.testSkip = {kMusicDetect, kAutomation, kRide, kIdleGain};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM LevelPilot", 0x48454D52, 0x4C564C50, 0x71C2A05E, 0x00000001, 0x48454D52, 0x4C564C50, 0x71C2A05E, 0x00000002,
                 "Fx|Dynamics")
