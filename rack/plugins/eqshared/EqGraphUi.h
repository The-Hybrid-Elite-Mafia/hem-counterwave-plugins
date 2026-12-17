// HEM Elite Rack - the EQ curve screen shared by the batch-3 equalisers (VSTGUI side only): log-frequency grid,
// live spectrum from telemetry, the EQ curve (and an optional second, live "what the dynamics are doing" curve) and
// draggable band nodes (drag = FREQ + GAIN, wheel = Q, double-click = GAIN back to 0).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackUi.h"
#include "dsp/Analyzer.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace hem::eqs::ui {
using namespace VSTGUI;
using namespace hem::rack;

struct GraphNode {
    double f = 1000.0, db = 0.0;
    CColor col = col::cyan;
    int fParam = -1, gParam = -1, qParam = -1;
    std::string label;
    bool on = true;
    int selParam = -1;      // optional: clicking the node also sets this list parameter to selValue (band select)
    double selValue = 0.0;
};

struct GraphConfig {
    double dbTop = 18.0, dbBottom = -18.0;
    std::vector<double> marks{18, 12, 6, 0, -6, -12, -18};
    std::string title;
    int spectrum = -1;                                                // telemetry base of Analyzer::kPoints dB values
    std::function<double(UiContext&, double)> curve;                  // static curve, dB at f
    std::function<double(UiContext&, double)> live;                   // optional live curve (dynamics), dB at f
    std::function<std::vector<GraphNode>(UiContext&)> nodes;
    std::function<double(UiContext&)> key;                            // changes whenever the picture would
    std::function<int(UiContext&)> spectrumStyle;                     // optional: 0 = filled (default), 1 = bars
    std::function<bool(UiContext&)> spectrumOn, curveOn;              // optional visibility switches (default: shown)
};

class EqGraph : public RackView {
public:
    EqGraph(const CRect& r, UiContext& c, GraphConfig cfg) : RackView(r, c), cfg_(std::move(cfg)) {}

    CRect plot() const { CRect r = getViewSize(); return CRect(r.left + 46, r.top + (cfg_.title.empty() ? 14 : 34), r.right - 16, r.bottom - 30); }
    double xOf(double f) const { const CRect p = plot(); return p.left + std::clamp(std::log(f / 20.0) / std::log(1000.0), 0.0, 1.0) * p.getWidth(); }
    double fOf(double x) const { const CRect p = plot(); return 20.0 * std::pow(1000.0, std::clamp((x - p.left) / p.getWidth(), 0.0, 1.0)); }
    double yOf(double db) const {
        const CRect p = plot();
        return p.top + (cfg_.dbTop - std::clamp(db, cfg_.dbBottom, cfg_.dbTop)) / (cfg_.dbTop - cfg_.dbBottom) * p.getHeight();
    }
    double dbOf(double y) const { const CRect p = plot(); return cfg_.dbTop - (y - p.top) / p.getHeight() * (cfg_.dbTop - cfg_.dbBottom); }

    bool tick() override {
        double k = cfg_.key ? cfg_.key(ctx_) : 0.0;
        if (cfg_.spectrum >= 0) k += ctx_.tele(cfg_.spectrum + 30) + ctx_.tele(cfg_.spectrum + 80) + ctx_.tele(cfg_.spectrum + 130);
        if (k == key_) return false;
        key_ = k;
        return true;
    }

    void curvePath(CDrawContext* c, const std::function<double(UiContext&, double)>& fn, const CColor& line, double width, bool fill) {
        const CRect p = plot();
        auto path = owned(c->createGraphicsPath());
        auto area = owned(c->createGraphicsPath());
        if (!path || !area) return;
        area->beginSubpath(CPoint(p.left, yOf(0.0)));
        for (int i = 0; i <= 300; ++i) {
            const double x = p.left + p.getWidth() * i / 300.0;
            const CPoint pt(x, yOf(fn(ctx_, fOf(x))));
            if (i == 0) path->beginSubpath(pt);
            else path->addLine(pt);
            area->addLine(pt);
        }
        area->addLine(CPoint(p.right, yOf(0.0)));
        area->closeSubpath();
        if (fill) {
            c->setFillColor(col::alpha(line, 30));
            c->drawGraphicsPath(area, CDrawContext::kPathFilled);
            c->setFrameColor(col::alpha(line, 60));
            c->setLineWidth(width * 3.0);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        }
        c->setFrameColor(line);
        c->setLineWidth(width);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }

    void draw(CDrawContext* c) override {
        const CRect r = getViewSize(), p = plot();
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        if (!cfg_.title.empty()) glowText(c, CRect(r.left, r.top + 6, r.right, r.top + 30), cfg_.title, 16.0, col::cyan);
        c->setLineWidth(1.0);
        for (double f : {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
            const double x = xOf(f);
            c->setFrameColor(CColor(40, 70, 90, 120));
            c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
            char b[16];
            if (f >= 1000.0) std::snprintf(b, sizeof b, "%gk", f / 1000.0);
            else std::snprintf(b, sizeof b, "%g", f);
            plainText(c, CRect(x - 30, p.bottom + 5, x + 30, p.bottom + 25), b, 13.0, col::label, kCenterText, false);
        }
        for (double db : cfg_.marks) {
            const double y = yOf(db);
            c->setFrameColor(db == 0.0 ? CColor(0, 200, 230, 90) : CColor(40, 70, 90, 120));
            c->drawLine(CPoint(p.left, y), CPoint(p.right, y));
            char b[16];
            std::snprintf(b, sizeof b, db > 0 ? "+%.0f" : "%.0f", db);
            plainText(c, CRect(r.left + 2, y - 9, p.left - 6, y + 9), b, 13.0, col::label, kRightText, false);
        }
        c->setClipRect(p);
        const bool specOn = cfg_.spectrum >= 0 && (!cfg_.spectrumOn || cfg_.spectrumOn(ctx_));
        if (specOn && cfg_.spectrumStyle && cfg_.spectrumStyle(ctx_) == 1) {
            const double w = std::max(1.0, p.getWidth() / dsp::Analyzer::kPoints - 1.0);
            c->setFillColor(CColor(0, 240, 255, 90));
            for (int i = 0; i < dsp::Analyzer::kPoints; ++i) {
                const double t = std::clamp((ctx_.tele(cfg_.spectrum + i) + 90.0) / 90.0, 0.0, 1.0);
                const double x = xOf(dsp::Analyzer::freqOf(i));
                c->drawRect(CRect(x - w / 2, p.bottom - t * p.getHeight(), x + w / 2, p.bottom), kDrawFilled);
            }
        } else if (specOn) {
            auto path = owned(c->createGraphicsPath());
            if (path) {
                path->beginSubpath(CPoint(p.left, p.bottom));
                for (int i = 0; i < dsp::Analyzer::kPoints; ++i) {
                    const double t = std::clamp((ctx_.tele(cfg_.spectrum + i) + 90.0) / 90.0, 0.0, 1.0);
                    path->addLine(CPoint(xOf(dsp::Analyzer::freqOf(i)), p.bottom - t * p.getHeight()));
                }
                path->addLine(CPoint(p.right, p.bottom));
                path->closeSubpath();
                c->setFillColor(CColor(0, 240, 255, 34));
                c->drawGraphicsPath(path, CDrawContext::kPathFilled);
                c->setFrameColor(CColor(0, 240, 255, 120));
                c->setLineWidth(1.0);
                c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            }
        }
        if (cfg_.curve && (!cfg_.curveOn || cfg_.curveOn(ctx_))) curvePath(c, cfg_.curve, col::cyan, 2.2, true);
        if (cfg_.live && cfg_.live(ctx_, 1000.0) > -500.0) curvePath(c, cfg_.live, col::amber, 1.8, false);
        c->resetClipRect();
        if (cfg_.nodes) {
            const auto ns = cfg_.nodes(ctx_);
            for (std::size_t k = 0; k < ns.size(); ++k) {
                const auto& n = ns[k];
                const CPoint ce(xOf(n.f), yOf(n.db));
                const CRect d(ce.x - 11, ce.y - 11, ce.x + 11, ce.y + 11);
                const CColor cc = n.on ? n.col : CColor(90, 96, 108, 255);
                c->setFillColor(col::alpha(cc, static_cast<int>(k) == drag_ ? 110 : 55));
                c->drawEllipse(CRect(d).extend(5, 5), kDrawFilled);
                c->setFillColor(cc);
                c->drawEllipse(d, kDrawFilled);
                c->setFrameColor(CColor(255, 255, 255, 200));
                c->setLineWidth(1.5);
                c->drawEllipse(d, kDrawStroked);
                if (!n.label.empty()) plainText(c, d, n.label, 13.0, CColor(10, 10, 14, 255));
            }
        }
        setDirty(false);
    }

    int hit(const CPoint& m) const {
        if (!cfg_.nodes) return -1;
        const auto ns = cfg_.nodes(ctx_);
        int best = -1;
        double bd = 24.0 * 24.0;
        for (std::size_t k = 0; k < ns.size(); ++k) {
            const double dx = m.x - xOf(ns[k].f), dy = m.y - yOf(ns[k].db);
            if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = static_cast<int>(k); }
        }
        return best;
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        const int k = hit(e.mousePosition);
        if (k < 0) return;
        const auto n = cfg_.nodes(ctx_)[static_cast<std::size_t>(k)];
        e.consumed = true;
        if (n.selParam >= 0 && std::lround(ctx_.plain(n.selParam)) != std::lround(n.selValue)) ctx_.setPlain(n.selParam, n.selValue);
        if (e.clickCount == 2) {
            if (n.gParam >= 0) ctx_.setPlain(n.gParam, 0.0);
            return;
        }
        drag_ = k;
        fP_ = n.fParam;
        gP_ = n.gParam;
        if (fP_ >= 0) ctx_.beginEdit(fP_);
        if (gP_ >= 0) ctx_.beginEdit(gP_);
        invalid();
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (drag_ < 0) return;
        if (fP_ >= 0) {
            const Param& pf = ctx_.info().params[static_cast<std::size_t>(fP_)];
            ctx_.performEdit(fP_, pf.toNorm(std::clamp(fOf(e.mousePosition.x), pf.min, pf.max)));
        }
        if (gP_ >= 0) {
            const Param& pg = ctx_.info().params[static_cast<std::size_t>(gP_)];
            ctx_.performEdit(gP_, pg.toNorm(std::clamp(dbOf(e.mousePosition.y), pg.min, pg.max)));
        }
        invalid();
        e.consumed = true;
    }
    void endDrag() {
        if (drag_ < 0) return;
        if (fP_ >= 0) ctx_.endEdit(fP_);
        if (gP_ >= 0) ctx_.endEdit(gP_);
        drag_ = fP_ = gP_ = -1;
        invalid();
    }
    void onMouseUpEvent(MouseUpEvent& e) override { endDrag(); e.consumed = true; }
    void onMouseCancelEvent(MouseCancelEvent& e) override { endDrag(); e.consumed = true; }
    void onMouseWheelEvent(MouseWheelEvent& e) override {
        const int k = hit(e.mousePosition);
        if (k < 0) return;
        const int qp = cfg_.nodes(ctx_)[static_cast<std::size_t>(k)].qParam;
        if (qp < 0) return;
        ctx_.set(qp, std::clamp(ctx_.norm(qp) + (e.deltaY > 0 ? 0.02 : -0.02), 0.0, 1.0));
        e.consumed = true;
    }

private:
    GraphConfig cfg_;
    double key_ = -1.0;
    int drag_ = -1, fP_ = -1, gP_ = -1;
};

inline std::string fmtDb(float db) {
    if (db < -99.0f) return "-inf";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

// a hash of every parameter: the curve redraws whenever any setting moves
inline double paramKey(UiContext& u) {
    double k = 0.0;
    const int n = static_cast<int>(u.info().params.size());
    for (int i = 0; i < n; ++i) k = k * 1.000003 + u.norm(i) * (i + 1);
    return k;
}

// separate A and B buttons (the studio bar's A/B compare, one button per side)
inline void abButtons(UiBuilder& b, const CRect& ra, const CRect& rb, double size = 15.0) {
    UiContext* c = &b.ctx;
    auto* a = new Button(ra, b.ctx, Button::Mode::Local, -1, 0, "A", size, col::amber);
    a->onPress = [c] { if (c->abSide != 0) c->abToggle(); };
    a->litWhen = [c] { return c->abSide == 0; };
    auto* bb = new Button(rb, b.ctx, Button::Mode::Local, -1, 0, "B", size, col::amber);
    bb->onPress = [c] { if (c->abSide != 1) c->abToggle(); };
    bb->litWhen = [c] { return c->abSide == 1; };
    b.add(a);
    b.add(bb);
}

// COPY / PASTE: the whole setting to and from a clipboard shared by every open copy of the plugin
inline std::string& clipboard() { static std::string s; return s; }
inline void copyPaste(UiBuilder& b, const CRect& rc, const CRect& rp, double size = 14.0) {
    UiContext* c = &b.ctx;
    auto* cp = new Button(rc, b.ctx, Button::Mode::Local, -1, 0, "COPY", size, col::cyan);
    cp->onPress = [c] { clipboard() = c->presetText(); };
    auto* ps = new Button(rp, b.ctx, Button::Mode::Local, -1, 0, "PASTE", size, col::cyan);
    ps->onPress = [c] { if (!clipboard().empty()) c->applyPresetText(clipboard()); };
    ps->litWhen = [] { return !clipboard().empty(); };
    b.add(cp);
    b.add(ps);
}
inline void resetButton(UiBuilder& b, const CRect& r, double size = 14.0) {
    UiContext* c = &b.ctx;
    auto* rs = new Button(r, b.ctx, Button::Mode::Local, -1, 0, "RESET", size, col::amber);
    rs->onPress = [c] { c->resetAll(); };
    b.add(rs);
}

} // namespace hem::eqs::ui
