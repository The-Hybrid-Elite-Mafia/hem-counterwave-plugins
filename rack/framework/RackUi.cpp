// HEM Elite Rack - faceplate toolkit (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackUi.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgradient.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <sstream>

using namespace VSTGUI;

namespace hem::rack {

SharedPointer<CFontDesc> rackFont(double size, bool bold) {
#if defined(_WIN32)
    const char* family = "Arial";
#else
    const char* family = "Liberation Sans";
#endif
    return makeOwned<CFontDesc>(family, size, bold ? kBoldFace : kNormalFace);
}

void plainText(CDrawContext* ctx, const CRect& r, const std::string& text, double size, const CColor& c, CHoriTxtAlign align, bool bold) {
    ctx->setFont(rackFont(size, bold));
    ctx->setFontColor(c);
    ctx->drawString(text.c_str(), r, align, true);
}

void glowText(CDrawContext* ctx, const CRect& r, const std::string& text, double size, const CColor& c, CHoriTxtAlign align, bool bold) {
    ctx->setFont(rackFont(size, bold));
    ctx->setFontColor(col::alpha(c, 45));
    for (const CPoint d : {CPoint(-1.5, 0), CPoint(1.5, 0), CPoint(0, -1.5), CPoint(0, 1.5)}) {
        CRect g = r;
        g.offset(d.x, d.y);
        ctx->drawString(text.c_str(), g, align, true);
    }
    ctx->setFontColor(c);
    ctx->drawString(text.c_str(), r, align, true);
}

void recess(CDrawContext* ctx, const CRect& r, double radius, bool lit, const CColor& litCol) {
    ctx->setDrawMode(kAntiAliasing | kNonIntegralMode);
    if (auto path = owned(ctx->createRoundRectGraphicsPath(r, radius))) {
        auto g = owned(CGradient::create(0.0, 1.0, CColor(7, 9, 12, 255), CColor(14, 17, 22, 255)));
        ctx->fillLinearGradient(path, *g, r.getTopLeft(), r.getBottomLeft());
        ctx->setLineWidth(lit ? 2.0 : 1.2);
        ctx->setFrameColor(lit ? litCol : CColor(52, 60, 74, 255));
        ctx->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }
}

namespace {
constexpr double kSweep = 135.0;
CPoint polar(const CPoint& c, double r, double degFromTop) {
    const double a = (degFromTop - 90.0) * std::numbers::pi / 180.0;
    return CPoint(c.x + r * std::cos(a), c.y + r * std::sin(a));
}
void arc(CDrawContext* ctx, const CPoint& c, double r, double d0, double d1, double w, const CColor& k) {
    if (d1 - d0 < 0.2) return;
    CDrawContext::LineList lines;
    const int steps = std::max(2, static_cast<int>((d1 - d0) / 2.5));
    CPoint prev = polar(c, r, d0);
    for (int i = 1; i <= steps; ++i) {
        const CPoint p = polar(c, r, d0 + (d1 - d0) * i / steps);
        lines.emplace_back(prev, p);
        prev = p;
    }
    ctx->setLineStyle(CLineStyle(CLineStyle::kLineCapRound));
    ctx->setLineWidth(w);
    ctx->setFrameColor(k);
    ctx->drawLines(lines);
}
} // namespace

// ------------------------------------------------------------------------------------------------ UiContext
void UiContext::applyPreset(int i) {
    const auto& inf = info();
    if (i < 0 || i >= static_cast<int>(inf.presets.size())) return;
    const Preset& pr = inf.presets[static_cast<std::size_t>(i)];
    recordUndo();
    applying_ = true;
    if (pr.name == "Custom") {
        for (std::size_t p = 0; p < snapshot_.size() && p < inf.params.size(); ++p) set(static_cast<int>(p), snapshot_[p]);
    } else {
        if (lastPreset < 0 || snapshot_.empty()) { // remember the user's own settings before the first preset
            snapshot_.resize(inf.params.size());
            for (std::size_t p = 0; p < inf.params.size(); ++p) snapshot_[p] = norm(static_cast<int>(p));
        }
        for (std::size_t p = 0; p < inf.params.size(); ++p) {
            if (inf.params[p].hidden || inf.params[p].display) continue;
            double v = inf.params[p].def;
            for (const auto& [idx, val] : pr.values)
                if (idx == static_cast<int>(p)) v = val;
            set(static_cast<int>(p), inf.params[p].toNorm(v));
        }
    }
    applying_ = false;
    lastPreset = i;
}

std::vector<double> UiContext::current() const {
    std::vector<double> v(info().params.size());
    for (std::size_t p = 0; p < v.size(); ++p) v[p] = norm(static_cast<int>(p));
    return v;
}

void UiContext::restore(const std::vector<double>& v) {
    const auto& inf = info();
    restoring_ = true;
    const bool was = applying_;
    applying_ = true;
    for (std::size_t p = 0; p < v.size() && p < inf.params.size(); ++p)
        if (!inf.params[p].hidden && v[p] != norm(static_cast<int>(p))) set(static_cast<int>(p), v[p]);
    applying_ = was;
    restoring_ = false;
}

void UiContext::recordUndo() {
    if (restoring_ || applying_ || inHook_) return; // a linked follow-up belongs to the user's own undo step
    auto v = current();
    if (!undo_.empty() && undo_.back() == v) return;
    undo_.push_back(std::move(v));
    if (undo_.size() > 100) undo_.erase(undo_.begin());
    redo_.clear();
}

void UiContext::undo() {
    if (undo_.empty()) return;
    redo_.push_back(current());
    const auto v = undo_.back();
    undo_.pop_back();
    restore(v);
    lastPreset = -1;
}

void UiContext::redo() {
    if (redo_.empty()) return;
    undo_.push_back(current());
    const auto v = redo_.back();
    redo_.pop_back();
    restore(v);
    lastPreset = -1;
}

void UiContext::resetAll() {
    recordUndo();
    const auto& inf = info();
    for (std::size_t p = 0; p < inf.params.size(); ++p) {
        if (inf.params[p].hidden) continue;
        set(static_cast<int>(p), inf.params[p].defNorm());
    }
    lastPreset = 0 < static_cast<int>(inf.presets.size()) && inf.presets[0].values.empty() ? 0 : -1;
}

void UiContext::abToggle() {
    recordUndo();
    const auto& inf = info();
    auto& cur = ab_[abSide];
    cur.resize(inf.params.size());
    for (std::size_t p = 0; p < inf.params.size(); ++p) cur[p] = norm(static_cast<int>(p));
    abSide ^= 1;
    auto& next = ab_[abSide];
    if (next.empty()) {
        next = cur; // B starts as a copy of A
        return;
    }
    const int keep = lastPreset;
    applying_ = true;
    for (std::size_t p = 0; p < next.size() && p < inf.params.size(); ++p)
        if (!inf.params[p].hidden && next[p] != norm(static_cast<int>(p))) set(static_cast<int>(p), next[p]);
    applying_ = false;
    lastPreset = keep;
}

std::string UiContext::presetText() const {
    const auto& inf = info();
    std::ostringstream o;
    o << "HEMPRESET 1\n" << inf.name << "\n";
    char b[64];
    for (std::size_t p = 0; p < inf.params.size(); ++p) {
        if (inf.params[p].hidden) continue;
        std::snprintf(b, sizeof b, "%.10g", plain(static_cast<int>(p)));
        o << p << '\t' << b << '\t' << inf.params[p].name << "\n";
    }
    return o.str();
}

bool UiContext::applyPresetText(const std::string& text) {
    const auto& inf = info();
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("HEMPRESET", 0) != 0) return false;
    if (!std::getline(in, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != inf.name) return false; // a preset from another plugin
    recordUndo();
    const bool was = applying_;
    applying_ = true;
    while (std::getline(in, line)) {
        const auto t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        const int idx = std::atoi(line.substr(0, t1).c_str());
        const double v = std::strtod(line.c_str() + t1 + 1, nullptr);
        if (idx < 0 || idx >= static_cast<int>(inf.params.size()) || inf.params[static_cast<std::size_t>(idx)].hidden) continue;
        setPlain(idx, v);
    }
    applying_ = was;
    lastPreset = -1;
    return true;
}

// ------------------------------------------------------------------------------------------------ Knob
Knob::Knob(const CRect& r, UiContext& ctx, int param, CBitmap* body, KnobStyle st) : RackView(r, ctx), p_(param), body_(body), st_(st) {}

bool Knob::tick() { return ctx_.norm(p_) != shown_; }

void Knob::draw(CDrawContext* c) {
    const CRect r = getViewSize();
    const double v = ctx_.norm(p_);
    shown_ = v;
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    const CPoint ce = r.getCenter();
    const double R = r.getWidth() / 2.0;
    const double deg = -kSweep + 2.0 * kSweep * v;
    // scale ticks on the plate around the knob and the lit value arc between ticks and the skirt
    const auto scale = [&] {
        if (st_.ticks) {
            for (int i = 0; i < st_.tickCount; ++i) {
                const double d = -kSweep + 2.0 * kSweep * i / (st_.tickCount - 1);
                c->setLineWidth(i == 0 || i == st_.tickCount - 1 || (st_.bipolar && i == st_.tickCount / 2) ? 2.2 : 1.4);
                c->setFrameColor(CColor(150, 158, 170, 200));
                c->drawLine(polar(ce, R * 0.93, d), polar(ce, R * 1.0, d));
            }
        }
        const double from = st_.origin >= 0.0 ? -kSweep + 2.0 * kSweep * std::clamp(st_.origin, 0.0, 1.0) : st_.bipolar ? 0.0 : -kSweep;
        const double a0 = std::min(from, deg), a1 = std::max(from, deg);
        arc(c, ce, R * 0.86, -kSweep, kSweep, 3.0, CColor(0, 0, 0, 150));
        arc(c, ce, R * 0.86, a0, a1, 7.0, col::alpha(st_.arc, 50));
        arc(c, ce, R * 0.86, a0, a1, 3.0, st_.arc);
    };
    // Blender-rendered knob (tools/rack/render_parts.py): still body + a 128-frame pointer filmstrip from -135 to
    // +135 degrees under the same studio light, 16 frames a row; the knob's radius is 0.4 of a frame. Drawn first so
    // its soft contact shadow sits under the scale and the lit arc.
    const bool amber = st_.arc.red > 200 && st_.arc.green < 200;
    CBitmap* kb = ctx_.skinPart(amber ? "knob_amber_body" : "knob_cyan_body");
    CBitmap* fs = ctx_.skinPart(amber ? "knob_amber_ptr" : "knob_cyan_ptr");
    if (kb && fs) {
        constexpr int kFrames = 128, kCols = 16;
        const double fw = fs->getWidth() / kCols;
        const int i = std::clamp(static_cast<int>(std::lround(v * (kFrames - 1))), 0, kFrames - 1);
        const CRect src((i % kCols) * fw, (i / kCols) * fw, (i % kCols + 1) * fw, (i / kCols + 1) * fw);
        const double s = R * 0.80 / 0.4;
        const CRect dst(ce.x - s / 2, ce.y - s / 2, ce.x + s / 2, ce.y + s / 2);
        skin::draw(c, kb, dst);           // the still body (a solid of revolution: turning it changes nothing)
        skin::drawPart(c, fs, src, dst);  // the pointer, rendered at this angle
        scale();
        setDirty(false);
        return;
    }
    scale();
    // body
    if (body_) {
        const double s = R * 1.62;
        const CRect br(ce.x - s / 2, ce.y - s / 2 + R * 0.02, ce.x + s / 2, ce.y + s / 2 + R * 0.02);
        const double k = br.getWidth() / body_->getWidth();
        CGraphicsTransform t = CGraphicsTransform().scale(k, k).translate(br.left, br.top);
        CDrawContext::Transform tr(*c, t);
        body_->draw(c, CRect(0, 0, body_->getWidth(), body_->getHeight()));
    }
    // gold pointer on the cap
    const CPoint p0 = polar(ce, R * 0.12, deg), p1 = polar(ce, R * 0.50, deg);
    c->setLineStyle(CLineStyle(CLineStyle::kLineCapRound));
    c->setFrameColor(col::alpha(col::gold, 70));
    c->setLineWidth(std::max(3.0, R * 0.16));
    c->drawLine(p0, p1);
    c->setFrameColor(col::gold);
    c->setLineWidth(std::max(1.8, R * 0.075));
    c->drawLine(p0, p1);
    setDirty(false);
}

void Knob::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    if (e.clickCount == 2) {
        ctx_.set(p_, ctx_.info().params[static_cast<std::size_t>(p_)].defNorm());
        invalid();
        e.consumed = true;
        return;
    }
    drag_ = true;
    y0_ = e.mousePosition.y;
    v0_ = ctx_.norm(p_);
    ctx_.beginEdit(p_);
    e.consumed = true;
}

void Knob::onMouseMoveEvent(MouseMoveEvent& e) {
    if (!drag_) return;
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    const double range = e.modifiers.has(ModifierKey::Shift) ? 1200.0 : 260.0;
    double v = std::clamp(v0_ + (y0_ - e.mousePosition.y) / range, 0.0, 1.0);
    if (pr.steps() > 0) v = std::round(v * pr.steps()) / pr.steps();
    if (v != ctx_.norm(p_)) {
        ctx_.performEdit(p_, v);
        invalid();
    }
    e.consumed = true;
}

void Knob::onMouseUpEvent(MouseUpEvent& e) {
    if (drag_) ctx_.endEdit(p_);
    drag_ = false;
    e.consumed = true;
}

void Knob::onMouseCancelEvent(MouseCancelEvent& e) {
    if (drag_) ctx_.endEdit(p_);
    drag_ = false;
    e.consumed = true;
}

void Knob::onMouseWheelEvent(MouseWheelEvent& e) {
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    const double stepN = pr.steps() > 0 ? 1.0 / pr.steps() : (e.modifiers.has(ModifierKey::Shift) ? 0.002 : 0.01);
    const double d = e.deltaY > 0 ? stepN : (e.deltaY < 0 ? -stepN : 0.0);
    if (d != 0.0) {
        ctx_.set(p_, std::clamp(ctx_.norm(p_) + d, 0.0, 1.0));
        invalid();
    }
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ ValueBox
ValueBox::ValueBox(const CRect& r, UiContext& ctx, int param, double fontSize, CColor c) : RackView(r, ctx), p_(param), size_(fontSize), col_(c) {}
bool ValueBox::tick() { return ctx_.text(p_) != shown_; }
void ValueBox::draw(CDrawContext* c) {
    shown_ = ctx_.text(p_);
    recess(c, getViewSize(), 5.0);
    glowText(c, getViewSize(), shown_, size_, col_);
    setDirty(false);
}
void ValueBox::onMouseWheelEvent(MouseWheelEvent& e) {
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    const double stepN = pr.steps() > 0 ? 1.0 / pr.steps() : 0.005;
    if (e.deltaY != 0) ctx_.set(p_, std::clamp(ctx_.norm(p_) + (e.deltaY > 0 ? stepN : -stepN), 0.0, 1.0));
    e.consumed = true;
}

void ValueBox::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    if (e.clickCount == 2) {
        ctx_.set(p_, ctx_.info().params[static_cast<std::size_t>(p_)].defNorm());
        e.consumed = true;
        return;
    }
    drag_ = true;
    y0_ = e.mousePosition.y;
    v0_ = ctx_.norm(p_);
    ctx_.beginEdit(p_);
    e.consumed = true;
}
void ValueBox::onMouseMoveEvent(MouseMoveEvent& e) {
    if (!drag_) return;
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    double v = std::clamp(v0_ + (y0_ - e.mousePosition.y) / (e.modifiers.has(ModifierKey::Shift) ? 1200.0 : 260.0), 0.0, 1.0);
    if (pr.steps() > 0) v = std::round(v * pr.steps()) / pr.steps();
    if (v != ctx_.norm(p_)) ctx_.performEdit(p_, v);
    e.consumed = true;
}
void ValueBox::onMouseUpEvent(MouseUpEvent& e) {
    if (drag_) ctx_.endEdit(p_);
    drag_ = false;
    e.consumed = true;
}
void ValueBox::onMouseCancelEvent(MouseCancelEvent& e) {
    if (drag_) ctx_.endEdit(p_);
    drag_ = false;
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ PowerButton
void PowerButton::draw(CDrawContext* c) {
    const bool on = ctx_.plain(p_) >= 0.5;
    shown_ = on ? 1 : 0;
    const CRect r = getViewSize();
    const CPoint ce = r.getCenter();
    const double R = r.getWidth() / 2.0;
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    {
        const bool amber = lit_.red > 200 && lit_.green < 200;
        if (CBitmap* b = ctx_.skinPart(on ? (amber ? "power3d_amber" : "power3d_cyan") : "power3d_off")) {
            const double s = R * 1.25 / 0.56; // rendered: chrome ring radius 0.56 of a 1.25 wide frame
            skin::draw(c, b, CRect(ce.x - s / 2, ce.y - s / 2, ce.x + s / 2, ce.y + s / 2));
            setDirty(false);
            return;
        }
    }
    if (on)
        for (int i = 3; i >= 1; --i) {
            c->setFillColor(col::alpha(lit_, 18 * i));
            c->drawEllipse(CRect(ce.x - R - i * 1.5, ce.y - R - i * 1.5, ce.x + R + i * 1.5, ce.y + R + i * 1.5), kDrawFilled);
        }
    if (auto path = owned(c->createGraphicsPath())) {
        path->addEllipse(CRect(ce.x - R, ce.y - R, ce.x + R, ce.y + R));
        auto g = owned(CGradient::create(0.0, 1.0, CColor(52, 58, 70, 255), CColor(16, 19, 24, 255)));
        c->fillLinearGradient(path, *g, CPoint(ce.x, ce.y - R), CPoint(ce.x, ce.y + R));
        c->setFrameColor(CColor(90, 98, 112, 255));
        c->setLineWidth(1.2);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }
    // power symbol: open ring + bar
    const CColor k = on ? lit_ : col::dim;
    c->setLineStyle(CLineStyle(CLineStyle::kLineCapRound));
    c->setLineWidth(std::max(1.6, R * 0.16));
    c->setFrameColor(k);
    CDrawContext::LineList lines;
    const double rr = R * 0.5;
    CPoint prev = polar(ce, rr, 35.0);
    for (int i = 1; i <= 24; ++i) {
        const CPoint q = polar(ce, rr, 35.0 + 290.0 * i / 24.0);
        lines.emplace_back(prev, q);
        prev = q;
    }
    c->drawLines(lines);
    c->drawLine(CPoint(ce.x, ce.y - R * 0.62), CPoint(ce.x, ce.y - R * 0.08));
    setDirty(false);
}
void PowerButton::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    ctx_.setPlain(p_, ctx_.plain(p_) >= 0.5 ? 0.0 : 1.0);
    invalid();
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ Button
Button::Button(const CRect& r, UiContext& ctx, Mode m, int id, double target, std::string text, double fontSize, CColor litCol)
    : RackView(r, ctx), m_(m), id_(id), target_(target), text_(std::move(text)), size_(fontSize), litCol_(litCol) {}

bool Button::lit() const {
    if (litWhen) return litWhen();
    switch (m_) {
    case Mode::Select: return std::lround(ctx_.plain(id_)) == std::lround(target_);
    case Mode::Toggle: return ctx_.plain(id_) >= 0.5;
    case Mode::Action:
    case Mode::Local:
    case Mode::Hold: return pressed_;
    }
    return false;
}

bool Button::tick() { return (lit() ? 1 : 0) + (pressed_ ? 2 : 0) != shown_; }

void Button::draw(CDrawContext* c) {
    const bool on = lit();
    shown_ = (on ? 1 : 0) + (pressed_ ? 2 : 0);
    CRect r = getViewSize();
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    {
        const bool amber = litCol_.red > 200 && litCol_.green < 200;
        if (CBitmap* b = ctx_.skinPart(on ? (amber ? "btn3d_amber" : "btn3d_cyan") : "btn3d_off")) {
            // nine-slice of the rendered button (bezel 1.1 of a 1.25 wide frame: ~6 % shadow margin each side);
            // the chamfered chrome corners keep their shape, the face stretches
            const double W = b->getWidth(), margin = W * 0.06, inset = W * 0.24;
            const double k = std::min(std::min(r.getHeight(), r.getWidth()) * 0.30, 11.0) / (inset - margin);
            CRect d = r;
            d.extend(margin * k, margin * k);
            if (pressed_) d.offset(0, 1);
            skin::drawNine(c, b, d, inset, k);
            // white lettering on every button (Steve: dark text on a lit face reads as black), shrunk until it fits
            // inside the face so it never runs onto the chrome rim
            const CRect face = CRect(r).inset(std::min(r.getWidth(), r.getHeight()) * 0.16 + 2.0, 0).offset(0, pressed_ ? 1 : 0);
            double fs = size_;
            c->setFont(rackFont(fs, true));
            while (fs > 7.0 && c->getStringWidth(text_.c_str()) > face.getWidth()) c->setFont(rackFont(fs -= 0.5, true));
            if (on) {
                plainText(c, CRect(face).offset(0, 1), text_, fs, CColor(0, 0, 0, 150), kCenterText, true); // drop shadow
                plainText(c, face, text_, fs, CColor(255, 255, 255, 255), kCenterText, true);
            } else {
                plainText(c, face, text_, fs, CColor(206, 212, 222, 255), kCenterText, true);
            }
            setDirty(false);
            return;
        }
    }
    if (on) { // outer glow
        for (int i = 3; i >= 1; --i) {
            CRect g = r;
            g.extend(i * 1.6, i * 1.6);
            if (auto path = owned(c->createRoundRectGraphicsPath(g, 6.0 + i))) {
                c->setFrameColor(col::alpha(litCol_, 26));
                c->setLineWidth(2.0);
                c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            }
        }
    }
    if (auto path = owned(c->createRoundRectGraphicsPath(r, 6.0))) {
        const CColor top = pressed_ ? CColor(18, 22, 28, 255) : CColor(46, 52, 62, 255);
        const CColor bot = pressed_ ? CColor(30, 35, 42, 255) : CColor(20, 23, 29, 255);
        auto g = owned(CGradient::create(0.0, 1.0, top, bot));
        c->fillLinearGradient(path, *g, r.getTopLeft(), r.getBottomLeft());
        if (on) {
            auto g2 = owned(CGradient::create(0.0, 1.0, col::alpha(litCol_, 40), col::alpha(litCol_, 10)));
            c->fillLinearGradient(path, *g2, r.getTopLeft(), r.getBottomLeft());
        }
        c->setLineWidth(on ? 1.8 : 1.2);
        c->setFrameColor(on ? litCol_ : CColor(70, 78, 92, 255));
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }
    // top highlight line
    c->setFrameColor(CColor(255, 255, 255, pressed_ ? 0 : 28));
    c->setLineWidth(1.0);
    c->drawLine(CPoint(r.left + 6, r.top + 1.5), CPoint(r.right - 6, r.top + 1.5));
    if (on) glowText(c, r, text_, size_, CColor(std::min(255, litCol_.red + 90), std::min(255, litCol_.green + 30), std::min(255, litCol_.blue + 30), 255));
    else plainText(c, r, text_, size_, CColor(196, 202, 212, 255));
    setDirty(false);
}

void Button::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    pressed_ = true;
    switch (m_) {
    case Mode::Select: ctx_.setPlain(id_, target_); break;
    case Mode::Toggle: ctx_.setPlain(id_, ctx_.plain(id_) >= 0.5 ? 0.0 : 1.0); break;
    case Mode::Action: ctx_.action(id_); break;
    case Mode::Hold: ctx_.setPlain(id_, 1.0); break;
    case Mode::Local: break;
    }
    if (onPress) onPress();
    invalid();
    e.consumed = true;
}
void Button::onMouseUpEvent(MouseUpEvent& e) {
    if (m_ == Mode::Hold) ctx_.setPlain(id_, 0.0);
    pressed_ = false;
    invalid();
    e.consumed = true;
}
void Button::onMouseCancelEvent(MouseCancelEvent& e) {
    if (m_ == Mode::Hold) ctx_.setPlain(id_, 0.0);
    pressed_ = false;
    invalid();
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ Meter
Meter::Meter(const CRect& r, UiContext& ctx, int slot, MeterStyle st) : RackView(r, ctx), slot_(slot), st_(st) {}

bool Meter::tick() {
    const float v = ctx_.tele(slot_);
    const float h = st_.holdSlot >= 0 ? ctx_.tele(st_.holdSlot) : 0.0f;
    return std::fabs(v - shown_) > 0.05f || std::fabs(h - shownHold_) > 0.05f;
}

void Meter::draw(CDrawContext* c) {
    const CRect r = getViewSize();
    shown_ = ctx_.tele(slot_);
    shownHold_ = st_.holdSlot >= 0 ? ctx_.tele(st_.holdSlot) : -999.0f;
    recess(c, r, 3.0);
    const CRect in = CRect(r).inset(3, 3);
    const auto frac = [&](double db) { return std::clamp((db - st_.dbMin) / (st_.dbMax - st_.dbMin), 0.0, 1.0); };
    const double len = st_.horizontal ? in.getWidth() : in.getHeight();
    if (st_.reduction) {
        // gain reduction: segments light from 0 dB (top / left) toward the maximum, cyan -> amber -> orange
        const double f = std::clamp(static_cast<double>(shown_) / std::max(1e-9, st_.dbMax), 0.0, 1.0);
        const int segs = st_.segments > 0 ? st_.segments : 1;
        const double gap = st_.segments > 0 ? 2.0 : 0.0;
        const double segLen = (len - gap * (segs - 1)) / segs;
        for (int i = 0; i < segs; ++i) {
            const double s0 = i * (segLen + gap), s1 = s0 + segLen;
            if (st_.segments > 0 ? (s0 + s1) / 2.0 > f * len : s0 >= f * len) break;
            const double e1 = st_.segments > 0 ? s1 : f * len;
            const double t = (s0 + s1) / 2.0 / len;
            CColor k = t < 0.5 ? col::cyan : (t < 0.75 ? CColor(255, 210, 40, 255) : col::amber);
            if (st_.segments == 0) k = col::amber;
            CRect b = in;
            if (st_.horizontal) { b.left = in.left + s0; b.right = in.left + e1; }
            else { b.top = in.top + s0; b.bottom = in.top + e1; }
            c->setFillColor(k);
            c->drawRect(b, kDrawFilled);
        }
    } else {
        const double f = frac(shown_);
        const int segs = st_.segments > 0 ? st_.segments : 1;
        const double gap = st_.segments > 0 ? 2.0 : 0.0;
        const double segLen = (len - gap * (segs - 1)) / segs;
        for (int i = 0; i < segs; ++i) {
            const double s0 = i * (segLen + gap), s1 = s0 + segLen;
            const double lit = std::clamp((f * len - s0) / segLen, 0.0, 1.0);
            if (st_.segments > 0 && lit < 0.5) continue;
            const double mid = st_.dbMin + (st_.dbMax - st_.dbMin) * ((s0 + s1) / 2.0) / len;
            CColor k = col::cyan;
            if (mid > -0.0001) k = col::red;
            else if (mid > -6.0) k = col::amber;
            const double e1 = st_.segments > 0 ? s1 : std::min(s1, f * len);
            CRect b = in;
            if (st_.horizontal) { b.left = in.left + s0; b.right = in.left + e1; }
            else { b.bottom = in.bottom - s0; b.top = in.bottom - e1; }
            if (st_.segments == 0) {
                // continuous: colour bands
                for (double db0 : {st_.dbMin, -6.0, 0.0}) {
                    const double db1 = db0 == st_.dbMin ? -6.0 : (db0 == -6.0 ? 0.0 : st_.dbMax);
                    const double q0 = frac(std::max(db0, st_.dbMin)) * len, q1 = std::min(frac(db1) * len, f * len);
                    if (q1 <= q0) continue;
                    CRect bb = in;
                    if (st_.horizontal) { bb.left = in.left + q0; bb.right = in.left + q1; }
                    else { bb.bottom = in.bottom - q0; bb.top = in.bottom - q1; }
                    c->setFillColor(db0 >= 0.0 ? col::red : (db0 >= -6.0 ? col::amber : col::cyan));
                    c->drawRect(bb, kDrawFilled);
                }
                break;
            }
            c->setFillColor(k);
            c->drawRect(b, kDrawFilled);
        }
        if (st_.holdSlot >= 0 && shownHold_ > st_.dbMin) {
            const double hf = frac(shownHold_) * len;
            c->setFrameColor(CColor(255, 255, 255, 220));
            c->setLineWidth(2.0);
            if (st_.horizontal) c->drawLine(CPoint(in.left + hf, in.top), CPoint(in.left + hf, in.bottom));
            else c->drawLine(CPoint(in.left, in.bottom - hf), CPoint(in.right, in.bottom - hf));
        }
    }
    setDirty(false);
}

// ------------------------------------------------------------------------------------------------ NeedleMeter
NeedleMeter::NeedleMeter(const CRect& r, UiContext& ctx, int slot, NeedleStyle st) : RackView(r, ctx), slot_(slot), st_(std::move(st)) {
    setMouseEnabled(false);
    shown_ = st_.reduction ? 1.0 : 0.0;
}

double NeedleMeter::frac(double db) const {
    if (st_.reduction) return 1.0 - std::clamp(db / std::max(1e-9, st_.dbMax), 0.0, 1.0);
    // VU-style spacing: the top of the scale is spread out (power curve on the linear amplitude)
    const auto lin = [](double d) { return std::pow(10.0, d / 20.0); };
    const double a = lin(std::clamp(db, st_.dbMin, st_.dbMax)), a0 = lin(st_.dbMin), a1 = lin(st_.dbMax);
    return std::pow((a - a0) / (a1 - a0), 0.42);
}

bool NeedleMeter::tick() {
    const double target = frac(ctx_.tele(slot_));
    shown_ += (target - shown_) * 0.32; // ~300 ms needle ballistics at 30 frames a second
    return std::fabs(shown_ - drawn_) > 0.002;
}

void NeedleMeter::draw(CDrawContext* c) {
    drawn_ = shown_;
    const CRect r = getViewSize();
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    CRect face = CRect(r).inset(8, 8);
    // the library meter (chrome bezel, lit face) when shipped: the face is clean, the true scale is drawn on it below
    if (CBitmap* b = ctx_.skinPart("vu3d")) {
        // rendered housing 370 x 222 units, face 28,50 - 342,190 (tools/rack/render_parts.py vu())
        const double fx0 = 28.0 / 370.0, fx1 = 342.0 / 370.0, fy0 = 50.0 / 222.0, fy1 = 190.0 / 222.0;
        skin::draw(c, b, r);
        face = CRect(r.left + fx0 * r.getWidth(), r.top + fy0 * r.getHeight(), r.left + fx1 * r.getWidth(), r.top + fy1 * r.getHeight());
    } else {
        // bezel + warm-lit face
        if (auto path = owned(c->createRoundRectGraphicsPath(r, 8.0))) {
            auto g = owned(CGradient::create(0.0, 1.0, CColor(40, 44, 52, 255), CColor(16, 18, 22, 255)));
            c->fillLinearGradient(path, *g, r.getTopLeft(), r.getBottomLeft());
        }
        if (auto path = owned(c->createRoundRectGraphicsPath(face, 5.0))) {
            auto g = owned(CGradient::create(0.0, 1.0, CColor(252, 226, 170, 255), CColor(214, 170, 98, 255)));
            c->fillLinearGradient(path, *g, face.getTopLeft(), face.getBottomLeft());
        }
    }
    const CPoint pivot(face.getCenter().x, face.bottom + face.getHeight() * 0.32);
    const double R = face.getHeight() * 0.98;
    const double a0 = -48.0, a1 = 48.0; // needle sweep, degrees from vertical
    const auto ang = [&](double f) { return a0 + (a1 - a0) * f; };
    // scale arc and red zone
    c->setClipRect(face);
    const auto arcPts = [&](double f0, double f1, double rad, double w, const CColor& k) {
        CDrawContext::LineList ln;
        CPoint prev = polar(pivot, rad, ang(f0));
        for (int i = 1; i <= 24; ++i) {
            const CPoint p = polar(pivot, rad, ang(f0 + (f1 - f0) * i / 24.0));
            ln.emplace_back(prev, p);
            prev = p;
        }
        c->setLineWidth(w);
        c->setFrameColor(k);
        c->drawLines(ln);
    };
    const double fRed = st_.reduction ? 0.0 : frac(st_.redFrom);
    arcPts(0.0, st_.reduction ? 1.0 : fRed, R * 0.78, 1.6, CColor(30, 26, 20, 255));
    if (!st_.reduction) arcPts(fRed, 1.0, R * 0.79, 4.0, CColor(200, 30, 20, 255));
    CPoint lastLabel(-1e9, -1e9);
    for (double m : st_.marks) {
        const double f = frac(m);
        const bool red = !st_.reduction && m > st_.redFrom;
        c->setFrameColor(red ? CColor(200, 30, 20, 255) : CColor(30, 26, 20, 255));
        c->setLineWidth(1.6);
        c->drawLine(polar(pivot, R * 0.78, ang(f)), polar(pivot, R * 0.86, ang(f)));
        char b[16];
        std::snprintf(b, sizeof b, m > 0 && !st_.reduction ? "+%g" : "%g", st_.reduction && m != 0.0 ? -m : m);
        const CPoint t = polar(pivot, R * 0.95, ang(f));
        // crowded low end of a VU scale: keep the tick, skip a number that would print over the one before it
        const double minGap = std::clamp(face.getHeight() * 0.11, 10.0, 15.0) * 1.9;
        if (std::hypot(t.x - lastLabel.x, t.y - lastLabel.y) < minGap && m != st_.marks.back()) continue;
        lastLabel = t;
        plainText(c, CRect(t.x - 22, t.y - 9, t.x + 22, t.y + 9), b, std::clamp(face.getHeight() * 0.11, 10.0, 15.0),
                  red ? CColor(190, 30, 20, 255) : CColor(30, 26, 20, 255), kCenterText, true);
    }
    plainText(c, CRect(face.left, face.bottom - face.getHeight() * 0.42, face.right, face.bottom - face.getHeight() * 0.2), st_.title,
              std::clamp(face.getHeight() * 0.13, 11.0, 17.0), CColor(30, 26, 20, 255));
    // needle
    const double f = std::clamp(shown_, 0.0, 1.05);
    c->setLineStyle(CLineStyle(CLineStyle::kLineCapRound));
    c->setFrameColor(CColor(0, 0, 0, 60));
    c->setLineWidth(3.0);
    c->drawLine(polar(CPoint(pivot.x + 2, pivot.y + 2), R * 0.35, ang(f)), polar(CPoint(pivot.x + 2, pivot.y + 2), R * 0.9, ang(f)));
    c->setFrameColor(CColor(20, 16, 12, 255));
    c->setLineWidth(1.8);
    c->drawLine(polar(pivot, R * 0.35, ang(f)), polar(pivot, R * 0.9, ang(f)));
    c->resetClipRect();
    // glass sheen
    c->setFillColor(CColor(255, 255, 255, 22));
    c->drawRect(CRect(face.left, face.top, face.right, face.top + face.getHeight() * 0.35), kDrawFilled);
    setDirty(false);
}

// ------------------------------------------------------------------------------------------------ skin
CBitmap* UiContext::skinPart(const std::string& name) {
    auto it = skins_.find(name);
    if (it == skins_.end()) {
        auto bmp = makeOwned<CBitmap>(CResourceDescription((name + ".png").c_str()));
        it = skins_.emplace(name, skin::ok(bmp) ? bmp : SharedPointer<CBitmap>()).first;
    }
    return it->second.get();
}

namespace skin {
void drawPart(CDrawContext* c, CBitmap* b, const CRect& src, const CRect& dst, float alpha) {
    if (!ok(b) || src.getWidth() <= 0 || src.getHeight() <= 0 || dst.getWidth() <= 0 || dst.getHeight() <= 0) return;
    const double kx = dst.getWidth() / src.getWidth(), ky = dst.getHeight() / src.getHeight();
    c->setBitmapInterpolationQuality(BitmapInterpolationQuality::kHigh);
    CDrawContext::Transform t(*c, CGraphicsTransform().scale(kx, ky).translate(dst.left - src.left * kx, dst.top - src.top * ky));
    b->draw(c, src, src.getTopLeft(), alpha);
}
void draw(CDrawContext* c, CBitmap* b, const CRect& dst, float alpha) {
    if (!ok(b)) return;
    drawPart(c, b, CRect(0, 0, b->getWidth(), b->getHeight()), dst, alpha);
}
void drawNine(CDrawContext* c, CBitmap* b, const CRect& dst, double inset, double cornerScale, float alpha) {
    if (!ok(b)) return;
    const double W = b->getWidth(), H = b->getHeight(), i = inset;
    const double d = std::min({i * cornerScale, dst.getWidth() / 2.0, dst.getHeight() / 2.0});
    const double xs[4] = {0, i, W - i, W}, ys[4] = {0, i, H - i, H};
    const double xd[4] = {dst.left, dst.left + d, dst.right - d, dst.right}, yd[4] = {dst.top, dst.top + d, dst.bottom - d, dst.bottom};
    for (int r = 0; r < 3; ++r)
        for (int q = 0; q < 3; ++q)
            drawPart(c, b, CRect(xs[q], ys[r], xs[q + 1], ys[r + 1]), CRect(xd[q], yd[r], xd[q + 1], yd[r + 1]), alpha);
}
void drawRotated(CDrawContext* c, CBitmap* b, const CRect& dst, double deg) {
    if (!ok(b)) return;
    const double W = b->getWidth(), H = b->getHeight();
    const double kx = dst.getWidth() / W, ky = dst.getHeight() / H;
    c->setBitmapInterpolationQuality(BitmapInterpolationQuality::kHigh);
    CGraphicsTransform t;
    t.translate(-W / 2.0, -H / 2.0).scale(kx, ky).rotate(deg).translate(dst.getCenter().x, dst.getCenter().y);
    CDrawContext::Transform tr(*c, t);
    b->draw(c, CRect(0, 0, W, H));
}
void led(CDrawContext* c, UiContext& u, const CRect& r, const CColor& on, bool lit) {
    // pick the rendered lens by hue: red / amber / green / cyan
    const char* name = on.red > 200 && on.green < 90 ? "red" : on.red > 200 ? "amber" : on.green > 200 && on.blue < 160 ? "green" : "cyan";
    if (CBitmap* b = u.skinPart(std::string("led3d_") + name + (lit ? "" : "_off"))) {
        const CPoint ce = r.getCenter();
        const double s = std::min(r.getWidth(), r.getHeight()) / 2.0 * 1.3 / 0.55; // bezel radius 0.55 of a 1.3 frame
        draw(c, b, CRect(ce.x - s / 2, ce.y - s / 2, ce.x + s / 2, ce.y + s / 2));
        return;
    }
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    if (lit)
        for (int i = 3; i >= 1; --i) {
            c->setFillColor(col::alpha(on, 40 * (4 - i)));
            c->drawEllipse(CRect(r).extend(i * 1.5, i * 1.5), kDrawFilled);
        }
    c->setFillColor(lit ? on : CColor(40, 44, 50, 255));
    c->drawEllipse(r, kDrawFilled);
    c->setFrameColor(CColor(0, 0, 0, 200));
    c->setLineWidth(1.2);
    c->drawEllipse(r, kDrawStroked);
}
} // namespace skin

// ------------------------------------------------------------------------------------------------ Fader
Fader::Fader(const CRect& r, UiContext& ctx, int param, FaderStyle st) : RackView(r, ctx), p_(param), st_(st) {
    setMouseEnabled(param >= 0);
}

double Fader::frac() const {
    if (st_.slot >= 0) return std::clamp((ctx_.tele(st_.slot) - st_.teleMin) / std::max(1e-9, st_.teleMax - st_.teleMin), 0.0, 1.0);
    return p_ >= 0 ? ctx_.norm(p_) : 0.0;
}

bool Fader::tick() { return std::fabs(frac() - shown_) > 0.0015; }

// Art geometry of the library faders (tools/rack/cut_library.py, ui_meta.json): track 149x557 (vertical) / 704x106
// (horizontal); cap centre rests 76.5 px from the bottom (vertical) / 85 px from the left (horizontal) and tops out
// 92 px from the top / 74 px from the right. Ends of 100 px keep their scale, the middle of the track stretches.
namespace {
constexpr double kVThick = 149.0, kVMin = 76.5, kVMax = 92.0, kVCapW = 112.0;
constexpr double kHThick = 106.0, kHMin = 85.0, kHMax = 74.0, kHCapW = 96.0;
constexpr double kEnd = 100.0;
} // namespace

void Fader::travel(const CRect& r, bool horizontal, double& at0, double& at1) {
    if (horizontal) {
        const double k = r.getHeight() / kHThick;
        at0 = r.left + kHMin * k;
        at1 = r.right - kHMax * k;
    } else {
        const double k = r.getWidth() / kVThick;
        at0 = r.bottom - kVMin * k;
        at1 = r.top + kVMax * k;
    }
}

double Fader::fracAt(const CPoint& p) const {
    const CRect r = getViewSize();
    double a0 = 0.0, a1 = 1.0;
    travel(r, st_.horizontal, a0, a1);
    const double v = st_.horizontal ? p.x : p.y;
    return std::clamp((v - a0) / ((a1 - a0) == 0.0 ? 1.0 : (a1 - a0)), 0.0, 1.0);
}

void Fader::draw(CDrawContext* c) {
    shown_ = frac();
    const CRect r = getViewSize();
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    const bool h = st_.horizontal;
    {
        const bool amber = st_.glow.red > 200 && st_.glow.green < 200;
        const std::string tail = std::string(h ? "h_" : "v_") + (amber ? "amber" : "cyan");
        CBitmap* tb = ctx_.skinPart("track3d_" + tail);   // rendered at 2x the 1x geometry below
        CBitmap* cb = ctx_.skinPart("fadercap_" + tail);  // cap body 0.9 of a 1.3 wide frame across the track
        if (tb && cb) {
            double a0 = 0.0, a1 = 0.0;
            travel(r, h, a0, a1);
            const double W = tb->getWidth(), H = tb->getHeight();
            const double capImg = 1.3 / 0.9; // cap frame / cap body
            // the lit channel from the zero point to the cap (how far the fader is pushed), over the art's dim slot
            const auto litChannel = [&](double from, double to, double across, double wdt) {
                const double lo = std::min(from, to), hi = std::max(from, to);
                for (int i = 3; i >= 0; --i) {
                    c->setFillColor(i ? col::alpha(st_.glow, 34) : st_.glow);
                    const double ww = wdt * (1.0 + i * 0.9);
                    c->drawRect(h ? CRect(lo, across - ww / 2, hi, across + ww / 2) : CRect(across - ww / 2, lo, across + ww / 2, hi), kDrawFilled);
                }
            };
            if (h) { // three slices along x: ends keep their scale, the middle stretches
                const double ax = H / kHThick, k = r.getHeight() / kHThick, e = std::min(kEnd * k, r.getWidth() / 2.0);
                skin::drawPart(c, tb, CRect(0, 0, kEnd * ax, H), CRect(r.left, r.top, r.left + e, r.bottom));
                skin::drawPart(c, tb, CRect(kEnd * ax, 0, W - kEnd * ax, H), CRect(r.left + e, r.top, r.right - e, r.bottom));
                skin::drawPart(c, tb, CRect(W - kEnd * ax, 0, W, H), CRect(r.right - e, r.top, r.right, r.bottom));
                const double x = a0 + (a1 - a0) * shown_, sz = kHCapW * k * capImg;
                litChannel(a0 + (a1 - a0) * st_.zeroFrac, x, r.getCenter().y, std::max(1.5, 0.034 / 1.06 * r.getHeight()));
                skin::draw(c, cb, CRect(x - sz / 2, r.getCenter().y - sz / 2, x + sz / 2, r.getCenter().y + sz / 2));
            } else {
                const double ax = W / kVThick, k = r.getWidth() / kVThick, e = std::min(kEnd * k, r.getHeight() / 2.0);
                skin::drawPart(c, tb, CRect(0, 0, W, kEnd * ax), CRect(r.left, r.top, r.right, r.top + e));
                skin::drawPart(c, tb, CRect(0, kEnd * ax, W, H - kEnd * ax), CRect(r.left, r.top + e, r.right, r.bottom - e));
                skin::drawPart(c, tb, CRect(0, H - kEnd * ax, W, H), CRect(r.left, r.bottom - e, r.right, r.bottom));
                const double y = a0 + (a1 - a0) * shown_, sz = kVCapW * k * capImg;
                litChannel(a0 + (a1 - a0) * st_.zeroFrac, y, r.getCenter().x, std::max(1.5, 0.034 / 1.49 * r.getWidth()));
                skin::draw(c, cb, CRect(r.getCenter().x - sz / 2, y - sz / 2, r.getCenter().x + sz / 2, y + sz / 2));
            }
            setDirty(false);
            return;
        }
    }
    const double thick = h ? r.getHeight() : r.getWidth();
    const double capL = thick * 0.6, capW = thick * 0.95;
    const double len = (h ? r.getWidth() : r.getHeight()) - capL;
    double at0 = 0.0, at1 = 0.0;
    travel(r, h, at0, at1);
    (void)len;
    auto posAt = [&](double f) { return at0 + (at1 - at0) * f; };
    // recessed track
    const double tw = std::max(6.0, thick * 0.22);
    CRect track = h ? CRect(r.left + capL / 2, r.getCenter().y - tw / 2, r.right - capL / 2, r.getCenter().y + tw / 2)
                    : CRect(r.getCenter().x - tw / 2, r.top + capL / 2, r.getCenter().x + tw / 2, r.bottom - capL / 2);
    recess(c, track, tw / 2);
    // glow from the zero point to the cap
    const double p0 = posAt(st_.zeroFrac), p1 = posAt(shown_);
    CRect g = h ? CRect(std::min(p0, p1), track.top + 2, std::max(p0, p1), track.bottom - 2)
                : CRect(track.left + 2, std::min(p0, p1), track.right - 2, std::max(p0, p1));
    for (int i = 3; i >= 1; --i) {
        c->setFillColor(col::alpha(st_.glow, 30 * (4 - i)));
        c->drawRect(CRect(g).extend(h ? 0 : i * 1.5, h ? i * 1.5 : 0), kDrawFilled);
    }
    c->setFillColor(st_.glow);
    c->drawRect(g, kDrawFilled);
    // the cap: brushed metal with a lit centre line
    CRect cap = h ? CRect(p1 - capL / 2, r.getCenter().y - capW / 2, p1 + capL / 2, r.getCenter().y + capW / 2)
                  : CRect(r.getCenter().x - capW / 2, p1 - capL / 2, r.getCenter().x + capW / 2, p1 + capL / 2);
    if (auto path = owned(c->createRoundRectGraphicsPath(cap, 4.0))) {
        auto gr = owned(CGradient::create(0.0, 1.0, CColor(226, 230, 236, 255), CColor(84, 90, 100, 255)));
        if (h) c->fillLinearGradient(path, *gr, cap.getTopLeft(), cap.getBottomLeft());
        else c->fillLinearGradient(path, *gr, cap.getTopLeft(), cap.getTopRight());
        c->setFrameColor(CColor(20, 22, 26, 255));
        c->setLineWidth(1.2);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }
    c->setFrameColor(CColor(30, 32, 36, 200));
    c->setLineWidth(1.0);
    for (int k = -2; k <= 2; ++k) {
        if (k == 0) continue;
        const double o = k * capL * 0.16;
        if (h) c->drawLine(CPoint(p1 + o, cap.top + 4), CPoint(p1 + o, cap.bottom - 4));
        else c->drawLine(CPoint(cap.left + 4, p1 + o), CPoint(cap.right - 4, p1 + o));
    }
    c->setFrameColor(st_.glow);
    c->setLineWidth(2.5);
    if (h) c->drawLine(CPoint(p1, cap.top + 3), CPoint(p1, cap.bottom - 3));
    else c->drawLine(CPoint(cap.left + 3, p1), CPoint(cap.right - 3, p1));
    setDirty(false);
}

void Fader::onMouseDownEvent(MouseDownEvent& e) {
    if (p_ < 0 || !e.buttonState.isLeft()) return;
    if (e.clickCount == 2) {
        ctx_.set(p_, ctx_.info().params[static_cast<std::size_t>(p_)].defNorm());
        invalid();
        e.consumed = true;
        return;
    }
    drag_ = true;
    ctx_.beginEdit(p_);
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    double v = fracAt(e.mousePosition);
    if (pr.steps() > 0) v = std::round(v * pr.steps()) / pr.steps();
    ctx_.performEdit(p_, v);
    invalid();
    e.consumed = true;
}

void Fader::onMouseMoveEvent(MouseMoveEvent& e) {
    if (!drag_) return;
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    double v = fracAt(e.mousePosition);
    if (pr.steps() > 0) v = std::round(v * pr.steps()) / pr.steps();
    if (v != ctx_.norm(p_)) {
        ctx_.performEdit(p_, v);
        invalid();
    }
    e.consumed = true;
}

void Fader::onMouseUpEvent(MouseUpEvent& e) {
    if (drag_) ctx_.endEdit(p_);
    drag_ = false;
    e.consumed = true;
}

void Fader::onMouseCancelEvent(MouseCancelEvent& e) {
    if (drag_) ctx_.endEdit(p_);
    drag_ = false;
    e.consumed = true;
}

void Fader::onMouseWheelEvent(MouseWheelEvent& e) {
    if (p_ < 0) return;
    const Param& pr = ctx_.info().params[static_cast<std::size_t>(p_)];
    const double stepN = pr.steps() > 0 ? 1.0 / pr.steps() : (e.modifiers.has(ModifierKey::Shift) ? 0.002 : 0.01);
    const double d = e.deltaY > 0 ? stepN : (e.deltaY < 0 ? -stepN : 0.0);
    if (d != 0.0) {
        ctx_.set(p_, std::clamp(ctx_.norm(p_) + d, 0.0, 1.0));
        invalid();
    }
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ Readout
Readout::Readout(const CRect& r, UiContext& ctx, std::function<std::string(UiContext&)> fn, double size, CColor c, bool box)
    : RackView(r, ctx), fn_(std::move(fn)), size_(size), col_(c), box_(box) {
    setMouseEnabled(false);
}
bool Readout::tick() { return fn_(ctx_) != shown_; }
void Readout::draw(CDrawContext* c) {
    shown_ = fn_(ctx_);
    if (box_) recess(c, getViewSize(), 5.0);
    glowText(c, getViewSize(), shown_, size_, col_);
    setDirty(false);
}

// ------------------------------------------------------------------------------------------------ PresetList
PresetList::PresetList(const CRect& r, UiContext& ctx, double rowH, double fontSize) : RackView(r, ctx), rowH_(rowH), size_(fontSize) {}

bool PresetList::tick() {
    const int rows = static_cast<int>((getViewSize().getHeight() - 6) / rowH_);
    if (ctx_.lastPreset != shownSel_ && ctx_.lastPreset >= 0) { // keep the chosen preset in view (< > buttons)
        if (ctx_.lastPreset < first_) first_ = ctx_.lastPreset;
        if (ctx_.lastPreset >= first_ + rows) first_ = ctx_.lastPreset - rows + 1;
    }
    return first_ != shownFirst_ || ctx_.lastPreset != shownSel_;
}

void PresetList::draw(CDrawContext* c) {
    shownFirst_ = first_;
    shownSel_ = ctx_.lastPreset;
    const CRect r = getViewSize();
    recess(c, r, 5.0);
    const auto& pr = ctx_.info().presets;
    const int rows = static_cast<int>((r.getHeight() - 6) / rowH_);
    for (int i = 0; i < rows; ++i) {
        const int idx = first_ + i;
        if (idx >= static_cast<int>(pr.size())) break;
        CRect row(r.left + 4, r.top + 3 + i * rowH_, r.right - 4, r.top + 3 + (i + 1) * rowH_ - 2);
        const bool sel = idx == ctx_.lastPreset;
        c->setFillColor(sel ? CColor(0, 240, 255, 40) : CColor(255, 255, 255, (i % 2) ? 6 : 12));
        c->drawRect(row, kDrawFilled);
        if (sel) glowText(c, row, pr[static_cast<std::size_t>(idx)].name, size_, col::cyan);
        else plainText(c, row, pr[static_cast<std::size_t>(idx)].name, size_, col::label, kCenterText, false);
    }
    setDirty(false);
}

void PresetList::onMouseDownEvent(MouseDownEvent& e) {
    const CRect r = getViewSize();
    const int i = static_cast<int>((e.mousePosition.y - r.top - 3) / rowH_);
    const int idx = first_ + i;
    if (i >= 0 && idx < static_cast<int>(ctx_.info().presets.size())) {
        ctx_.applyPreset(idx);
        invalid();
    }
    e.consumed = true;
}

void PresetList::onMouseWheelEvent(MouseWheelEvent& e) {
    const int rows = static_cast<int>((getViewSize().getHeight() - 6) / rowH_);
    const int maxFirst = std::max(0, static_cast<int>(ctx_.info().presets.size()) - rows);
    first_ = std::clamp(first_ + (e.deltaY > 0 ? -1 : 1), 0, maxFirst);
    invalid();
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ Plate
Plate::Plate(double height, CBitmap* frame, CBitmap* glass)
    : CViewContainer(CRect(0, 0, kFrameW, height)), frame_(frame), glass_(glass) {}

void Plate::drawBackgroundRect(CDrawContext* c, const CRect& upd) {
    const CRect r = getViewSize();
    c->setFillColor(col::obsidian);
    c->drawRect(r, kDrawFilled);
    const double H = r.getHeight();
    const double extra = std::max(0.0, H - kFrameH);
    // smoked glass in the opening (template glass box 100,100 - 1578,834, taller plates grow it downward)
    if (skin::ok(glass_)) {
        const CRect open(100, 100, 1578, 834 + extra);
        const double gw = glass_->getWidth(), gh = glass_->getHeight();
        const double k = std::max(open.getWidth() / gw, open.getHeight() / gh);   // cover
        const double sw = open.getWidth() / k, sh = open.getHeight() / k;
        const CRect src((gw - sw) / 2, (gh - sh) / 2, (gw + sw) / 2, (gh + sh) / 2);
        skin::drawPart(c, glass_, src, open);
    }
    if (!skin::ok(frame_)) return;
    // the template is 939 tall; rows 500..640 are plain side light-bar and plate: they stretch to make taller frames.
    // The frame art can be any resolution (2x for 4K screens): source rows are scaled by its width.
    const double sx = frame_->getWidth() / kFrameW, bh = frame_->getHeight();
    const double s0 = 500.0, s1 = 640.0;
    skin::drawPart(c, frame_, CRect(0, 0, frame_->getWidth(), s0 * sx), CRect(0, 0, kFrameW, s0));
    skin::drawPart(c, frame_, CRect(0, s0 * sx, frame_->getWidth(), s1 * sx), CRect(0, s0, kFrameW, s1 + extra));
    skin::drawPart(c, frame_, CRect(0, s1 * sx, frame_->getWidth(), bh), CRect(0, s1 + extra, kFrameW, H));
    (void)upd;
}

void Plate::tickAll() {
    if (ctx)
        for (const auto& p : paged_) {
            const bool show = std::lround(ctx->plain(p.param)) == p.value;
            if (p.v->isVisible() != show) p.v->setVisible(show);
        }
    forEachChild([](CView* v) {
        if (auto* rv = dynamic_cast<RackView*>(v))
            if (rv->tick()) rv->invalid();
    });
}

// ------------------------------------------------------------------------------------------------ UiBuilder
UiBuilder::UiBuilder(UiContext& c, CBitmap* frame, CBitmap* knob) : ctx(c), frame_(frame), knob_(knob) {}

void UiBuilder::height(double h) {
    h_ = std::max(h, 800.0);
    plate_ = new Plate(h_, frame_, ctx.skinPart("rack_glass"));
    plate_->ctx = &ctx;
}

void UiBuilder::add(CView* v) {
    if (!plate_) height(kFrameH);
    plate_->addView(v);
    if (pageParam_ >= 0) {
        plate_->addPaged(v, pageParam_, pageValue_);
        v->setVisible(std::lround(ctx.plain(pageParam_)) == pageValue_);
    }
}

void UiBuilder::paint(const CRect& r, std::function<void(CDrawContext*, const CRect&)> fn) { add(new Painter(r, std::move(fn))); }

void UiBuilder::title(const std::string& name, const std::string& tagline, const std::string& features) {
    // left of the crown: plugin name; right of the crown: what it does
    paint(CRect(kPlateX0 + 26, kPlateY0 + 14, 735, kPlateY0 + 120), [name](CDrawContext* c, const CRect& r) {
        plainText(c, CRect(r.left, r.top, r.right, r.top + 26), "HEM ELITE RACK", 18.0, col::amber, kLeftText);
        // long names shrink to stay clear of the crown badge
        double size = 46.0;
        c->setFont(rackFont(size));
        while (size > 26.0 && c->getStringWidth(name.c_str()) > r.getWidth() - 8.0) c->setFont(rackFont(size -= 1.0));
        glowText(c, CRect(r.left, r.top + 28, r.right, r.top + 84), name, size, col::cyan, kLeftText);
    });
    paint(CRect(945, kPlateY0 + 14, kPlateX1 - 26, kPlateY0 + 120), [tagline, features](CDrawContext* c, const CRect& r) {
        plainText(c, CRect(r.left, r.top + 4, r.right, r.top + 34), tagline, 20.0, col::label, kRightText);
        if (!features.empty()) plainText(c, CRect(r.left, r.top + 38, r.right, r.top + 64), features, 16.0, col::dim, kRightText);
    });
}

void UiBuilder::panel(const CRect& r, const std::string& title, CColor accent, double titleSize) {
    paint(r, [title, accent, titleSize](CDrawContext* c, const CRect& rr) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        if (auto path = owned(c->createRoundRectGraphicsPath(rr, 9.0))) {
            auto g = owned(CGradient::create(0.0, 1.0, CColor(24, 28, 35, 235), CColor(14, 17, 22, 235)));
            c->fillLinearGradient(path, *g, rr.getTopLeft(), rr.getBottomLeft());
            c->setLineWidth(1.5);
            c->setFrameColor(CColor(58, 66, 82, 255));
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        }
        c->setFrameColor(CColor(255, 255, 255, 18));
        c->setLineWidth(1.0);
        c->drawLine(CPoint(rr.left + 10, rr.top + 1.5), CPoint(rr.right - 10, rr.top + 1.5));
        if (!title.empty()) {
            const CRect t(rr.left + 14, rr.top + 6, rr.right - 14, rr.top + 8 + titleSize * 1.3);
            glowText(c, t, title, titleSize, accent, kLeftText);
            c->setFrameColor(col::alpha(accent, 90));
            c->setLineWidth(1.2);
            c->drawLine(CPoint(rr.left + 14, t.bottom + 2), CPoint(rr.right - 14, t.bottom + 2));
        }
    });
}

void UiBuilder::label(const CRect& r, const std::string& text, double size, CColor c, CHoriTxtAlign align, bool glow) {
    paint(r, [=](CDrawContext* ctx2, const CRect& rr) {
        if (glow) glowText(ctx2, rr, text, size, c, align);
        else plainText(ctx2, rr, text, size, c, align);
    });
}

Knob* UiBuilder::knob(int p, double cx, double cy, double d, const std::string& lab, KnobStyle st, bool vbox, const std::string& minText,
                      const std::string& maxText) {
    if (!lab.empty()) label(CRect(cx - d, cy - d / 2 - 30, cx + d, cy - d / 2 - 6), lab, std::clamp(d * 0.2, 13.0, 18.0), col::label);
    auto* k = new Knob(CRect(cx - d / 2, cy - d / 2, cx + d / 2, cy + d / 2), ctx, p, knob_, st);
    add(k);
    // range captions under the two ends of the scale
    const double cap = std::clamp(d * 0.17, 11.0, 14.0), cw = std::max(26.0, d * 0.5);
    const double ex = d * 0.4, ey = cy + d * 0.42;
    if (!minText.empty()) label(CRect(cx - ex - cw / 2, ey, cx - ex + cw / 2, ey + 16), minText, cap, col::dim, kCenterText);
    if (!maxText.empty()) label(CRect(cx + ex - cw / 2, ey, cx + ex + cw / 2, ey + 16), maxText, cap, col::dim, kCenterText);
    if (vbox) {
        const double w = std::max(84.0, d * 1.05);
        valueBox(p, CRect(cx - w / 2, cy + d / 2 + 14, cx + w / 2, cy + d / 2 + 42), std::clamp(d * 0.2, 14.0, 18.0));
    }
    return k;
}

ValueBox* UiBuilder::valueBox(int p, const CRect& r, double size, CColor c) {
    auto* v = new ValueBox(r, ctx, p, size, c);
    add(v);
    return v;
}

void UiBuilder::selector(int p, const CRect& r, int cols, double gap, double fontSize, CColor litCol, const std::vector<std::string>& texts) {
    const Param& pr = ctx.info().params[static_cast<std::size_t>(p)];
    const int n = static_cast<int>(pr.items.size());
    const int rows = (n + cols - 1) / cols;
    const double w = (r.getWidth() - gap * (cols - 1)) / cols, h = (r.getHeight() - gap * (rows - 1)) / rows;
    for (int i = 0; i < n; ++i) {
        const int rr = i / cols, cc = i % cols;
        const CRect b(r.left + cc * (w + gap), r.top + rr * (h + gap), r.left + cc * (w + gap) + w, r.top + rr * (h + gap) + h);
        const std::string& t = i < static_cast<int>(texts.size()) ? texts[static_cast<std::size_t>(i)] : pr.items[static_cast<std::size_t>(i)];
        select(p, i, b, t, fontSize, litCol);
    }
}

Button* UiBuilder::toggle(int p, const CRect& r, const std::string& text, double fontSize, CColor litCol) {
    auto* b = new Button(r, ctx, Button::Mode::Toggle, p, 1.0, text, fontSize, litCol);
    add(b);
    return b;
}
PowerButton* UiBuilder::power(int p, double cx, double cy, double d, CColor litCol) {
    auto* b = new PowerButton(CRect(cx - d / 2, cy - d / 2, cx + d / 2, cy + d / 2), ctx, p, litCol);
    add(b);
    return b;
}
Button* UiBuilder::select(int p, double target, const CRect& r, const std::string& text, double fontSize, CColor litCol) {
    auto* b = new Button(r, ctx, Button::Mode::Select, p, target, text, fontSize, litCol);
    add(b);
    return b;
}
Button* UiBuilder::action(int id, const CRect& r, const std::string& text, double fontSize, CColor litCol) {
    auto* b = new Button(r, ctx, Button::Mode::Action, id, 0.0, text, fontSize, litCol);
    add(b);
    return b;
}
Meter* UiBuilder::meter(int slot, const CRect& r, MeterStyle st) {
    auto* m = new Meter(r, ctx, slot, st);
    add(m);
    return m;
}
void UiBuilder::meterScale(const CRect& mr, MeterStyle st, const std::vector<double>& marks, bool rightSide, double size) {
    const CRect r(rightSide ? mr.right + 4 : mr.left - 44, mr.top - 10, rightSide ? mr.right + 44 : mr.left - 4, mr.bottom + 10);
    paint(r, [=](CDrawContext* c, const CRect& rr) {
        const CRect in = CRect(mr).inset(3, 3);
        for (double m : marks) {
            double f = st.reduction ? m / st.dbMax : (m - st.dbMin) / (st.dbMax - st.dbMin);
            f = std::clamp(f, 0.0, 1.0);
            const double y = st.reduction ? in.top + f * in.getHeight() : in.bottom - f * in.getHeight();
            char b[16];
            std::snprintf(b, sizeof b, st.reduction ? "%.0f" : (m > 0 ? "+%.0f" : "%.0f"), st.reduction && m != 0.0 ? -m : m);
            plainText(c, CRect(rr.left, y - 8, rr.right, y + 8), b, size, col::dim, rightSide ? kLeftText : kRightText, false);
        }
    });
}
Fader* UiBuilder::fader(int p, const CRect& r, FaderStyle st) {
    auto* f = new Fader(r, ctx, p, st);
    add(f);
    return f;
}

NeedleMeter* UiBuilder::needle(int slot, const CRect& r, NeedleStyle st) {
    auto* m = new NeedleMeter(r, ctx, slot, std::move(st));
    add(m);
    return m;
}
Readout* UiBuilder::readout(const CRect& r, std::function<std::string(UiContext&)> fn, double size, CColor c, bool box) {
    auto* v = new Readout(r, ctx, std::move(fn), size, c, box);
    add(v);
    return v;
}
LiveView* UiBuilder::live(const CRect& r, LiveView::DrawFn draw, LiveView::KeyFn key) {
    auto* v = new LiveView(r, ctx, std::move(draw), std::move(key));
    add(v);
    return v;
}
void UiBuilder::stepLabels(int p, double cx, double cy, double radius, double size, double sweep0, double sweep1) {
    const Param& pr = ctx.info().params[static_cast<std::size_t>(p)];
    const int n = static_cast<int>(pr.items.size());
    for (int i = 0; i < n; ++i) {
        const double deg = sweep0 + (sweep1 - sweep0) * i / std::max(1, n - 1);
        const CPoint t = polar(CPoint(cx, cy), radius, deg);
        const double w = size * 0.62 * static_cast<double>(pr.items[static_cast<std::size_t>(i)].size()) + 8;
        const double x0 = deg < -20 ? t.x - w : (deg > 20 ? t.x : t.x - w / 2);
        label(CRect(x0, t.y - size * 0.7, x0 + w, t.y + size * 0.7), pr.items[static_cast<std::size_t>(i)], size, col::label,
              deg < -20 ? kRightText : (deg > 20 ? kLeftText : kCenterText));
    }
}

void UiBuilder::stepper(int p, const CRect& r, double size) {
    valueBox(p, CRect(r.left, r.top, r.right - 30, r.bottom), size);
    const double h = r.getHeight() / 2;
    UiContext* c = &ctx;
    auto* up = new Button(CRect(r.right - 26, r.top, r.right, r.top + h - 1), ctx, Button::Mode::Local, -1, 0, "+", 14.0);
    up->onPress = [c, p] { const Param& q = c->info().params[static_cast<std::size_t>(p)]; c->set(p, std::min(1.0, c->norm(p) + 1.0 / std::max(1, q.steps()))); };
    auto* dn = new Button(CRect(r.right - 26, r.top + h + 1, r.right, r.bottom), ctx, Button::Mode::Local, -1, 0, "-", 14.0);
    dn->onPress = [c, p] { const Param& q = c->info().params[static_cast<std::size_t>(p)]; c->set(p, std::max(0.0, c->norm(p) - 1.0 / std::max(1, q.steps()))); };
    add(up);
    add(dn);
}

PresetList* UiBuilder::presets(const CRect& r, double rowH, double fontSize) {
    auto* v = new PresetList(r, ctx, rowH, fontSize);
    add(v);
    // < > step through the presets (drawn in the panel's title bar, just above the list)
    const int n = static_cast<int>(ctx.info().presets.size());
    UiContext* c = &ctx;
    auto* prev = new Button(CRect(r.right - 96, r.top - 40, r.right - 52, r.top - 12), ctx, Button::Mode::Local, -1, 0, "<", 18.0);
    prev->onPress = [c, n] { c->applyPreset(c->lastPreset <= 0 ? n - 1 : c->lastPreset - 1); };
    auto* next = new Button(CRect(r.right - 44, r.top - 40, r.right, r.top - 12), ctx, Button::Mode::Local, -1, 0, ">", 18.0);
    next->onPress = [c, n] { c->applyPreset(c->lastPreset < 0 || c->lastPreset >= n - 1 ? 0 : c->lastPreset + 1); };
    add(prev);
    add(next);
    return v;
}

namespace {
// [ name  v ]: click for the full preset list (a menu)
class PresetBox : public RackView {
public:
    PresetBox(const CRect& r, UiContext& ctx, double size) : RackView(r, ctx), size_(size) {}
    std::string name() const {
        const auto& pr = ctx_.info().presets;
        if (ctx_.lastPreset >= 0 && ctx_.lastPreset < static_cast<int>(pr.size())) return pr[static_cast<std::size_t>(ctx_.lastPreset)].name;
        return "--";
    }
    bool tick() override { return name() != shown_; }
    void draw(CDrawContext* c) override {
        shown_ = name();
        const CRect r = getViewSize();
        recess(c, r, 5.0);
        glowText(c, CRect(r.left + 10, r.top, r.right - 30, r.bottom), shown_, size_, col::cyan);
        // drop-down arrow
        const double cx = r.right - 17, cy = r.getCenter().y;
        if (auto path = owned(c->createGraphicsPath())) {
            path->beginSubpath(CPoint(cx - 6, cy - 3));
            path->addLine(CPoint(cx + 6, cy - 3));
            path->addLine(CPoint(cx, cy + 4));
            path->closeSubpath();
            c->setFillColor(col::label);
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        e.consumed = true;
        CFrame* f = getFrame();
        if (!f) return;
        auto menu = makeOwned<COptionMenu>();
        const auto& pr = ctx_.info().presets;
        for (const auto& p : pr) menu->addEntry(p.name.c_str());
        UiContext* c = &ctx_;
        CPoint where(getViewSize().left, getViewSize().bottom);
        localToFrame(where);
        menu->popup(f, where, [c](COptionMenu* m) { c->applyPreset(m->getLastResult()); });
    }
private:
    double size_;
    std::string shown_;
};

// play / pause / rewind symbols on top of a button
void transportIcon(CDrawContext* c, const CRect& r, int kind, const CColor& k) {
    c->setDrawMode(kAntiAliasing | kNonIntegralMode);
    const CPoint ce = r.getCenter();
    const double s = std::min(r.getWidth(), r.getHeight()) * 0.26;
    c->setFillColor(k);
    if (kind == 1) {
        if (auto path = owned(c->createGraphicsPath())) {
            path->beginSubpath(CPoint(ce.x - s * 0.8, ce.y - s));
            path->addLine(CPoint(ce.x + s, ce.y));
            path->addLine(CPoint(ce.x - s * 0.8, ce.y + s));
            path->closeSubpath();
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
        }
    } else {
        c->drawRect(CRect(ce.x - s * 0.8, ce.y - s, ce.x - s * 0.25, ce.y + s), kDrawFilled);
        c->drawRect(CRect(ce.x + s * 0.25, ce.y - s, ce.x + s * 0.8, ce.y + s), kDrawFilled);
    }
}

std::string clock(double sec) {
    const int t = static_cast<int>(std::max(0.0, sec));
    char b[16];
    std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
    return b;
}
} // namespace

void UiBuilder::presetBar(const CRect& r, double fontSize) {
    const int n = static_cast<int>(ctx.info().presets.size());
    UiContext* c = &ctx;
    const double h = r.getHeight();
    auto* prev = new Button(CRect(r.left, r.top, r.left + h, r.bottom), ctx, Button::Mode::Local, -1, 0, "<", 18.0);
    prev->onPress = [c, n] { c->applyPreset(c->lastPreset <= 0 ? n - 1 : c->lastPreset - 1); };
    add(new PresetBox(CRect(r.left + h + 6, r.top, r.right - h - 6, r.bottom), ctx, fontSize));
    auto* next = new Button(CRect(r.right - h, r.top, r.right, r.bottom), ctx, Button::Mode::Local, -1, 0, ">", 18.0);
    next->onPress = [c, n] { c->applyPreset(c->lastPreset < 0 || c->lastPreset >= n - 1 ? 0 : c->lastPreset + 1); };
    add(prev);
    add(next);
}

void UiBuilder::studioBar(const CRect& r) {
    UiContext* c = &ctx;
    const double y0 = r.top, y1 = r.bottom, H = r.getHeight();
    const double W = r.getWidth();
    // proportions follow the plates' bottom bar
    double x = r.left;
    auto at = [&](double w) { const CRect q(x, y0, x + w, y1); x += w; return q; };
    label(at(W * 0.055), "PRESET:", 14.0, col::label, kLeftText);
    presetBar(at(W * 0.215), 14.5);
    x += W * 0.012;
    auto* save = new Button(at(W * 0.058), ctx, Button::Mode::Local, -1, 0, "SAVE", 14.0);
    save->onPress = [c] { c->savePresetFile(); };
    add(save);
    x += W * 0.008;
    auto* load = new Button(at(W * 0.058), ctx, Button::Mode::Local, -1, 0, "LOAD", 14.0);
    load->onPress = [c] { c->loadPresetFile(); };
    add(load);
    x += W * 0.008;
    auto* ab = new Button(at(W * 0.052), ctx, Button::Mode::Local, -1, 0, "A / B", 14.0, col::amber);
    ab->onPress = [c] { c->abToggle(); };
    ab->litWhen = [c] { return c->abSide == 1; };
    add(ab);
    // divider
    x += W * 0.014;
    paint(CRect(x - W * 0.007 - 1, y0 + 4, x - W * 0.007 + 1, y1 - 4), [](CDrawContext* d, const CRect& q) {
        d->setFillColor(col::titanium);
        d->drawRect(q, kDrawFilled);
    });
    auto* la = new Button(at(W * 0.088), ctx, Button::Mode::Local, -1, 0, "LOAD AUDIO", 14.0);
    la->onPress = [c] { c->loadAudio(); };
    add(la);
    x += W * 0.008;
    const CRect playR = at(H * 1.15);
    auto* play = new Button(playR, ctx, Button::Mode::Local, -1, 0, "", 14.0, col::cyan);
    play->onPress = [c] { c->transport(1); };
    play->litWhen = [c] { return c->tele(Telemetry::kAudPlaySlot) > 0.5f; };
    add(play);
    paint(playR, [](CDrawContext* d, const CRect& q) { transportIcon(d, q, 1, col::label); });
    x += W * 0.006;
    const CRect pauseR = at(H * 1.15);
    auto* pause = new Button(pauseR, ctx, Button::Mode::Local, -1, 0, "", 14.0, col::amber);
    pause->onPress = [c] { c->transport(0); };
    pause->litWhen = [c] { return c->tele(Telemetry::kAudLenSlot) > 0.0f && c->tele(Telemetry::kAudPlaySlot) < 0.5f; };
    add(pause);
    paint(pauseR, [](CDrawContext* d, const CRect& q) { transportIcon(d, q, 0, col::label); });
    x += W * 0.008;
    // file / export status
    const double statusW = r.right - x - W * 0.27;
    readout(at(statusW), [](UiContext& u) {
        const std::string st = u.statusText();
        if (!st.empty()) return st;
        const float len = u.tele(Telemetry::kAudLenSlot);
        if (len <= 0.0f) return std::string("no audio loaded");
        std::string n = u.audioName();
        if (n.size() > 22) n = n.substr(0, 20) + "..";
        return n + "  " + clock(u.tele(Telemetry::kAudPosSlot)) + " / " + clock(len);
    }, 13.0, col::label, true);
    x += W * 0.01;
    auto* reset = new Button(at(W * 0.115), ctx, Button::Mode::Local, -1, 0, "RESET THIS SUITE", 13.5, col::amber);
    reset->onPress = [c] { c->resetAll(); };
    add(reset);
    x += W * 0.01;
    auto* ex = new Button(CRect(x, y0, r.right, y1), ctx, Button::Mode::Local, -1, 0, "MASTER / STEM EXPORT", 13.5, col::amber);
    ex->onPress = [c, ex] {
        CFrame* f = ex->getFrame();
        if (!f) return;
        auto menu = makeOwned<COptionMenu>();
        menu->addEntry("Export master (processed file)");
        menu->addEntry("Export master + delta stem (what the plugin changed)");
        CPoint where(ex->getViewSize().left, ex->getViewSize().top);
        ex->localToFrame(where);
        menu->popup(f, where, [c](COptionMenu* m) {
            if (m->getLastResult() >= 0) c->exportAudio(m->getLastResult() == 1);
        });
    };
    add(ex);
}

namespace {
class HelpPage : public RackView {
public:
    HelpPage(const CRect& r, UiContext& ctx) : RackView(r, ctx) { setVisible(false); }
    bool tick() override {
        if (ctx_.helpShown != isVisible()) {
            setVisible(ctx_.helpShown);
            setMouseEnabled(ctx_.helpShown);
            return true;
        }
        return false;
    }
    void draw(CDrawContext* c) override {
        const CRect r = getViewSize();
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        c->setFillColor(CColor(8, 10, 13, 236));
        if (auto p = owned(c->createRoundRectGraphicsPath(r, 14.0))) {
            c->drawGraphicsPath(p, CDrawContext::kPathFilled);
            c->setFrameColor(col::cyan);
            c->setLineWidth(2.0);
            c->drawGraphicsPath(p, CDrawContext::kPathStroked);
        }
        glowText(c, CRect(r.left + 40, r.top + 22, r.right - 40, r.top + 62), ctx_.info().name + "  -  HELP", 28.0, col::cyan, kLeftText);
        std::vector<std::string> lines = ctx_.info().help;
        if (lines.empty()) lines = {"Every knob: drag up / down (hold SHIFT for fine), mouse wheel, double-click = default.",
                                    "The full guide for every control is in the HEM Elite Rack manual."};
        lines.push_back("");
        lines.push_back("Knobs: drag up / down (SHIFT = fine), mouse wheel steps, double-click = default.  Value boxes drag the same way.");
        lines.push_back("Click anywhere on this page to close it.");
        double y = r.top + 80;
        const double lh = std::min(30.0, (r.getHeight() - 110.0) / std::max<std::size_t>(1, lines.size()));
        for (const auto& l : lines) {
            const bool head = !l.empty() && l.back() == ':';
            plainText(c, CRect(r.left + 44, y, r.right - 44, y + lh), l, head ? 17.0 : 15.5, head ? col::amber : col::label, kLeftText, head);
            y += lh;
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        ctx_.helpShown = false;
        e.consumed = true;
    }
};
} // namespace

void UiBuilder::toolBar(const CRect& r) {
    UiContext* c = &ctx;
    const double gap = 10.0, w = (r.getWidth() - 3 * gap) / 4.0;
    const char* names[4] = {"UNDO", "REDO", "SIZE", "HELP"};
    for (int i = 0; i < 4; ++i) {
        auto* bt = new Button(CRect(r.left + i * (w + gap), r.top, r.left + i * (w + gap) + w, r.bottom), ctx, Button::Mode::Local, -1, 0, names[i], 14.0,
                              i == 3 ? col::cyan : col::amber);
        switch (i) {
        case 0: bt->onPress = [c] { c->undo(); }; break;
        case 1: bt->onPress = [c] { c->redo(); }; break;
        case 2: bt->onPress = [c] { c->cycleSize(); }; break;
        default: bt->onPress = [c] { c->helpShown = !c->helpShown; }; bt->litWhen = [c] { return c->helpShown; }; break;
        }
        add(bt);
    }
}

void UiBuilder::helpPage() { add(new HelpPage(CRect(kPlateX0 + 40, kPlateY0 + 130, kPlateX1 - 40, y1() - 30), ctx)); }

} // namespace hem::rack
