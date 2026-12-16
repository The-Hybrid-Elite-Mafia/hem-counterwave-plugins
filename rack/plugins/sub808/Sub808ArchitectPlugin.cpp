// HEM Sub-Bass & 808 Architect - plugin definition: ids and faceplate (Plate Vault "HEM Elite Rack - Sub-Bass & 808
// Architect").
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Sub808Engine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include "vstgui/lib/cgradient.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::sub808 {
namespace {

std::string fmtDb(float db) {
    if (db < -99.0f) return "-- dB";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

std::string noteName(double f) {
    if (f <= 0.0) return "--";
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const int midi = static_cast<int>(std::lround(69.0 + 12.0 * std::log2(f / 440.0)));
    char b[16];
    std::snprintf(b, sizeof b, "%s%d", names[((midi % 12) + 12) % 12], midi / 12 - 1);
    return b;
}

std::string hzText(double f) {
    if (f <= 0.0) return "-- Hz";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f Hz", f);
    return b;
}

// DETECTED NOTE box: shows the tracked note; in MANUAL mode drag / wheel sets the note the plugin locks to
class NoteBox : public RackView {
public:
    NoteBox(const CRect& r, UiContext& ctx) : RackView(r, ctx) {}
    std::string text() const {
        if (ctx_.plain(kTrackOn) < 0.5) return "TRACKING OFF";
        if (ctx_.plain(kTrackMode) >= 0.5) {
            const double f = ctx_.plain(kManualNote);
            return noteName(f) + " / " + hzText(f);
        }
        const double f = ctx_.tele(kTF0);
        return f > 0.0 ? noteName(f) + " / " + hzText(f) : "-- Hz / --";
    }
    bool tick() override { return text() != shown_; }
    void draw(CDrawContext* c) override {
        shown_ = text();
        const bool manual = ctx_.plain(kTrackMode) >= 0.5 && ctx_.plain(kTrackOn) >= 0.5;
        recess(c, getViewSize(), 5.0, manual, col::amber);
        glowText(c, getViewSize(), shown_, 17.0, manual ? col::amber : col::cyan);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (ctx_.plain(kTrackMode) < 0.5 || !e.buttonState.isLeft()) return;
        if (e.clickCount == 2) {
            // double-click in MANUAL: take the note the tracker heard last
            const double f = ctx_.tele(kTF0);
            if (f > 0.0) ctx_.setPlain(kManualNote, f);
            e.consumed = true;
            return;
        }
        drag_ = true;
        y0_ = e.mousePosition.y;
        v0_ = ctx_.norm(kManualNote);
        ctx_.beginEdit(kManualNote);
        e.consumed = true;
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!drag_) return;
        ctx_.performEdit(kManualNote, std::clamp(v0_ + (y0_ - e.mousePosition.y) / (e.modifiers.has(ModifierKey::Shift) ? 1500.0 : 300.0), 0.0, 1.0));
        e.consumed = true;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        if (drag_) ctx_.endEdit(kManualNote);
        drag_ = false;
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        if (drag_) ctx_.endEdit(kManualNote);
        drag_ = false;
        e.consumed = true;
    }
    void onMouseWheelEvent(MouseWheelEvent& e) override {
        if (ctx_.plain(kTrackMode) < 0.5) return;
        // one semitone per notch
        const double f = ctx_.plain(kManualNote) * std::pow(2.0, (e.deltaY > 0 ? 1.0 : -1.0) / 12.0);
        ctx_.setPlain(kManualNote, std::clamp(f, 25.0, 250.0));
        e.consumed = true;
    }
private:
    std::string shown_;
    bool drag_ = false;
    double y0_ = 0.0, v0_ = 0.0;
};

void lamp(UiBuilder& b, const CRect& r, const std::string& text, int slot) {
    b.live(r, [text, slot](CDrawContext* c, const CRect& q, UiContext& u) {
        const bool on = u.tele(slot) > 0.5f;
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CPoint ce(q.left + 12, q.getCenter().y);
        if (on)
            for (int i = 3; i >= 1; --i) {
                c->setFillColor(col::alpha(col::cyan, 22 * i));
                c->drawEllipse(CRect(ce.x - 7 - i * 2, ce.y - 7 - i * 2, ce.x + 7 + i * 2, ce.y + 7 + i * 2), kDrawFilled);
            }
        c->setFillColor(on ? col::cyan : CColor(30, 36, 44, 255));
        c->drawEllipse(CRect(ce.x - 7, ce.y - 7, ce.x + 7, ce.y + 7), kDrawFilled);
        c->setFrameColor(CColor(90, 98, 112, 255));
        c->setLineWidth(1.2);
        c->drawEllipse(CRect(ce.x - 7, ce.y - 7, ce.x + 7, ce.y + 7), kDrawStroked);
        plainText(c, CRect(q.left + 28, q.top, q.right, q.bottom), text, 14.0, on ? col::label : col::dim, kLeftText);
    }, [slot](UiContext& u) { return u.tele(slot) > 0.5f ? 1.0 : 0.0; });
}

// sub analyser / scope / harmonics / pitch / levels: one screen, five views
void analyser(UiBuilder& b, const CRect& g) {
    b.live(g, [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 6.0);
        const CRect in = CRect(r).inset(44, 12);
        const CRect plot(in.left, in.top, in.right, in.bottom - 22);
        const int view = static_cast<int>(std::lround(u.plain(kView)));
        const auto fx = [&](double f) { return plot.left + plot.getWidth() * std::log(f / kSpecLo) / std::log(kSpecHi / kSpecLo); };
        const auto dy = [&](double db) { return plot.top + plot.getHeight() * std::clamp(-db / 60.0, 0.0, 1.0); };
        c->setLineWidth(1.0);
        const auto dbGrid = [&] {
            for (int d = 0; d >= -60; d -= 10) {
                c->setFrameColor(CColor(42, 48, 60, d == 0 ? 255 : 160));
                c->drawLine(CPoint(plot.left, dy(d)), CPoint(plot.right, dy(d)));
                plainText(c, CRect(r.left + 2, dy(d) - 8, plot.left - 6, dy(d) + 8), std::to_string(d), 11.5, col::dim, kRightText, false);
            }
            plainText(c, CRect(r.left + 2, plot.top - 13, plot.left - 6, plot.top - 1), "dB", 11.0, col::dim, kRightText, false);
        };
        const auto freqGrid = [&] {
            for (int f : {20, 30, 40, 50, 60, 80, 100, 120, 150, 200, 250}) {
                const double x = fx(f);
                c->setFrameColor(CColor(42, 48, 60, 160));
                c->drawLine(CPoint(x, plot.top), CPoint(x, plot.bottom));
                plainText(c, CRect(x - 18, plot.bottom + 3, x + 18, plot.bottom + 19), std::to_string(f), 11.5, col::dim, kCenterText, false);
            }
        };
        if (view == kViewAnalyzer) {
            dbGrid();
            freqGrid();
            const auto curve = [&](int base) {
                auto path = owned(c->createGraphicsPath());
                for (int p = 0; p < kSpecPoints; ++p) {
                    const double f = kSpecLo * std::pow(kSpecHi / kSpecLo, static_cast<double>(p) / (kSpecPoints - 1));
                    const CPoint q(fx(f), dy(u.tele(base + p)));
                    if (p == 0) path->beginSubpath(q);
                    else path->addLine(q);
                }
                return path;
            };
            if (auto pin = curve(kTSpecIn)) {
                c->setFrameColor(CColor(150, 158, 170, 120));
                c->setLineWidth(1.4);
                c->drawGraphicsPath(pin, CDrawContext::kPathStroked);
            }
            if (auto pout = curve(kTSpecOut)) {
                pout->addLine(CPoint(plot.right, plot.bottom));
                pout->addLine(CPoint(plot.left, plot.bottom));
                pout->closeSubpath();
                auto gr = owned(CGradient::create(0.0, 1.0, col::alpha(col::cyan, 90), col::alpha(col::cyan, 8)));
                c->fillLinearGradient(pout, *gr, CPoint(0, plot.top), CPoint(0, plot.bottom));
            }
            if (auto pl = curve(kTSpecOut)) {
                c->setFrameColor(col::cyan);
                c->setLineWidth(2.0);
                c->drawGraphicsPath(pl, CDrawContext::kPathStroked);
            }
            // the note the plugin is locked to, and the sub-band split
            const double fn = u.tele(kTFUse), fsplit = u.tele(kTSplit);
            if (fn >= kSpecLo && fn <= kSpecHi) {
                c->setFrameColor(col::amber);
                c->setLineWidth(1.6);
                c->drawLine(CPoint(fx(fn), plot.top), CPoint(fx(fn), plot.bottom));
            }
            if (fsplit >= kSpecLo && fsplit <= kSpecHi) {
                c->setFrameColor(col::alpha(col::amber, 110));
                c->setLineWidth(1.0);
                for (double y = plot.top; y < plot.bottom; y += 10) c->drawLine(CPoint(fx(fsplit), y), CPoint(fx(fsplit), std::min(plot.bottom, y + 5)));
            }
            plainText(c, CRect(plot.right - 220, plot.top + 2, plot.right - 6, plot.top + 18), "IN (grey)  OUT (cyan)  NOTE  SPLIT", 11.0, col::dim, kRightText, false);
        } else if (view == kViewWaveform) {
            c->setFrameColor(CColor(42, 48, 60, 200));
            c->drawLine(CPoint(plot.left, plot.getCenter().y), CPoint(plot.right, plot.getCenter().y));
            float pk = 0.05f;
            for (int k = 0; k < kWavePoints; ++k) pk = std::max(pk, std::fabs(u.tele(kTWave + k)));
            auto path = owned(c->createGraphicsPath());
            for (int k = 0; k < kWavePoints; ++k) {
                const CPoint q(plot.left + plot.getWidth() * k / (kWavePoints - 1), plot.getCenter().y - plot.getHeight() * 0.46 * u.tele(kTWave + k) / pk);
                if (k == 0) path->beginSubpath(q);
                else path->addLine(q);
            }
            c->setFrameColor(col::cyan);
            c->setLineWidth(2.0);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            char b2[48];
            std::snprintf(b2, sizeof b2, "SUB WAVEFORM  peak %.1f dB  (%.0f ms)", 20.0 * std::log10(pk), 1000.0 * kWavePoints / 6000.0);
            plainText(c, CRect(plot.left, plot.bottom + 3, plot.right, plot.bottom + 19), b2, 11.5, col::dim, kCenterText, false);
        } else if (view == kViewHarmonics) {
            dbGrid();
            const double w = plot.getWidth() / kHarmBars;
            for (int h = 0; h < kHarmBars; ++h) {
                const float v = u.tele(kTHarmBars + h);
                const CRect bar(plot.left + h * w + w * 0.2, dy(v), plot.left + (h + 1) * w - w * 0.2, plot.bottom);
                auto gr = owned(CGradient::create(0.0, 1.0, h == 0 ? col::amber : col::cyan, col::alpha(h == 0 ? col::amber : col::cyan, 40)));
                if (auto p = owned(c->createRoundRectGraphicsPath(bar, 3.0))) c->fillLinearGradient(p, *gr, CPoint(0, bar.top), CPoint(0, bar.bottom));
                char b2[16];
                std::snprintf(b2, sizeof b2, "H%d", h + 1);
                plainText(c, CRect(bar.left - 10, plot.bottom + 3, bar.right + 10, plot.bottom + 19), b2, 11.5, col::dim, kCenterText, false);
            }
        } else if (view == kViewFundamental) {
            const auto py = [&](double f) { return plot.bottom - plot.getHeight() * std::log(f / 25.0) / std::log(320.0 / 25.0); };
            for (const auto& [f, n] : {std::pair{27.5, "A0"}, std::pair{55.0, "A1"}, std::pair{110.0, "A2"}, std::pair{220.0, "A3"}}) {
                c->setFrameColor(CColor(42, 48, 60, 200));
                c->drawLine(CPoint(plot.left, py(f)), CPoint(plot.right, py(f)));
                plainText(c, CRect(r.left + 2, py(f) - 8, plot.left - 6, py(f) + 8), n, 11.5, col::dim, kRightText, false);
            }
            c->setFillColor(col::cyan);
            for (int k = 0; k < kPitchPoints; ++k) {
                const float f = u.tele(kTPitch + k);
                if (f < 25.0f) continue;
                const double x = plot.left + plot.getWidth() * k / (kPitchPoints - 1);
                c->drawEllipse(CRect(x - 2.5, py(f) - 2.5, x + 2.5, py(f) + 2.5), kDrawFilled);
            }
            plainText(c, CRect(plot.left, plot.bottom + 3, plot.right, plot.bottom + 19), "NOTE HISTORY (newest right)", 11.5, col::dim, kCenterText, false);
        } else {
            struct Row { const char* n; int slot; bool gain; };
            const Row rows[7] = {{"INPUT", kTInRms, false}, {"SUB BAND", kTSubLevel, false}, {"HARMONICS", kTHarm, false}, {"OUTPUT", kTOutRms, false},
                                 {"PUNCH +dB", kTPunch, true}, {"TIGHT -dB", kTTight, true}, {"DUCK -dB", kTDuck, true}};
            const double h = plot.getHeight() / 7.0;
            for (int i = 0; i < 7; ++i) {
                const CRect row(plot.left + 70, plot.top + i * h + 4, plot.right - 60, plot.top + (i + 1) * h - 4);
                plainText(c, CRect(r.left + 4, row.top, row.left - 6, row.bottom), rows[i].n, 11.5, col::label, kRightText, false);
                const float v = u.tele(rows[i].slot);
                const double f = rows[i].gain ? std::clamp(v / 24.0, 0.0, 1.0) : std::clamp((v + 60.0) / 60.0, 0.0, 1.0);
                c->setFillColor(CColor(10, 12, 16, 255));
                c->drawRect(row, kDrawFilled);
                c->setFillColor(rows[i].gain ? col::amber : col::cyan);
                c->drawRect(CRect(row.left, row.top, row.left + row.getWidth() * f, row.bottom), kDrawFilled);
                char b2[24];
                std::snprintf(b2, sizeof b2, "%.1f", static_cast<double>(v < -99.0f ? -99.0f : v));
                plainText(c, CRect(row.right + 4, row.top, r.right - 4, row.bottom), b2, 11.5, col::label, kLeftText, false);
            }
        }
    }, [](UiContext& u) {
        double k = u.plain(kView) * 1e7 + u.tele(kTFUse);
        for (int p = 0; p < kSpecPoints; p += 3) k += u.tele(kTSpecOut + p) * (p + 1) + u.tele(kTSpecIn + p);
        for (int p = 0; p < kWavePoints; p += 8) k += u.tele(kTWave + p) * (p + 3);
        for (int p = 0; p < kPitchPoints; ++p) k += u.tele(kTPitch + p) * 0.001 * (p + 1);
        for (int s = kTDuck; s <= kTOutRms; ++s) k += u.tele(s) * s;
        return k;
    });
}

// the speaker: cone moves with the sub band
void speaker(UiBuilder& b, const CPoint& ce, double R) {
    b.live(CRect(ce.x - R - 14, ce.y - R - 14, ce.x + R + 14, ce.y + R + 14), [ce, R](CDrawContext* c, const CRect&, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const double lvl = std::clamp((u.tele(kTSubLevel) + 48.0) / 48.0, 0.0, 1.0);
        // glow ring
        for (int i = 6; i >= 1; --i) {
            c->setFrameColor(col::alpha(col::cyan, static_cast<int>(10 + 26 * lvl) - i * 3));
            c->setLineWidth(2.0);
            c->drawEllipse(CRect(ce.x - R - i * 2, ce.y - R - i * 2, ce.x + R + i * 2, ce.y + R + i * 2), kDrawStroked);
        }
        auto disc = [&](double r, CColor a, CColor b2) {
            if (auto p = owned(c->createGraphicsPath())) {
                p->addEllipse(CRect(ce.x - r, ce.y - r, ce.x + r, ce.y + r));
                auto g = owned(CGradient::create(0.0, 1.0, a, b2));
                c->fillRadialGradient(p, *g, CPoint(ce.x - r * 0.3, ce.y - r * 0.4), r * 1.5);
            }
        };
        disc(R, CColor(70, 76, 88, 255), CColor(18, 20, 26, 255));               // chrome basket ring
        disc(R * 0.92, CColor(30, 32, 38, 255), CColor(6, 7, 9, 255));           // rubber surround
        const double cone = R * (0.80 + 0.04 * lvl);                              // excursion
        disc(cone, CColor(46, 48, 54, 255), CColor(10, 11, 14, 255));
        c->setFrameColor(CColor(255, 140, 0, static_cast<int>(60 + 160 * lvl)));
        c->setLineWidth(2.0);
        c->drawEllipse(CRect(ce.x - cone, ce.y - cone, ce.x + cone, ce.y + cone), kDrawStroked);
        for (int i = 1; i <= 3; ++i) {
            const double rr = cone * (0.35 + 0.18 * i);
            c->setFrameColor(CColor(255, 255, 255, 14));
            c->setLineWidth(1.0);
            c->drawEllipse(CRect(ce.x - rr, ce.y - rr, ce.x + rr, ce.y + rr), kDrawStroked);
        }
        const double cap = R * (0.30 + 0.03 * lvl);
        disc(cap, CColor(60, 62, 70, 255), CColor(12, 13, 16, 255));
        // gold crown on the dust cap
        if (auto p = owned(c->createGraphicsPath())) {
            const double w = cap * 0.9, h = cap * 0.55, x0 = ce.x - w / 2, y0 = ce.y - h / 2;
            p->beginSubpath(CPoint(x0, y0 + h));
            p->addLine(CPoint(x0, y0 + h * 0.25));
            p->addLine(CPoint(x0 + w * 0.25, y0 + h * 0.6));
            p->addLine(CPoint(x0 + w * 0.5, y0));
            p->addLine(CPoint(x0 + w * 0.75, y0 + h * 0.6));
            p->addLine(CPoint(x0 + w, y0 + h * 0.25));
            p->addLine(CPoint(x0 + w, y0 + h));
            p->closeSubpath();
            auto g = owned(CGradient::create(0.0, 1.0, CColor(255, 214, 110, 255), CColor(176, 112, 20, 255)));
            c->fillLinearGradient(p, *g, CPoint(0, y0), CPoint(0, y0 + h));
        }
    }, [](UiContext& u) { return std::round(u.tele(kTSubLevel) * 4.0); });
}

void buildUi(UiBuilder& b) {
    b.height(1330);
    const double Y1 = b.y1();
    b.title("SUB-BASS & 808 ARCHITECT", "808 DRIVE  -  PUNCH  -  NOTE TRACKING  -  KICK DUCK", "PHASE ALIGN  -  HARMONICS  -  MONO-LOCK  -  CLIP");

    // ---- row A: meters, analyser, speaker, sub profile
    MeterStyle ms;
    ms.dbMin = -60;
    ms.dbMax = 0;
    ms.segments = 30;
    const double aTop = 250, aBot = 590;
    for (int s = 0; s < 2; ++s) {
        const double x0 = s == 0 ? 120 : 1438, x1 = x0 + 120;
        b.panel(CRect(x0, aTop, x1, aBot), s == 0 ? "INPUT" : "OUTPUT", col::cyan, 16.0);
        const CRect m(x0 + 18, aTop + 52, x0 + 36, aBot - 66);
        const int l = s == 0 ? kTInL : kTOutL, r = s == 0 ? kTInR : kTOutR;
        ms.holdSlot = s == 0 ? kTInHoldL : kTOutHoldL;
        b.meter(l, m, ms);
        ms.holdSlot = s == 0 ? kTInHoldR : kTOutHoldR;
        b.meter(r, CRect(m.right + 4, m.top, m.right + 22, m.bottom), ms);
        b.label(CRect(m.left - 4, m.top - 20, m.left + 22, m.top - 4), "L", 12.0, col::dim);
        b.label(CRect(m.right, m.top - 20, m.right + 26, m.top - 4), "R", 12.0, col::dim);
        b.meterScale(CRect(m.left, m.top, m.right + 22, m.bottom), ms, {0, -6, -12, -18, -24, -30, -36, -42, -48, -54, -60}, true, 11.5);
        const int hl = s == 0 ? kTInHoldL : kTOutHoldL, hr = s == 0 ? kTInHoldR : kTOutHoldR;
        b.readout(CRect(x0 + 8, aBot - 60, x1 - 8, aBot - 36), [hl](UiContext& c) { return "L " + fmtDb(c.tele(hl)); }, 12.5);
        b.readout(CRect(x0 + 8, aBot - 32, x1 - 8, aBot - 8), [hr](UiContext& c) { return "R " + fmtDb(c.tele(hr)); }, 12.5);
    }
    b.panel(CRect(252, aTop, 800, aBot), "");
    const char* tabs[5] = {"SUB ANALYZER", "WAVEFORM", "HARMONICS", "FUNDAMENTAL", "LEVELS"};
    for (int i = 0; i < 5; ++i) {
        const double x0 = 262 + i * 106.0;
        b.select(kView, i, CRect(x0, aTop + 10, x0 + 100, aTop + 42), tabs[i], 12.5, col::cyan);
    }
    analyser(b, CRect(262, aTop + 50, 790, aBot - 44));
    b.label(CRect(270, aBot - 38, 420, aBot - 8), "FUNDAMENTAL:", 15.0, col::label, kLeftText);
    b.readout(CRect(430, aBot - 40, 620, aBot - 8), [](UiContext& c) {
        const double f = c.tele(kTF0);
        return f > 0.0 ? hzText(f) + "  " + noteName(f) : std::string("-- Hz");
    }, 16.0);
    b.readout(CRect(630, aBot - 40, 790, aBot - 8), [](UiContext& c) {
        char s[32];
        std::snprintf(s, sizeof s, "split %.0f Hz", static_cast<double>(c.tele(kTSplit)));
        return std::string(s);
    }, 13.0, col::dim, false);

    speaker(b, CPoint(905, 420), 92);

    b.panel(CRect(1010, aTop, 1426, aBot), "SUB PROFILE", col::cyan, 18.0);
    const char* heads[3] = {"PEAK:", "MONO-LOCK:", "HEADROOM:"};
    for (int i = 0; i < 3; ++i) {
        const double x0 = 1024 + i * 134.0;
        b.paint(CRect(x0, aTop + 50, x0 + 126, aTop + 128), [](CDrawContext* c, const CRect& r) { recess(c, r, 6.0); });
        b.label(CRect(x0, aTop + 56, x0 + 126, aTop + 78), heads[i], 13.0, col::label);
    }
    b.readout(CRect(1024, aTop + 84, 1150, aTop + 120), [](UiContext& c) { return fmtDb(c.tele(kTSubPeak)); }, 17.0, col::cyan, false);
    b.readout(CRect(1158, aTop + 84, 1284, aTop + 120), [](UiContext& c) {
        if (c.plain(kMonoLock) >= 0.5) return std::string("120 Hz");
        if (c.plain(kMixOn) >= 0.5 && c.plain(kMonoMaker) > 0.5) {
            char s[24];
            std::snprintf(s, sizeof s, "%.0f%% <%.0f", c.plain(kMonoMaker), c.plain(kMonoCutoff));
            return std::string(s);
        }
        return std::string("OFF");
    }, 17.0, col::amber, false);
    b.readout(CRect(1292, aTop + 84, 1418, aTop + 120), [](UiContext& c) { return fmtDb(c.tele(kTHeadroom) > 99.0f ? -999.0f : c.tele(kTHeadroom)); }, 17.0, col::cyan, false);
    lamp(b, CRect(1040, aTop + 160, 1220, aTop + 192), "SUB HARMONICS", kTLampHarm);
    lamp(b, CRect(1240, aTop + 160, 1420, aTop + 192), "MONO LOCK", kTLampMono);
    lamp(b, CRect(1040, aTop + 214, 1220, aTop + 246), "PHASE ALIGNED", kTLampPhase);
    lamp(b, CRect(1240, aTop + 214, 1420, aTop + 246), "CLEAN OUTPUT", kTLampClean);
    b.readout(CRect(1030, aTop + 270, 1410, aTop + 300), [](UiContext& c) {
        char s[64];
        std::snprintf(s, sizeof s, "sub corr %+.2f   duck %.1f dB   key %s", static_cast<double>(c.tele(kTCorr)), static_cast<double>(c.tele(kTDuck)),
                      c.tele(kTSideActive) > 0.5f ? "SIDE-CHAIN" : "SELF");
        return std::string(s);
    }, 12.0, col::dim, false);

    // ---- row B: four big knobs + character
    const double bTop = 602, bBot = 842, ky = 730, kd = 96;
    KnobStyle ks;
    KnobStyle kb;
    kb.bipolar = true;
    b.panel(CRect(120, bTop, 355, bBot), "SUB-HARMONIC DRIVE", col::amber, 15.0);
    b.knob(kDrive, 237, ky, kd, "", ks, true, "-12 dB", "+24 dB");
    b.panel(CRect(365, bTop, 600, bBot), "808 PUNCH / ATTACK", col::amber, 15.0);
    b.knob(kPunch, 482, ky, kd, "", ks, true, "0 %", "100 %");
    b.panel(CRect(610, bTop, 845, bBot), "SUB TIGHTNESS / DECAY", col::amber, 15.0);
    b.knob(kTight, 727, ky, kd, "", ks, true, "0 %", "100 %");
    b.panel(CRect(855, bTop, 1140, bBot), "OUTPUT TRIM / CLIP", col::amber, 15.0);
    b.knob(kTrim, 945, ky, kd, "", kb, true, "-12 dB", "+12 dB");
    b.select(kClip, kClipSoft, CRect(1022, bTop + 64, 1128, bTop + 104), "SOFT CLIP", 13.0, col::amber);
    b.select(kClip, kClipHard, CRect(1022, bTop + 120, 1128, bTop + 160), "HARD CLIP", 13.0, col::amber);
    b.select(kClip, kClipOff, CRect(1022, bTop + 176, 1128, bTop + 216), "NO CLIP", 13.0, col::dim);
    b.panel(CRect(1150, bTop, 1558, bBot), "CHARACTER & MONO-LOCK", col::amber, 15.0);
    {
        const double x0 = 1168, x1 = 1540, colW = (x1 - x0 - 14) / 2, rowH = 50;
        const struct { int target; const char* t; } cells[5] = {{kClean808, "CLEAN 808"}, {kSubBoom, "SUB BOOM"}, {kAnalogWeight, "ANALOG WEIGHT"},
                                                                 {kChestPunch, "CHEST PUNCH"}, {kCustom, "CUSTOM"}};
        for (int i = 0; i < 4; ++i) {
            const double cx0 = x0 + (i % 2) * (colW + 14), cy0 = bTop + 52 + (i / 2) * (rowH + 12);
            b.select(kCharacter, cells[i].target, CRect(cx0, cy0, cx0 + colW, cy0 + rowH), cells[i].t, 14.5, col::amber);
        }
        const double cy0 = bTop + 52 + 2 * (rowH + 12);
        b.toggle(kMonoLock, CRect(x0, cy0, x0 + colW, cy0 + rowH), "MONO-LOCK 120Hz", 14.5, col::cyan);
        b.select(kCharacter, kCustom, CRect(x0 + colW + 14, cy0, x1, cy0 + rowH), "CUSTOM", 14.5, col::amber);
    }

    // ---- row C: duck, phase, tracking, low-cut, mix, oversampling
    const double cTop = 854, cBot = 1150;
    KnobStyle sm;
    sm.tickCount = 7;
    // KICK / 808 DYNAMIC DUCK
    b.panel(CRect(120, cTop, 400, cBot), "      KICK / 808 DYNAMIC DUCK", col::amber, 14.0);
    b.power(kDuckOn, 140, cTop + 18, 24);
    b.knob(kDuckAmount, 190, cTop + 100, 68, "AMOUNT", ks, false, "0", "12 dB");
    b.knob(kDuckAttack, 330, cTop + 100, 68, "ATTACK", ks, false, "0.1", "30 ms");
    b.valueBox(kDuckAmount, CRect(145, cTop + 152, 235, cTop + 178), 14.0);
    b.valueBox(kDuckAttack, CRect(285, cTop + 152, 375, cTop + 178), 14.0);
    b.label(CRect(140, cTop + 186, 240, cTop + 204), "RELEASE", 12.5, col::label);
    b.label(CRect(280, cTop + 186, 380, cTop + 204), "DETECT FREQ", 12.5, col::label);
    b.valueBox(kDuckRelease, CRect(145, cTop + 206, 235, cTop + 234), 14.0, col::amber);
    b.valueBox(kDuckFreq, CRect(285, cTop + 206, 375, cTop + 234), 14.0, col::amber);
    b.readout(CRect(130, cTop + 244, 390, cTop + 286), [](UiContext& c) {
        return c.tele(kTSideActive) > 0.5f ? std::string("KEY: SIDE-CHAIN (kick)") : std::string("KEY: SELF (no side-chain)");
    }, 12.0, col::dim, false);

    // SUB PHASE ALIGN
    b.panel(CRect(410, cTop, 650, cBot), "      SUB PHASE ALIGN", col::amber, 14.0);
    b.power(kPhaseOn, 430, cTop + 18, 24);
    b.toggle(kInvert, CRect(424, cTop + 58, 520, cTop + 94), "INVERT", 13.0, col::amber);
    b.toggle(kLinkLR, CRect(424, cTop + 110, 520, cTop + 146), "LINK L+R", 13.0, col::cyan);
    b.knob(kPhaseAngle, 585, cTop + 100, 70, "PHASE ANGLE", ks, false, "0", "180");
    b.valueBox(kPhaseAngle, CRect(540, cTop + 152, 630, cTop + 178), 14.0);
    b.readout(CRect(440, cTop + 196, 620, cTop + 232), [](UiContext& c) {
        char s[24];
        std::snprintf(s, sizeof s, "%+.2f", static_cast<double>(c.tele(kTCorr)));
        return std::string(s);
    }, 16.0);
    b.label(CRect(430, cTop + 236, 630, cTop + 256), "CORRELATION (sub L/R)", 12.0, col::label);

    // FUNDAMENTAL TRACKING
    b.panel(CRect(660, cTop, 980, cBot), "      FUNDAMENTAL TRACKING", col::amber, 14.0);
    b.power(kTrackOn, 680, cTop + 18, 24);
    b.select(kTrackMode, kAuto, CRect(676, cTop + 50, 760, cTop + 80), "AUTO", 13.0, col::cyan);
    b.select(kTrackMode, kManual, CRect(768, cTop + 50, 862, cTop + 80), "MANUAL", 13.0, col::amber);
    b.label(CRect(676, cTop + 88, 870, cTop + 106), "DETECTED NOTE", 12.5, col::label);
    b.add(new NoteBox(CRect(676, cTop + 108, 870, cTop + 142), b.ctx));
    b.live(CRect(676, cTop + 150, 870, cTop + 280), [](CDrawContext* c, const CRect& r, UiContext& u) {
        recess(c, r, 5.0);
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect p = CRect(r).inset(6, 8);
        c->setFrameColor(CColor(42, 48, 60, 160));
        for (int i = 1; i < 4; ++i) c->drawLine(CPoint(p.left, p.top + p.getHeight() * i / 4), CPoint(p.right, p.top + p.getHeight() * i / 4));
        c->setFillColor(col::cyan);
        for (int k = 0; k < kPitchPoints; ++k) {
            const float f = u.tele(kTPitch + k);
            if (f < 25.0f) continue;
            const double x = p.left + p.getWidth() * k / (kPitchPoints - 1);
            const double y = p.bottom - p.getHeight() * std::log(f / 25.0) / std::log(320.0 / 25.0);
            c->drawRect(CRect(x - 1.5, y - 1.5, x + 1.5, y + 1.5), kDrawFilled);
        }
    }, [](UiContext& u) {
        double k = 0;
        for (int p = 0; p < kPitchPoints; ++p) k += u.tele(kTPitch + p) * (p + 1);
        return k;
    });
    b.knob(kSensitivity, 926, cTop + 120, 60, "SENSITIVITY", sm, false, "0", "100");
    b.valueBox(kSensitivity, CRect(892, cTop + 166, 962, cTop + 192), 14.0);

    // LOW-CUT CLEANUP
    b.panel(CRect(990, cTop, 1240, cBot), "      LOW-CUT CLEANUP", col::amber, 14.0);
    b.power(kLowCutOn, 1010, cTop + 18, 24);
    b.knob(kLowCut, 1058, cTop + 120, 84, "LOW-CUT FREQ", ks, false, "20 Hz", "500 Hz");
    b.valueBox(kLowCut, CRect(1013, cTop + 186, 1103, cTop + 214), 14.0);
    b.label(CRect(1140, cTop + 44, 1236, cTop + 60), "2ND ORDER", 12.0, col::label);
    b.label(CRect(1140, cTop + 58, 1236, cTop + 74), "HARMONICS", 12.0, col::label);
    b.knob(kHarm2, 1188, cTop + 100, 46, "", sm, false, "0", "100");
    b.valueBox(kHarm2, CRect(1153, cTop + 132, 1223, cTop + 156), 13.0);
    b.label(CRect(1140, cTop + 166, 1236, cTop + 182), "HARMONICS", 12.0, col::label);
    b.label(CRect(1140, cTop + 180, 1236, cTop + 196), "WEIGHT", 12.0, col::label);
    b.knob(kHarmWeight, 1188, cTop + 222, 46, "", sm, false, "0", "100");
    b.valueBox(kHarmWeight, CRect(1153, cTop + 254, 1223, cTop + 278), 13.0);

    // DRY / WET MIX
    b.panel(CRect(1250, cTop, 1426, cBot), "      DRY / WET MIX", col::amber, 14.0);
    b.power(kMixOn, 1270, cTop + 18, 24);
    b.knob(kMix, 1300, cTop + 110, 62, "DRY / WET", ks, false, "0", "100");
    b.valueBox(kMix, CRect(1265, cTop + 152, 1335, cTop + 178), 13.0);
    b.knob(kMonoMaker, 1378, cTop + 92, 42, "MONO-MAKER", sm, false, "", "");
    b.valueBox(kMonoMaker, CRect(1352, cTop + 120, 1418, cTop + 144), 12.5);
    b.knob(kMonoCutoff, 1378, cTop + 212, 42, "CUTOFF", sm, false, "", "");
    b.valueBox(kMonoCutoff, CRect(1352, cTop + 240, 1418, cTop + 264), 12.5);
    b.label(CRect(1258, cTop + 196, 1346, cTop + 214), "mono-maker:", 11.0, col::dim);
    b.label(CRect(1258, cTop + 212, 1346, cTop + 230), "bass below", 11.0, col::dim);
    b.label(CRect(1258, cTop + 228, 1346, cTop + 246), "cutoff = mono", 11.0, col::dim);

    // OVERSAMPLING & PROCESS QUALITY
    b.panel(CRect(1436, cTop, 1558, cBot), "", col::cyan, 13.0);
    b.label(CRect(1440, cTop + 8, 1554, cTop + 26), "OVERSAMPLING", 12.0, col::cyan);
    b.label(CRect(1440, cTop + 24, 1554, cTop + 42), "& QUALITY", 12.0, col::cyan);
    b.selector(kOversampling, CRect(1446, cTop + 50, 1548, cTop + 136), 2, 6.0, 13.0, col::cyan);
    b.label(CRect(1440, cTop + 144, 1554, cTop + 162), "PROCESS QUALITY", 11.0, col::label);
    b.selector(kQuality, CRect(1446, cTop + 168, 1548, cTop + 282), 2, 6.0, 11.0, col::amber);

    // ---- bottom: the studio bar
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
}

} // namespace
} // namespace hem::sub808

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Sub-Bass 808 Architect";
        i.category = "Fx|Distortion|Dynamics";
        const uint32_t p[4] = {0x48454D52, 0x38303841, 0x5B2C11E0, 0x00000001}, c[4] = {0x48454D52, 0x38303841, 0x5B2C11E0, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::sub808::params();
        i.presets = hem::sub808::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::sub808::Sub808Engine>(); };
        i.buildUi = &hem::sub808::buildUi;
        using namespace hem::sub808;
        // switch every section on and give the dependent controls something to act on
        i.testSetup = {{kDuckOn, 1.0}, {kDuckAmount, 6.0}, {kPhaseOn, 1.0}, {kPhaseAngle, 90.0}, {kHarm2, 50.0}, {kMix, 70.0}, {kMonoMaker, 50.0},
                       {kDrive, 6.0}, {kLowCut, 40.0}, {kTrim, 9.0}}; // +9 dB trim: the clip modes have peaks to work on
        // proven by the engine tests instead (sub808_tracking_*): which note the tracker reports depends on the test
        // signal having a stable pitch; TRACKING MODE / SENSITIVITY / MANUAL NOTE only move the sub split and the phase
        // rotation point, which on the generic test's noise signal sits under this test's -60 dB "audible" line
        i.testSkip = {kTrackMode, kSensitivity, kManualNote};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Sub-Bass 808 Architect", 0x48454D52, 0x38303841, 0x5B2C11E0, 0x00000001, 0x48454D52, 0x38303841, 0x5B2C11E0,
                 0x00000002, "Fx|Distortion|Dynamics")
