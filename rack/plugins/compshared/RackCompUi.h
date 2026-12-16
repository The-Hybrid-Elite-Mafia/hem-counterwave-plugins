// HEM Elite Rack - faceplate pieces shared by the batch-2 compressor plates (VSTGUI side only).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackComp.h"
#include "RackUi.h"

#include <cstdio>
#include <string>

namespace hem::rackcomp::ui {
using namespace VSTGUI;
using namespace hem::rack;

inline std::string fmtDb(float db) {
    if (db < -99.0f) return "-inf";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

// IN or OUT: a panel with stereo LED bars (-60..+6 dBFS), its scale and the held peak
inline void ledMeters(UiBuilder& b, const CRect& r, bool out) {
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

// horizontal segmented gain-reduction bar 0..maxDb with its numbers underneath and the held maximum
inline void grBar(UiBuilder& b, const CRect& r, double maxDb, const std::vector<double>& marks, bool minus) {
    b.panel(r, "GAIN REDUCTION (dB)", col::amber, 15.0);
    MeterStyle gs;
    gs.reduction = true;
    gs.horizontal = true;
    gs.dbMax = maxDb;
    gs.segments = 20;
    const CRect m(r.left + 22, r.top + 40, r.right - 22, r.top + 66);
    b.meter(kTGr, m, gs);
    b.paint(CRect(m.left - 10, m.bottom + 2, m.right + 10, m.bottom + 22), [m, maxDb, marks, minus](CDrawContext* c, const CRect&) {
        for (double v : marks) {
            const double x = m.left + 3 + (m.getWidth() - 6) * v / maxDb;
            char s[12];
            std::snprintf(s, sizeof s, minus && v > 0 ? "-%g" : "%g", v);
            plainText(c, CRect(x - 18, m.bottom + 3, x + 18, m.bottom + 21), s, 12.0, col::label, kCenterText, false);
        }
    });
    b.readout(CRect(r.right - 170, r.top + 8, r.right - 22, r.top + 30), [](UiContext& c) {
        char s[32];
        std::snprintf(s, sizeof s, "max %.1f dB", static_cast<double>(c.tele(kTGrMax)));
        return std::string(s);
    }, 12.0, col::amber, false);
}

// analog VU needle (0 VU = -18 dBFS)
inline void vu(UiBuilder& b, int slot, const CRect& r, const std::string& title) {
    NeedleStyle v;
    v.dbMin = -20.0;
    v.dbMax = 3.0;
    v.redFrom = 0.0;
    v.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    v.title = title;
    b.needle(slot, r, v);
}

// a glowing lamp (opto cell / tube): brightness follows a telemetry slot 0..1
inline void lamp(UiBuilder& b, const CRect& r, int slot, CColor glow, const std::string& caption) {
    b.live(r, [slot, glow, caption](CDrawContext* c, const CRect& q, UiContext& u) {
        const double v = std::clamp(static_cast<double>(u.tele(slot)), 0.0, 1.0);
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect bulb(q.left + 8, q.top + 6, q.right - 8, q.bottom - (caption.empty() ? 6 : 26));
        recess(c, bulb, 8.0);
        const CPoint ce = bulb.getCenter();
        const double R = std::min(bulb.getWidth(), bulb.getHeight()) * 0.42;
        for (int i = 6; i >= 1; --i) {
            const double rr = R * (0.35 + 0.11 * i);
            c->setFillColor(col::alpha(glow, static_cast<uint8_t>(std::clamp(18.0 + 230.0 * v * (7 - i) / 6.0, 0.0, 255.0) * (0.25 + 0.75 * v))));
            c->drawEllipse(CRect(ce.x - rr, ce.y - rr, ce.x + rr, ce.y + rr), kDrawFilled);
        }
        // filament
        c->setFrameColor(CColor(255, static_cast<uint8_t>(160 + 90 * v), static_cast<uint8_t>(60 + 150 * v), static_cast<uint8_t>(60 + 195 * v)));
        c->setLineWidth(1.6);
        c->drawLine(CPoint(ce.x - R * 0.5, ce.y), CPoint(ce.x + R * 0.5, ce.y));
        if (!caption.empty()) plainText(c, CRect(q.left, q.bottom - 22, q.right, q.bottom - 2), caption, 11.5, col::label, kCenterText, true);
    }, [slot](UiContext& u) { return std::round(u.tele(slot) * 60.0); });
}

} // namespace hem::rackcomp::ui
