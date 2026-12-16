// HEM BusFoundry - plugin definition: ids, faceplate (Plate Vault "HEM BUSFOUNDRY"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BusFoundryEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::busfoundry {
namespace {

void vu(UiBuilder& b, int slot, const CRect& r, const char* title) {
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 6.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -7, -5, -3, 0, 3, 6};
    v.title = title;
    b.needle(slot, r, v);
}

void onOff(UiBuilder& b, int p, double x, double y, CColor c) {
    b.select(p, 0.0, CRect(x, y, x + 100, y + 40), "OFF", 14.0, c);
    b.select(p, 1.0, CRect(x + 110, y, x + 210, y + 40), "ON", 14.0, c);
}

void buildUi(UiBuilder& b) {
    b.height(1330);
    const double Y1 = b.y1();
    b.title("HEM BUSFOUNDRY", "FLEXIBLE BUS DYNAMICS", "FEEDBACK / FEEDFORWARD  -  STEREO LINK  -  ANALOG");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row 1: THRESHOLD | VU L / R + IN GR OUT + CLIP | OUTPUT MAKEUP + AUTO MAKEUP
    const double T = 298, B = 650;
    b.panel(CRect(120, T, 420, B), "THRESHOLD", col::cyan, 18.0);
    {
        KnobStyle k;
        k.arc = col::cyan;
        b.knob(kThreshold, 270, T + 170, 170, "", k, true, "-40", "+10");
    }
    b.panel(CRect(432, T, 1230, B), "", col::cyan, 15.0);
    vu(b, kTVuL, CRect(452, T + 16, 822, T + 236), "LEFT  VU");
    vu(b, kTVuR, CRect(840, T + 16, 1210, T + 236), "RIGHT  VU");
    b.selector(kVuMode, CRect(500, T + 262, 860, T + 304), 3, 10.0, 15.0, col::amber);
    b.label(CRect(940, T + 252, 1040, T + 270), "CLIP", 13.0, col::label);
    b.live(CRect(974, T + 274, 1006, T + 306), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTClip) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTClip)); });
    b.action(1, CRect(1050, T + 270, 1160, T + 306), "RESET", 13.0, col::cyan);
    b.readout(CRect(452, T + 312, 1210, T + 336), [](UiContext& u) {
        char s[96];
        std::snprintf(s, sizeof s, "gain reduction  L %.1f dB   R %.1f dB", u.tele(kTGrL), u.tele(kTGrR));
        return std::string(s);
    }, 12.0, col::dim, false);
    b.panel(CRect(1242, T, 1558, B), "OUTPUT MAKEUP", col::amber, 18.0);
    {
        KnobStyle k;
        k.arc = col::amber;
        k.bipolar = true;
        b.knob(kMakeup, 1350, T + 170, 150, "", k, true, "-24", "+24");
        b.label(CRect(1446, T + 46, 1550, T + 66), "AUTO MAKEUP", 11.5, col::label);
        b.selector(kAutoMakeup, CRect(1460, T + 74, 1546, T + 170), 1, 8.0, 13.0, col::cyan);
        b.readout(CRect(1252, B - 40, 1548, B - 14), [](UiContext& u) {
            char s[64];
            std::snprintf(s, sizeof s, "auto adds %+.1f dB", u.tele(kTAutoMk));
            return std::string(s);
        }, 11.5, col::dim, false);
    }

    // ================= row 2: ATTACK | RATIO | RELEASE | VARIABLE RELEASE
    const double T2 = 662, B2 = 840;
    b.panel(CRect(120, T2, 500, B2), "ATTACK", col::cyan, 16.0);
    b.selector(kAttack, CRect(136, T2 + 54, 484, T2 + 100), 7, 6.0, 13.0, col::cyan);
    b.label(CRect(136, T2 + 108, 484, T2 + 126), "ms", 12.0, col::label);
    b.panel(CRect(512, T2, 892, B2), "RATIO", col::cyan, 16.0);
    b.selector(kRatio, CRect(528, T2 + 54, 876, T2 + 100), 7, 6.0, 13.0, col::cyan);
    b.panel(CRect(904, T2, 1330, B2), "RELEASE", col::cyan, 16.0);
    b.selector(kRelease, CRect(920, T2 + 54, 1314, T2 + 100), 7, 5.0, 12.5, col::cyan);
    b.label(CRect(920, T2 + 108, 1314, T2 + 126), "seconds", 12.0, col::label);
    b.panel(CRect(1342, T2, 1558, B2), "VARIABLE RELEASE", col::cyan, 14.0);
    {
        KnobStyle k;
        k.arc = col::cyan;
        b.knob(kVarRelease, 1450, T2 + 92, 76, "", k, true, "0.05", "3 s");
    }

    // ================= row 3: KNEE | DETECTOR WEIGHT | TOPOLOGY | STEREO LINK | LINK FILTER
    const double T3 = 852, B3 = 980;
    b.panel(CRect(120, T3, 400, B3), "KNEE", col::cyan, 15.0);
    b.selector(kKnee, CRect(136, T3 + 56, 384, T3 + 98), 3, 6.0, 13.0, col::cyan);
    b.panel(CRect(412, T3, 712, B3), "DETECTOR WEIGHT", col::cyan, 15.0);
    b.selector(kWeight, CRect(428, T3 + 56, 696, T3 + 98), 3, 6.0, 12.5, col::cyan);
    b.panel(CRect(724, T3, 980, B3), "TOPOLOGY", col::cyan, 15.0);
    b.selector(kTopology, CRect(740, T3 + 56, 964, T3 + 98), 2, 6.0, 12.0, col::cyan);
    b.panel(CRect(992, T3, 1330, B3), "STEREO LINK", col::cyan, 15.0);
    b.selector(kLink, CRect(1004, T3 + 56, 1318, T3 + 98), 7, 4.0, 11.5, col::cyan);
    b.panel(CRect(1342, T3, 1558, B3), "LINK FILTER", col::cyan, 15.0);
    b.selector(kLinkFilter, CRect(1352, T3 + 56, 1548, T3 + 98), 4, 4.0, 12.0, col::cyan);

    // ================= row 4: ANALOG | COMP IN | EXT SIDECHAIN | MASTER BYPASS
    const double T4 = 992, B4 = Y1 - 74;
    b.panel(CRect(120, T4, 420, B4), "ANALOG", col::cyan, 15.0);
    onOff(b, kAnalog, 165, T4 + 60, col::cyan);
    b.panel(CRect(432, T4, 732, B4), "COMP IN", col::cyan, 15.0);
    b.selector(kCompIn, CRect(477, T4 + 60, 687, T4 + 100), 2, 10.0, 14.0, col::cyan);
    b.panel(CRect(744, T4, 1200, B4), "EXT SIDECHAIN", col::cyan, 15.0);
    onOff(b, kExtSc, 770, T4 + 60, col::cyan);
    b.live(CRect(1000, T4 + 52, 1180, T4 + 108), [](CDrawContext* c, const CRect& r, UiContext& u) {
        const bool on = u.plain(kExtSc) > 0.5;
        recess(c, r, 6.0);
        plainText(c, CRect(r.left, r.top + 6, r.right, r.top + 26), "FEEDFORWARD", 12.0, on ? col::amber : col::dim, kCenterText, on);
        plainText(c, CRect(r.left, r.top + 28, r.right, r.bottom - 6), "ONLY", 12.0, on ? col::amber : col::dim, kCenterText, on);
    }, [](UiContext& u) { return u.plain(kExtSc); });
    b.panel(CRect(1212, T4, 1558, B4), "MASTER BYPASS", col::cyan, 15.0);
    b.toggle(kBypass, CRect(1260, T4 + 50, 1510, T4 + 112), "MASTER BYPASS", 14.0, col::cyan);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::busfoundry

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM BusFoundry";
        i.category = "Fx|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x42534644, 0x5E0C7A91, 0x00000001}, c[4] = {0x48454D52, 0x42534644, 0x5E0C7A91, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::busfoundry::params();
        i.presets = hem::busfoundry::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::busfoundry::BusFoundryEngine>(); };
        i.buildUi = &hem::busfoundry::buildUi;
        i.help = {
            "BUSFOUNDRY  -  a bus compressor for drum, music and mix buses. Starts neutral: THRESHOLD 0 dB touches nothing.",
            "THRESHOLD: lower it until the VUs (set to GR) dip 1-3 dB on a mix bus, 4-8 dB on drums.",
            "RATIO 1.5-INF: how hard it squeezes. ATTACK: slower lets the hits through (punch). RELEASE: or VAR + the knob.",
            "KNEE: HARD = firm, SOFT = gentle. DETECTOR WEIGHT: NORMAL follows loudness, STRONG grabs every hit.",
            "TOPOLOGY: FEEDBACK = smooth vintage glue, FEEDFORWARD = tight and precise.",
            "STEREO LINK: 100 = both sides move together (image stays put), IND = each side on its own.",
            "LINK FILTER: HP stops the kick / 808 pumping everything; LP / BP make the body / mids drive it.",
            "AUTO MAKEUP puts back the lost level; OUTPUT MAKEUP trims on top. ANALOG ON adds warm saturation.",
            "COMP IN OUT = hear it without compression. EXT SIDECHAIN ON = another track (kick) drives it (feed-forward only).",
            "VU: IN / GR / OUT. CLIP lights over 0 dBFS; RESET clears it. MASTER BYPASS = the untouched sound. No delay.",
        };
        using namespace hem::busfoundry;
        i.testSetup = {{kThreshold, -30.0}, {kAutoMakeup, kManual}, {kRelease, kReleaseVar}, {kVarRelease, 200.0}};
        // EXT SIDECHAIN needs a side-chain signal (the generic rig has none): busfoundry_ext_sidechain. KNEE only acts
        // within 6 dB of the threshold, which a broadband test signal crosses too briefly: busfoundry_static_curve
        i.testSkip = {kExtSc, kKnee};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM BusFoundry", 0x48454D52, 0x42534644, 0x5E0C7A91, 0x00000001, 0x48454D52, 0x42534644, 0x5E0C7A91, 0x00000002, "Fx|Dynamics")
