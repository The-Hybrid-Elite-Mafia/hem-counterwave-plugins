// HEM Elite Rack - shared stereo screens: goniometer (M up, S across), correlation bar.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace hem::stereo::ui {
using namespace VSTGUI;
using namespace hem::rack;

// goniometer from n telemetry (l, r) pairs at slots [lSlot .. lSlot+n), [rSlot .. rSlot+n)
inline void goniometer(UiBuilder& b, const CRect& r, int lSlot, int rSlot, int n, const std::string& caption, bool polar = false) {
    b.live(r, [=](CDrawContext* c, const CRect& rr, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, rr, 8.0);
        const double cx = (rr.left + rr.right) * 0.5, cy = (rr.top + rr.bottom) * 0.5 + 6;
        const double rad = std::min(rr.getWidth(), rr.getHeight() - 30) * 0.45;
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        c->drawLine(CPoint(cx - rad, cy), CPoint(cx + rad, cy));
        c->drawLine(CPoint(cx, cy - rad), CPoint(cx, cy + rad));
        const double d = rad * 0.7071;
        c->drawLine(CPoint(cx - d, cy - d), CPoint(cx + d, cy + d));
        c->drawLine(CPoint(cx + d, cy - d), CPoint(cx - d, cy + d));
        if (polar) c->drawEllipse(CRect(cx - rad, cy - rad, cx + rad, cy + rad), kDrawStroked);
        plainText(c, CRect(cx - 10, cy - rad - 18, cx + 10, cy - rad - 2), "M", 11.0, col::dim, kCenterText, false);
        plainText(c, CRect(cx - rad - 18, cy - 8, cx - rad - 2, cy + 8), "L", 11.0, col::dim, kCenterText, false);
        plainText(c, CRect(cx + rad + 2, cy - 8, cx + rad + 18, cy + 8), "R", 11.0, col::dim, kCenterText, false);
        // auto gain: the loudest point reaches the ring (never more than x8)
        double pk = 1e-6;
        for (int k = 0; k < n; ++k) pk = std::max(pk, static_cast<double>(std::max(std::fabs(u.tele(lSlot + k)), std::fabs(u.tele(rSlot + k)))));
        const double g = std::min(8.0, 0.7071 / pk) * rad;
        c->setFillColor(col::alpha(col::cyan, 200));
        for (int k = 0; k < n; ++k) {
            const double l = u.tele(lSlot + k), rv = u.tele(rSlot + k);
            double x = (rv - l) * 0.7071 * g, y = -(l + rv) * 0.7071 * g; // S across, M up
            if (polar) {
                const double a = std::atan2(x, -y), m = std::hypot(x, y);
                x = m * std::sin(a * 0.5);
                y = -m * std::fabs(std::cos(a * 0.5));
            }
            c->drawRect(CRect(cx + x - 1, cy + y - 1, cx + x + 1, cy + y + 1), kDrawFilled);
        }
        if (!caption.empty()) plainText(c, CRect(rr.left + 8, rr.bottom - 20, rr.right - 8, rr.bottom - 4), caption, 11.0, col::dim, kCenterText, false);
    }, [=](UiContext& u) {
        double k = 0.0;
        for (int i = 0; i < n; i += 5) k += u.tele(lSlot + i) * (i + 1) + u.tele(rSlot + i) * (i + 2);
        return k;
    });
}

// horizontal correlation bar -1 .. +1 with its value
inline void correlationBar(UiBuilder& b, const CRect& r, int slot) {
    b.live(r, [slot](CDrawContext* c, const CRect& rr, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, rr, 6.0);
        CRect bar(rr.left + 14, rr.top + 12, rr.right - 14, rr.top + 34);
        const double v = std::clamp(static_cast<double>(u.tele(slot)), -1.0, 1.0);
        const double mid = (bar.left + bar.right) * 0.5, x = mid + v * bar.getWidth() * 0.5;
        c->setFillColor(v < 0.0 ? col::amber : col::cyan);
        c->drawRect(CRect(std::min(mid, x), bar.top, std::max(mid, x), bar.bottom), kDrawFilled);
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->drawRect(bar, kDrawStroked);
        const char* lab[5] = {"-1", "-0.5", "0", "+0.5", "+1"};
        for (int k = 0; k < 5; ++k) {
            const double xx = bar.left + bar.getWidth() * k / 4.0;
            c->drawLine(CPoint(xx, bar.bottom), CPoint(xx, bar.bottom + 5));
            plainText(c, CRect(xx - 20, bar.bottom + 6, xx + 20, bar.bottom + 22), lab[k], 11.0, col::dim, kCenterText, false);
        }
    }, [slot](UiContext& u) { return static_cast<double>(u.tele(slot)); });
}

} // namespace hem::stereo::ui
