// HEM CounterWave Plugins - shared faceplate controls (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HemViews.h"

#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cgraphicspath.h"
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
    if (strip_) drawFrame(ctx, strip_, frames_, static_cast<int>(std::lround(pos * static_cast<double>(frames_ - 1))), r);
    const CPoint c = r.getCenter();
    if (arcW_ > 0.0 || ptrW_ > 0.0) ctx->setDrawMode(kAntiAliasing | kNonIntegralMode); // live-drawn arc and pointer
    if (arcRadius_ > 0.0 && arcW_ <= 0.0) {
        // amber value arc just outside the cap (the plate's own ring stays as the scale)
        if (v > 0.0f) {
            drawArcLine(ctx, c, arcRadius_, sweep0_, deg, 4.0, CColor(255, 140, 0, 70));
            drawArcLine(ctx, c, arcRadius_, sweep0_, deg, 1.6, kAmber);
        }
    } else if (arcRadius_ > 0.0) {
        // glowing arc in the knob's well, from arcFrom to the value
        const double from = sweep0_ + (sweep1_ - sweep0_) * std::clamp(static_cast<double>(arcFrom_), 0.0, 1.0);
        const double a0 = std::min(from, deg), a1 = std::max(from, deg);
        if (a1 - a0 > 0.5) {
            const CColor& k = arcCol_;
            drawArcLine(ctx, c, arcRadius_, a0, a1, arcW_ * 3.2, CColor(k.red, k.green, k.blue, 40));
            drawArcLine(ctx, c, arcRadius_, a0, a1, arcW_ * 1.9, CColor(k.red, k.green, k.blue, 90));
            drawArcLine(ctx, c, arcRadius_, a0, a1, arcW_, k);
            drawArcLine(ctx, c, arcRadius_, a0, a1, std::max(0.8, arcW_ * 0.35),
                        CColor(static_cast<uint8_t>(std::min(255, k.red + 120)), static_cast<uint8_t>(std::min(255, k.green + 60)),
                               static_cast<uint8_t>(std::min(255, k.blue + 60)), 200));
        }
    }
    if (ptrW_ > 0.0 && ptrR1_ > ptrR0_) {
        const CPoint p0 = polar(c, ptrR0_, deg), p1 = polar(c, ptrR1_, deg);
        ctx->setLineStyle(kLineSolid);
        ctx->setFrameColor(CColor(ptrCol_.red, ptrCol_.green, ptrCol_.blue, 70));
        ctx->setLineWidth(ptrW_ * 2.6);
        ctx->drawLine(p0, p1);
        ctx->setFrameColor(ptrCol_);
        ctx->setLineWidth(ptrW_);
        ctx->drawLine(p0, p1);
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


// ------------------------------------------------------------------------------------------------ VFader
VFader::VFader(const CRect& r, IControlListener* l, int32_t controlTag, CBitmap* cap, float defaultValue, const CColor& glow)
    : CControl(r, l, controlTag), cap_(cap), default_(defaultValue), glow_(glow) {
    setDefaultValue(defaultValue);
    setWantsFocus(false);
    yTop_ = r.top;
    yBottom_ = r.bottom;
    yMid_ = r.getCenter().y;
    cx_ = r.getCenter().x;
    slotBottom_ = r.bottom;
}

double VFader::rowOf(float v) const {
    const double c = std::clamp(static_cast<double>(v), 0.0, 1.0);
    return c >= 0.5 ? yMid_ + (yTop_ - yMid_) * (c - 0.5) * 2.0 : yMid_ + (yBottom_ - yMid_) * (0.5 - c) * 2.0;
}

float VFader::valueAtRow(double y) const {
    double v = 0.0;
    if (y <= yMid_) v = 0.5 + 0.5 * (yMid_ - y) / std::max(1.0, yMid_ - yTop_);
    else v = 0.5 - 0.5 * (y - yMid_) / std::max(1.0, yBottom_ - yMid_);
    return static_cast<float>(std::clamp(v, 0.0, 1.0));
}

void VFader::draw(CDrawContext* ctx) {
    const double y = rowOf(getValueNormalized());
    // glowing fill from the slot bottom up to the cap (like the faceplate)
    const double half = slotW_ / 2.0;
    if (slotBottom_ - y > 1.0) {
        ctx->setFillColor(CColor(glow_.red, glow_.green, glow_.blue, 22));
        ctx->drawRect(CRect(cx_ - half - 5.0, y, cx_ + half + 5.0, slotBottom_ + 3.0), kDrawFilled);
        ctx->setFillColor(CColor(glow_.red, glow_.green, glow_.blue, 45));
        ctx->drawRect(CRect(cx_ - half - 2.0, y, cx_ + half + 2.0, slotBottom_ + 1.5), kDrawFilled);
        ctx->setFillColor(CColor(glow_.red, glow_.green, glow_.blue, 200));
        ctx->drawRect(CRect(cx_ - half + 1.5, y, cx_ + half - 1.5, slotBottom_ - 1.5), kDrawFilled);
        ctx->setFillColor(CColor(static_cast<uint8_t>(std::min(255, glow_.red + 90)), static_cast<uint8_t>(std::min(255, glow_.green + 40)),
                                 static_cast<uint8_t>(std::min(255, glow_.blue + 60)), 160));
        ctx->drawRect(CRect(cx_ - 1.5, y, cx_ + 1.5, slotBottom_ - 3.0), kDrawFilled);
    }
    if (cap_) {
        const double w = cap_->getWidth(), h = cap_->getHeight();
        cap_->draw(ctx, CRect(cx_ - w / 2.0, y - h / 2.0 + capDy_, cx_ + w / 2.0, y + h / 2.0 + capDy_));
    }
    setDirty(false);
}

void VFader::onMouseDownEvent(MouseDownEvent& e) {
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
    const double y = rowOf(getValueNormalized());
    const double capH = cap_ ? cap_->getHeight() * 0.5 : 20.0;
    dragging_ = true;
    fine_ = e.modifiers.has(ModifierKey::Shift);
    fineStartY_ = e.mousePosition.y;
    fineStartV_ = getValueNormalized();
    beginEdit();
    if (std::abs(e.mousePosition.y - y) <= capH * 0.6 || fine_) {
        grab_ = e.mousePosition.y - y; // grabbed the cap: no jump
    } else {
        grab_ = 0.0; // clicked the slot: jump there
        setValueNormalized(valueAtRow(e.mousePosition.y));
        valueChanged();
        invalid();
    }
    if (readout_) readout_(this);
    e.consumed = true;
}

void VFader::onMouseMoveEvent(MouseMoveEvent& e) {
    if (!dragging_) return;
    float v = 0.0f;
    if (fine_) v = std::clamp(fineStartV_ + static_cast<float>((fineStartY_ - e.mousePosition.y) / 1200.0), 0.0f, 1.0f);
    else v = valueAtRow(e.mousePosition.y - grab_);
    if (v != getValueNormalized()) {
        setValueNormalized(v);
        valueChanged();
        invalid();
        if (readout_) readout_(this);
    }
    e.consumed = true;
}

void VFader::onMouseUpEvent(MouseUpEvent& e) {
    if (!dragging_) return;
    dragging_ = false;
    endEdit();
    e.consumed = true;
}

void VFader::onMouseCancelEvent(MouseCancelEvent& e) {
    if (dragging_) {
        dragging_ = false;
        endEdit();
    }
    e.consumed = true;
}

void VFader::onMouseWheelEvent(MouseWheelEvent& e) {
    const float step = e.modifiers.has(ModifierKey::Shift) ? 0.1f / 24.0f : 0.5f / 24.0f; // 0.1 / 0.5 dB on a +-12 dB fader
    const float v = std::clamp(getValueNormalized() + (e.deltaY > 0 ? step : -step), 0.0f, 1.0f);
    beginEdit();
    setValueNormalized(v);
    valueChanged();
    endEdit();
    invalid();
    if (readout_) readout_(this);
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ SelectButton
SelectButton::SelectButton(const CRect& r, IControlListener* l, int32_t controlTag, CBitmap* frames2, Mode mode, float target, bool invertLamp)
    : CControl(r, l, controlTag), bmp_(frames2), mode_(mode), target_(target), invert_(invertLamp) {
    setWantsFocus(false);
}

bool SelectButton::lit() const {
    if (mode_ == Mode::Exact) return std::abs(getValueNormalized() - target_) < 0.02f;
    const bool on = getValueNormalized() > 0.5f;
    if (mode_ == Mode::Select) return on == (target_ > 0.5f);
    return on != invert_;
}

void SelectButton::draw(CDrawContext* ctx) {
    drawFrame(ctx, bmp_, 2, lit() ? 1 : 0, getViewSize());
    setDirty(false);
}

void SelectButton::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    const float v = mode_ != Mode::Toggle ? target_ : (getValueNormalized() > 0.5f ? 0.0f : 1.0f);
    beginEdit();
    setValueNormalized(v);
    valueChanged();
    endEdit();
    invalid();
    e.consumed = true;
}

// ------------------------------------------------------------------------------------------------ HotSpot
void HotSpot::draw(CDrawContext* ctx) {
    if (pressed_ || lit_) {
        CRect r = getViewSize();
        r.inset(1.5, 1.5);
        ctx->setDrawMode(kAntiAliasing);
        auto path = owned(ctx->createGraphicsPath());
        if (path) {
            path->addRoundRect(r, radius_);
            ctx->setLineWidth(pressed_ ? 2.5 : 1.6);
            ctx->setFrameColor(CColor(0, 240, 255, pressed_ ? 230 : 170));
            ctx->drawGraphicsPath(path, CDrawContext::kPathStroked);
            if (pressed_) {
                ctx->setFillColor(CColor(0, 240, 255, 40));
                ctx->drawGraphicsPath(path, CDrawContext::kPathFilled);
            }
        }
    }
    setDirty(false);
}

void HotSpot::onMouseDownEvent(MouseDownEvent& e) {
    if (!e.buttonState.isLeft()) return;
    pressed_ = true;
    invalid();
    if (onPress_) onPress_();
    e.consumed = true;
}

void HotSpot::onMouseUpEvent(MouseUpEvent& e) {
    if (pressed_) {
        pressed_ = false;
        invalid();
    }
    e.consumed = true;
}

void HotSpot::onMouseCancelEvent(MouseCancelEvent& e) {
    if (pressed_) {
        pressed_ = false;
        invalid();
    }
    e.consumed = true;
}

void drawGlowText(CDrawContext* ctx, const CRect& r, const char* text, double size, const CColor& col, CHoriTxtAlign align) {
    ctx->setFont(font(size));
    ctx->setFontColor(CColor(col.red, col.green, col.blue, 50));
    for (const CPoint d : {CPoint(-1, 0), CPoint(1, 0), CPoint(0, -1), CPoint(0, 1)}) {
        CRect g = r;
        g.offset(d.x, d.y);
        ctx->drawString(text, g, align, true);
    }
    ctx->setFontColor(col);
    ctx->drawString(text, r, align, true);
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
