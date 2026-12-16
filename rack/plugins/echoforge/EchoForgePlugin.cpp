// HEM EchoForge - plugin definition: ids, faceplate (Plate Vault "HEM ECHOFORGE"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EchoForgeEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::echoforge {
namespace {

std::string fmt(const char* f, double v) {
    char s[64];
    std::snprintf(s, sizeof s, f, v);
    return s;
}

Button* localButton(UiBuilder& b, const CRect& r, const char* text, double size, std::function<void()> fn, CColor c = col::cyan) {
    auto* bt = new Button(r, b.ctx, Button::Mode::Local, -1, 0, text, size, c);
    bt->onPress = std::move(fn);
    b.add(bt);
    return bt;
}

void delaySide(UiBuilder& b, double x0, double x1, double T, double B, int note, int ms, int tele, const char* title, CColor c) {
    b.panel(CRect(x0, T, x1, B), title, c, 17.0);
    const double cx = (x0 + x1) / 2;
    b.stepper(note, CRect(cx - 110, T + 40, cx + 110, T + 76), 16.0);
    b.readout(CRect(cx - 100, T + 82, cx + 100, T + 106), [tele](UiContext& u) { return fmt("%.0f ms", u.tele(tele)); }, 15.0, col::label, false);
    KnobStyle k;
    k.arc = c;
    b.knob(ms, cx, T + 214, 150, "", k, true, "1 ms", "5000 ms");
}

void buildUi(UiBuilder& b) {
    b.height(1370);
    const double Y1 = b.y1();
    b.title("HEM ECHOFORGE", "MODULATED CHARACTER DELAY", "SYNC  -  PING PONG  -  FEEDBACK TO 200 %  -  CHARACTER  -  MIDI LEARN");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row 1: LEFT DELAY | SYNC MODE | LINK / PING PONG / POLARITY | RIGHT DELAY | FEEDBACK
    const double T = 298, B = 650;
    delaySide(b, 120, 470, T, B, kLeftNote, kLeftMs, kTTimeL, "LEFT DELAY", col::cyan);
    b.panel(CRect(482, T, 790, B), "SYNC MODE", col::cyan, 17.0);
    b.selector(kSyncMode, CRect(500, T + 40, 772, T + 76), 3, 6.0, 14.0, col::cyan);
    b.label(CRect(500, T + 96, 772, T + 116), "BPM", 14.0, col::label);
    b.valueBox(kBpm, CRect(536, T + 122, 696, T + 162), 20.0, col::cyan);
    {
        UiContext* c = &b.ctx;
        localButton(b, CRect(704, T + 122, 744, T + 141), "+", 13.0, [c] { c->setPlain(kBpm, std::min(300.0, std::round(c->plain(kBpm)) + 1.0)); });
        localButton(b, CRect(704, T + 143, 744, T + 162), "-", 13.0, [c] { c->setPlain(kBpm, std::max(40.0, std::round(c->plain(kBpm)) - 1.0)); });
        // TAP: the average of the last taps (2 s gap starts over) sets BPM and switches SYNC MODE to BPM
        auto taps = std::make_shared<std::vector<double>>();
        localButton(b, CRect(520, T + 190, 752, T + 270), "TAP", 22.0, [c, taps] {
            const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
            if (!taps->empty() && now - taps->back() > 2.0) taps->clear();
            taps->push_back(now);
            if (taps->size() > 5) taps->erase(taps->begin());
            if (taps->size() >= 2) {
                const double per = (taps->back() - taps->front()) / static_cast<double>(taps->size() - 1);
                c->setPlain(kBpm, std::clamp(60.0 / per, 40.0, 300.0));
                c->setPlain(kSyncMode, kSyncBpm);
            }
        });
        b.readout(CRect(500, T + 290, 772, T + 314), [](UiContext& u) {
            const int m = static_cast<int>(std::lround(u.plain(kSyncMode)));
            if (m == kSyncHost) return fmt("host tempo %.1f BPM", u.tele(kTTempo));
            if (m == kSyncBpm) return fmt("tempo %.1f BPM (box / TAP)", u.plain(kBpm));
            return std::string("free time: the ms knobs");
        }, 12.0, col::dim, false);
    }
    b.panel(CRect(802, T, 1036, B), "", col::cyan, 15.0);
    b.label(CRect(812, T + 12, 1026, T + 32), "DUAL LINK", 13.0, col::label);
    b.toggle(kDualLink, CRect(864, T + 36, 974, T + 70), "LINK", 13.0, col::cyan);
    b.label(CRect(812, T + 82, 1026, T + 102), "PING PONG", 13.0, col::label);
    b.toggle(kPingPong, CRect(864, T + 106, 974, T + 140), "ON", 13.0, col::cyan);
    b.label(CRect(812, T + 152, 1026, T + 172), "DIRECTION", 13.0, col::label);
    b.selector(kDirection, CRect(820, T + 176, 1018, T + 210), 2, 6.0, 13.0, col::cyan);
    b.label(CRect(812, T + 224, 1026, T + 244), "POLARITY", 13.0, col::label);
    b.label(CRect(822, T + 254, 846, T + 282), "L", 14.0, col::label);
    b.toggle(kPolL, CRect(850, T + 250, 910, T + 286), "\xC3\x98", 15.0, col::amber);
    b.label(CRect(926, T + 254, 950, T + 282), "R", 14.0, col::label);
    b.toggle(kPolR, CRect(954, T + 250, 1014, T + 286), "\xC3\x98", 15.0, col::amber);
    delaySide(b, 1048, 1340, T, B, kRightNote, kRightMs, kTTimeR, "RIGHT DELAY", col::amber);
    b.panel(CRect(1352, T, 1558, B), "FEEDBACK", col::amber, 17.0);
    {
        KnobStyle k;
        k.arc = col::amber;
        b.knob(kFeedback, 1455, T + 170, 140, "", k, true, "0", "200 %");
        b.label(CRect(1362, B - 60, 1548, B - 24), "over 100 % = self-oscillating", 10.5, col::dim);
    }

    // ================= row 2: MODULATION | FILTER | CHARACTER + LOFI | WET / DRY
    const double T2 = 662, B2 = 980, cy2 = T2 + 160;
    KnobStyle kc;
    kc.arc = col::cyan;
    b.panel(CRect(120, T2, 300, B2), "MODULATION DEPTH", col::cyan, 13.0);
    b.knob(kModDepth, 210, cy2, 104, "", kc, true, "0", "100");
    b.panel(CRect(312, T2, 492, B2), "MODULATION RATE", col::cyan, 13.0);
    b.knob(kModRate, 402, cy2, 104, "", kc, true, "0.1", "6k");
    b.panel(CRect(504, T2, 1036, B2), "FILTER", col::cyan, 17.0);
    b.knob(kHighPass, 630, cy2, 110, "HIGH PASS", kc, true, "20 Hz", "20 kHz");
    b.toggle(kFilterLink, CRect(720, cy2 - 52, 820, cy2 - 14), "LINK", 13.0, col::cyan);
    b.toggle(kFilterOff, CRect(720, cy2 + 6, 820, cy2 + 44), "OFF", 13.0, col::amber);
    b.knob(kLowPass, 910, cy2, 110, "LOW PASS", kc, true, "20 Hz", "20 kHz");
    b.panel(CRect(1048, T2, 1340, B2), "CHARACTER", col::cyan, 17.0);
    b.selector(kCharacter, CRect(1070, T2 + 40, 1180, B2 - 24), 1, 6.0, 13.0, col::cyan);
    b.label(CRect(1200, T2 + 60, 1320, T2 + 80), "LOFI", 14.0, col::label);
    b.toggle(kLofi, CRect(1210, T2 + 86, 1310, T2 + 122), "ON", 14.0, col::amber);
    b.readout(CRect(1190, T2 + 150, 1330, B2 - 24), [](UiContext& u) {
        const char* d[5] = {"clean", "1: tape", "2: analog BBD", "3: 12-bit digital", "4: dirty drive"};
        return std::string(d[std::clamp(static_cast<int>(std::lround(u.plain(kCharacter))), 0, 4)]);
    }, 12.0, col::dim, false);
    b.panel(CRect(1352, T2, 1558, B2), "WET / DRY", col::cyan, 15.0);
    b.knob(kMix, 1455, cy2, 110, "", kc, true, "DRY", "WET");

    // ================= row 3: OUTPUT | STEREO OUTPUT LEVEL | MIDI LEARN | MASTER BYPASS
    const double T3 = 992, B3 = Y1 - 74;
    b.panel(CRect(120, T3, 420, B3), "OUTPUT", col::cyan, 15.0);
    {
        KnobStyle k;
        k.arc = col::cyan;
        k.bipolar = true;
        b.knob(kOutput, 230, T3 + 100, 84, "", k, true, "-18", "+18");
    }
    b.panel(CRect(432, T3, 1036, B3), "STEREO OUTPUT LEVEL", col::cyan, 15.0);
    {
        MeterStyle m;
        m.dbMin = -36.0;
        m.dbMax = 0.0;
        m.horizontal = true;
        m.segments = 36;
        m.holdSlot = kTHoldL;
        b.label(CRect(444, T3 + 44, 464, T3 + 66), "L", 14.0, col::label);
        b.meter(kTOutL, CRect(470, T3 + 44, 900, T3 + 66), m);
        m.holdSlot = kTHoldR;
        b.label(CRect(444, T3 + 76, 464, T3 + 98), "R", 14.0, col::label);
        b.meter(kTOutR, CRect(470, T3 + 76, 900, T3 + 98), m);
        b.paint(CRect(470, T3 + 102, 900, T3 + 122), [](CDrawContext* c, const CRect& r) {
            for (double d : {-36.0, -24.0, -12.0, -6.0, 0.0}) {
                const double x = r.left + (d + 36.0) / 36.0 * r.getWidth();
                plainText(c, CRect(std::max(x - 22, r.left), r.top, std::min(x + 22, r.right), r.bottom),
                          d == 0.0 ? "0 dB" : std::to_string(static_cast<int>(d)), 11.5, col::label, kCenterText, false);
            }
        });
        b.label(CRect(912, T3 + 40, 1024, T3 + 58), "PEAK", 12.0, col::label);
        b.readout(CRect(912, T3 + 60, 1024, T3 + 88), [](UiContext& u) { return fmt("%.1f", std::max(u.tele(kTHoldL), u.tele(kTHoldR))); }, 13.0,
                  col::cyan, true);
        UiContext* c = &b.ctx;
        localButton(b, CRect(922, T3 + 96, 1014, T3 + 126), "RESET", 12.0, [c] { c->action(1); });
    }
    b.panel(CRect(1048, T3, 1300, B3), "MIDI LEARN", col::cyan, 15.0);
    b.toggle(kLearn, CRect(1070, T3 + 50, 1210, T3 + 92), "LEARN", 14.0, col::amber);
    b.live(CRect(1222, T3 + 56, 1254, T3 + 88), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, col::amber, u.tele(kTLearn) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTLearn)); });
    b.readout(CRect(1060, T3 + 100, 1290, T3 + 124), [](UiContext& u) {
        const float l = u.tele(kTLearn);
        if (l > 1.5f) return std::string("now move a MIDI knob");
        if (l > 0.5f) return std::string("move a control first");
        return fmt("%.0f of 8 assigned", u.tele(kTMaps));
    }, 11.5, col::dim, false);
    b.panel(CRect(1312, T3, 1558, B3), "MASTER BYPASS", col::cyan, 15.0);
    b.toggle(kBypass, CRect(1340, T3 + 46, 1530, T3 + 110), "MASTER BYPASS", 14.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
    b.ctx.onUserEdit = [](UiContext& u, int p, double old) {
        std::vector<double> v(u.info().params.size());
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = u.plain(static_cast<int>(i));
        for (const auto& [i, x] : linkedMoves(v, p, old)) u.setPlain(i, x);
    };
}

} // namespace
} // namespace hem::echoforge

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM EchoForge";
        i.category = "Fx|Delay";
        const uint32_t p[4] = {0x48454D52, 0x45434846, 0x91A64D2B, 0x00000001}, c[4] = {0x48454D52, 0x45434846, 0x91A64D2B, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::echoforge::params();
        i.presets = hem::echoforge::presets();
        i.midiLearn = true;
        i.makeEngine = [] { return std::make_unique<hem::echoforge::EchoForgeEngine>(); };
        i.buildUi = &hem::echoforge::buildUi;
        i.help = {
            "ECHOFORGE  -  stereo echo with tape / analog / digital character. Starts DRY: turn WET / DRY up to hear echoes.",
            "LEFT / RIGHT DELAY: pick a note value (synced) or turn the ms knob (switches SYNC MODE to MS).",
            "SYNC MODE: HOST = your song's tempo, BPM = the BPM box (+ / -, or click TAP in time), MS = free time.",
            "DUAL LINK: turning one side moves the other too. PING PONG: echoes bounce between the speakers;",
            "      DIRECTION says which side starts. POLARITY flips one side's echoes (wider, hollow sound).",
            "FEEDBACK: how many repeats. Over 100 % they build up on purpose (self-oscillation, held by a soft limiter).",
            "MODULATION DEPTH / RATE: wobble on the echoes (slow = chorus / tape wow, very fast = metallic FM).",
            "FILTER: HIGH PASS / LOW PASS on the echoes (each repeat gets thinner / darker). LINK keeps their spacing, OFF bypasses.",
            "CHARACTER: 1 tape, 2 analog (dark, warm), 3 12-bit digital, 4 dirty. LOFI: old-sampler crunch.",
            "OUTPUT: level. Meters show the output with a peak hold; RESET clears it.",
            "MIDI LEARN: click LEARN, move a control here, then move a knob on your MIDI controller. Up to 8 assignments.",
            "      In FL Studio send the controller to this plugin's MIDI input (Reaper: arm the track for MIDI).",
            "MASTER BYPASS = the untouched sound. No delay added to the dry signal.",
        };
        using namespace hem::echoforge;
        i.testSetup = {{kMix, 50.0}, {kFeedback, 40.0}, {kModDepth, 30.0}, {kHighPass, 100.0}, {kLowPass, 8000.0}, {kSyncMode, kSyncMs},
                       {kLeftMs, 120.0}, {kRightMs, 180.0}};
        // DUAL LINK / FILTER LINK only act on the faceplate when another control moves; MIDI LEARN needs MIDI: echoforge_links /
        // echoforge_midi_learn
        // POLARITY and DIRECTION are proven on single-side signals in echoforge_stereo; note values in echoforge_sync
        i.testSkip = {kDualLink, kFilterLink, kLearn, kLeftNote, kRightNote, kBpm, kDirection};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM EchoForge", 0x48454D52, 0x45434846, 0x91A64D2B, 0x00000001, 0x48454D52, 0x45434846, 0x91A64D2B, 0x00000002, "Fx|Delay")
