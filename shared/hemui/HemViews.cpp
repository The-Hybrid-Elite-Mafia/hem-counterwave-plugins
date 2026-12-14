// HEM CounterWave Plugins - shared faceplate controls (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HemViews.h"

#include "vstgui/lib/cfont.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace VSTGUI;

namespace hem::ui {

SharedPointer<CFontDesc> font(double size, bool bold) {
#if defined(_WIN32)
    const char* family = "Arial";
#elif defined(__APPLE__)
    const char* family = "Helvetica Neue";
#else
    const char* family = "Liberation Sans";
#endif
    return makeOwned<CFontDesc>(family, size, bold ? kBoldFace : kNormalFace);
}

namespace {
constexpr double kStartDeg = -135.0, kEndDeg = 135.0; // knob travel, 0 = 12 o'clock, clockwise positive

CPoint polar(const CPoint& c, double r, double degFromTop) {
    const double a = (degFromTop - 90.0) * std::numbers::pi / 180.0;
    return CPoint(c.x + r * std::cos(a), c.y + r * std::sin(a));
}

void drawArcLine(CDrawContext* ctx, const CPoint& c, double r, double d0, double d1, double width, const CColor& col) {
    if (d1 <= d0) return;
    CDrawContext::LineList lines;
    const int steps = std::max(2, static_cast<int>((d1 - d0) / 3.0));
    CPoint prev = polar(c, r, d0);
    for (int i = 1; i <= steps; ++i) {
        const CPoint p = polar(c, r, d0 + (d1 - d0) * i / steps);
        lines.emplace_back(prev, p);
        prev = p;
    }
    ctx->setLineWidth(width);
    ctx->setLineStyle(kLineSolid);
    ctx->setFrameColor(col);
    ctx->drawLines(lines);
}

void drawFrame(CDrawContext* ctx, CBitmap* strip, int frames, int index, const CRect& dest, float alpha = 1.0f) {
    if (!strip || frames <= 0) return;
    const CCoord fh = strip->getHeight() / frames;
    index = std::clamp(index, 0, frames - 1);
    strip->draw(ctx, dest, CPoint(0, fh * index), alpha);
}
} // namespace

// ------------------------------------------------------------------------------------------------ FilmKnob
FilmKnob::FilmKnob(const CRect& r, IControlListener* l, int32_t controlTag, CBitmap* strip, int frames, float defaultValue)
    : CControl(r, l, controlTag), strip_(strip), frames_(frames), default_(defaultValue) {
    setDefaultValue(defaultValue);
    setWantsFocus(false);
}

void FilmKnob::draw(CDrawContext* ctx) {
    const CRect r = getViewSize();
    const float v = std::clamp(getValueNormalized(), 0.0f, 1.0f);
    const double deg = sweep0_ + (sweep1_ - sweep0_) * v;
    const double pos = std::clamp((deg - kStartDeg) / (kEndDeg - kStartDeg), 0.0, 1.0);
    drawFrame(ctx, strip_, frames_, static_cast<int>(std::lround(pos * static_cast<double>(frames_ - 1))), r);
    // amber value arc just outside the cap (the plate's own ring stays as the scale)
    if (arcRadius_ > 0.0 && v > 0.0f) {
        const CPoint c = r.getCenter();
        drawArcLine(ctx, c, arcRadius_, sweep0_, deg, 4.0, CColor(255, 140, 0, 70));
        drawArcLine(ctx, c, arcRadius_, sweep0_, deg, 1.6, kAmber);
    }
    setDirty(false);
}

void FilmKnob::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    if (e.clickCount == 2) {
        beginEdit();
        setValueNormalized(default_);
        valueChanged();
        endEdit();
        invalid();
        if (readout_) readout_(this);
        e.consumed = true;
        return;
    }
    dragging_ = true;
    startY_ = e.mousePosition.y;
    startValue_ = getValueNormalized();
    beginEdit();
    if (readout_) readout_(this);
    e.consumed = true;
}

void FilmKnob::onMouseMoveEvent(MouseMoveEvent& e) {
    if (!dragging_) return;
    const double range = e.modifiers.has(ModifierKey::Shift) ? 800.0 : 200.0;
    const float v = std::clamp(startValue_ + static_cast<float>((startY_ - e.mousePosition.y) / range), 0.0f, 1.0f);
    if (v != getValueNormalized()) {
        setValueNormalized(v);
        valueChanged();
        invalid();
        if (readout_) readout_(this);
    }
    e.consumed = true;
}

void FilmKnob::onMouseUpEvent(MouseUpEvent& e) {
    if (!dragging_) return;
    dragging_ = false;
    endEdit();
    e.consumed = true;
}

void FilmKnob::onMouseCancelEvent(MouseCancelEvent& e) {
    if (dragging_) {
        dragging_ = false;
        endEdit();
    }
    e.consumed = true;
}

void FilmKnob::onMouseWheelEvent(MouseWheelEvent& e) {
    const float step = e.modifiers.has(ModifierKey::Shift) ? 0.002f : 0.01f;
    const float v = std::clamp(getValueNormalized() + static_cast<float>(e.deltaY) * step, 0.0f, 1.0f);
    beginEdit();
    setValueNormalized(v);
    valueChanged();
    endEdit();
    invalid();
    if (readout_) readout_(this);
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ NotBuiltKnob
NotBuiltKnob::NotBuiltKnob(const CRect& r, CBitmap* strip, int frames, std::string why)
    : CView(r), strip_(strip), frames_(frames), why_(std::move(why)) {
    setTooltipText(why_.c_str());
}

void NotBuiltKnob::draw(CDrawContext* ctx) {
    const CRect r = getViewSize();
    drawFrame(ctx, strip_, frames_, 0, r, 0.45f);
    ctx->setFont(font(8.5));
    ctx->setFontColor(kAmber);
    CRect t(r.left - 10, r.getCenter().y - 6, r.right + 10, r.getCenter().y + 6);
    ctx->setFillColor(CColor(0, 0, 0, 170));
    ctx->drawRect(CRect(r.left + 6, t.top - 1, r.right - 6, t.bottom + 1), kDrawFilled);
    ctx->drawString("NOT BUILT", t, kCenterText, true);
    setDirty(false);
}

void NotBuiltKnob::onMouseDownEvent(MouseDownEvent& e) {
    if (onClick_) onClick_(why_);
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ HFader
HFader::HFader(const CRect& r, IControlListener* l, int32_t controlTag, CBitmap* handle, float defaultValue, int steps, bool bipolar)
    : CControl(r, l, controlTag), handle_(handle), default_(defaultValue), steps_(steps), bipolar_(bipolar) {
    setDefaultValue(defaultValue);
    setWantsFocus(false);
}

double HFader::handleX() const {
    const CRect r = getViewSize();
    const double hw = handle_ ? handle_->getWidth() : 20.0;
    const double x0 = r.left + hw / 2.0, x1 = r.right - hw / 2.0;
    return x0 + (x1 - x0) * std::clamp(getValueNormalized(), 0.0f, 1.0f);
}

float HFader::valueAt(double x) const {
    const CRect r = getViewSize();
    const double hw = handle_ ? handle_->getWidth() : 20.0;
    const double x0 = r.left + hw / 2.0, x1 = r.right - hw / 2.0;
    float v = static_cast<float>(std::clamp((x - x0) / std::max(1.0, x1 - x0), 0.0, 1.0));
    if (steps_ > 0) v = std::round(v * static_cast<float>(steps_)) / static_cast<float>(steps_);
    return v;
}

void HFader::draw(CDrawContext* ctx) {
    const CRect r = getViewSize();
    const double cy = r.getCenter().y;
    const double hw = handle_ ? handle_->getWidth() : 20.0;
    const double x0 = r.left + hw / 2.0, hx = handleX();
    const double from = bipolar_ ? (x0 + (r.right - hw / 2.0 - x0) * 0.5) : x0;
    if (std::abs(hx - from) > 0.5) {
        const double a = std::min(from, hx), b = std::max(from, hx);
        ctx->setFillColor(CColor(255, 140, 0, 60));
        ctx->drawRect(CRect(a, cy - 3.5, b, cy + 3.5), kDrawFilled);
        ctx->setFillColor(CColor(255, 176, 64, 230));
        ctx->drawRect(CRect(a, cy - 1.5, b, cy + 1.5), kDrawFilled);
    }
    if (handle_) handle_->draw(ctx, CRect(hx - hw / 2.0, r.top, hx + hw / 2.0, r.top + handle_->getHeight()));
    setDirty(false);
}

void HFader::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    if (e.clickCount == 2) {
        beginEdit();
        setValueNormalized(default_);
        valueChanged();
        endEdit();
        invalid();
        if (readout_) readout_(this);
        e.consumed = true;
        return;
    }
    const double hw = handle_ ? handle_->getWidth() : 20.0;
    const double hx = handleX();
    dragging_ = true;
    beginEdit();
    if (std::abs(e.mousePosition.x - hx) <= hw / 2.0) {
        grabOffset_ = e.mousePosition.x - hx; // grabbed the handle: no jump
    } else {
        grabOffset_ = 0.0; // clicked the track: jump there
        setValueNormalized(valueAt(e.mousePosition.x));
        valueChanged();
        invalid();
    }
    if (readout_) readout_(this);
    e.consumed = true;
}

void HFader::onMouseMoveEvent(MouseMoveEvent& e) {
    if (!dragging_) return;
    const float v = valueAt(e.mousePosition.x - grabOffset_);
    if (v != getValueNormalized()) {
        setValueNormalized(v);
        valueChanged();
        invalid();
        if (readout_) readout_(this);
    }
    e.consumed = true;
}

void HFader::onMouseUpEvent(MouseUpEvent& e) {
    if (!dragging_) return;
    dragging_ = false;
    endEdit();
    e.consumed = true;
}

void HFader::onMouseCancelEvent(MouseCancelEvent& e) {
    if (dragging_) {
        dragging_ = false;
        endEdit();
    }
    e.consumed = true;
}

void HFader::onMouseWheelEvent(MouseWheelEvent& e) {
    float v = getValueNormalized();
    if (steps_ > 0) v = std::clamp(v + (e.deltaY > 0 ? 1.0f : -1.0f) / static_cast<float>(steps_), 0.0f, 1.0f);
    else v = std::clamp(v + static_cast<float>(e.deltaY) * (e.modifiers.has(ModifierKey::Shift) ? 0.002f : 0.01f), 0.0f, 1.0f);
    beginEdit();
    setValueNormalized(v);
    valueChanged();
    endEdit();
    invalid();
    if (readout_) readout_(this);
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ Toggle
Toggle::Toggle(const CRect& r, IControlListener* l, int32_t controlTag, CBitmap* frames2) : CControl(r, l, controlTag), bmp_(frames2) {
    setWantsFocus(false);
}

void Toggle::draw(CDrawContext* ctx) {
    drawFrame(ctx, bmp_, 2, getValueNormalized() > 0.5f ? 1 : 0, getViewSize());
    setDirty(false);
}

void Toggle::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    beginEdit();
    setValueNormalized(getValueNormalized() > 0.5f ? 0.0f : 1.0f);
    valueChanged();
    endEdit();
    invalid();
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ LampButton
LampButton::LampButton(const CRect& r, CBitmap* frames2) : CView(r), bmp_(frames2) {}

void LampButton::setLamp(Lamp l, bool blinkPhase) {
    if (l != lamp_ || (l == Lamp::Blink && blinkPhase != phase_)) {
        lamp_ = l;
        phase_ = blinkPhase;
        invalid();
    }
}

void LampButton::draw(CDrawContext* ctx) {
    const bool lit = pressed_ || lamp_ == Lamp::On || (lamp_ == Lamp::Blink && phase_);
    CRect r = getViewSize();
    if (pressed_) r.offset(0, 1); // the cap goes down a touch
    drawFrame(ctx, bmp_, 2, lit ? 1 : 0, r);
    setDirty(false);
}

void LampButton::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    pressed_ = true;
    invalid();
    if (onPress_) onPress_(true);
    e.consumed = true;
}

void LampButton::onMouseUpEvent(MouseUpEvent& e) {
    if (!pressed_) return;
    pressed_ = false;
    invalid();
    if (onPress_) onPress_(false);
    e.consumed = true;
}

void LampButton::onMouseCancelEvent(MouseCancelEvent& e) {
    if (pressed_) {
        pressed_ = false;
        invalid();
        if (onPress_) onPress_(false);
    }
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ LED column
void drawLedColumn(CDrawContext* ctx, const CRect& r, double value, int segments, bool redIsHigh) {
    const double gap = 2.0;
    const double h = (r.getHeight() - gap * (segments - 1)) / segments;
    const int lit = static_cast<int>(std::floor(std::clamp(value, 0.0, 1.0) * segments + 1e-9));
    for (int i = 0; i < segments; ++i) {
        const double y1 = r.bottom - i * (h + gap);
        const CRect seg(r.left, y1 - h, r.right, y1);
        const double frac = (i + 0.5) / segments;
        CColor on = kCyan;
        if (redIsHigh) {
            if (frac > 0.88) on = kRed;
            else if (frac > 0.72) on = kAmber;
        }
        if (i < lit) {
            ctx->setFillColor(CColor(on.red, on.green, on.blue, 60));
            ctx->drawRect(CRect(seg.left - 1.5, seg.top - 1.5, seg.right + 1.5, seg.bottom + 1.5), kDrawFilled);
            ctx->setFillColor(on);
        } else {
            ctx->setFillColor(CColor(on.red / 6, on.green / 6, on.blue / 6, 255));
        }
        ctx->drawRect(seg, kDrawFilled);
    }
}

} // namespace hem::ui
