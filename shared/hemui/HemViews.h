// HEM CounterWave Plugins - shared faceplate controls (VSTGUI), used by every plugin editor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// The controls draw Steve's 3D-rendered faceplate parts (cut from his art by tools/hem_art.py) and add only
// what must be live: knob rotation, the amber value arc, slider glow, lamp states. Values are always the
// host parameter values: no control here holds a value of its own.
#pragma once

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"

#include <functional>
#include <string>

namespace hem::ui {

// HEM signature colours (locked design system)
inline const VSTGUI::CColor kObsidian{11, 13, 16, 255};   // #0B0D10
inline const VSTGUI::CColor kGunmetal{22, 26, 32, 255};   // #161A20
inline const VSTGUI::CColor kTitanium{42, 48, 60, 255};   // #2A303C
inline const VSTGUI::CColor kCyan{0, 240, 255, 255};      // #00F0FF
inline const VSTGUI::CColor kAmber{255, 140, 0, 255};     // #FF8C00
inline const VSTGUI::CColor kLabel{196, 201, 208, 255};
inline const VSTGUI::CColor kRed{255, 64, 48, 255};

VSTGUI::SharedPointer<VSTGUI::CFontDesc> font(double size, bool bold = true);

// Called while a control is dragged, so the editor can show "DE-NOISE 45 %" on its screen.
using ReadoutFn = std::function<void(VSTGUI::CControl*)>;

// Rotary knob: film strip of the knob cap (frames stacked vertically), vertical drag, wheel, double-click = default.
class FilmKnob : public VSTGUI::CControl {
public:
    FilmKnob(const VSTGUI::CRect& r, VSTGUI::IControlListener* l, int32_t tag, VSTGUI::CBitmap* strip, int frames, float defaultValue);
    void draw(VSTGUI::CDrawContext* ctx) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& e) override;
    void setReadout(ReadoutFn fn) { readout_ = std::move(fn); }
    void setArcRadius(double r) { arcRadius_ = r; }
    // Travel of the cap in degrees (0 = 12 o'clock, clockwise positive). Default -135..+135. The film strip must cover
    // -135..+135; a narrower sweep (a selector whose printed positions sit closer together) picks frames inside it.
    void setSweep(double startDeg, double endDeg) { sweep0_ = startDeg; sweep1_ = endDeg; }
    CLASS_METHODS(FilmKnob, CControl)
private:
    VSTGUI::SharedPointer<VSTGUI::CBitmap> strip_;
    int frames_;
    float default_;
    bool dragging_ = false;
    double startY_ = 0.0;
    float startValue_ = 0.0f;
    double arcRadius_ = 0.0;
    double sweep0_ = -135.0, sweep1_ = 135.0;
    ReadoutFn readout_;
};

// Knob that is shown but not wired because its engine does not exist yet (honest "NOT BUILT").
class NotBuiltKnob : public VSTGUI::CView {
public:
    NotBuiltKnob(const VSTGUI::CRect& r, VSTGUI::CBitmap* strip, int frames, std::string why);
    void draw(VSTGUI::CDrawContext* ctx) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void setOnClick(std::function<void(const std::string&)> fn) { onClick_ = std::move(fn); }
private:
    VSTGUI::SharedPointer<VSTGUI::CBitmap> strip_;
    int frames_;
    std::string why_;
    std::function<void(const std::string&)> onClick_;
};

// Horizontal fader: handle bitmap over the plate's own groove, amber glow from the left end to the handle.
// steps > 0 makes it a switch with steps+1 positions.
class HFader : public VSTGUI::CControl {
public:
    HFader(const VSTGUI::CRect& r, VSTGUI::IControlListener* l, int32_t tag, VSTGUI::CBitmap* handle, float defaultValue, int steps = 0,
           bool bipolar = false);
    void draw(VSTGUI::CDrawContext* ctx) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& e) override;
    void setReadout(ReadoutFn fn) { readout_ = std::move(fn); }
    CLASS_METHODS(HFader, CControl)
private:
    float valueAt(double x) const;
    double handleX() const;
    VSTGUI::SharedPointer<VSTGUI::CBitmap> handle_;
    float default_;
    int steps_;
    bool bipolar_;
    bool dragging_ = false;
    double grabOffset_ = 0.0;
    ReadoutFn readout_;
};

// Toggle switch: 2-frame bitmap (0 = lever down / off, 1 = lever up / on).
class Toggle : public VSTGUI::CControl {
public:
    Toggle(const VSTGUI::CRect& r, VSTGUI::IControlListener* l, int32_t tag, VSTGUI::CBitmap* frames2);
    void draw(VSTGUI::CDrawContext* ctx) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    CLASS_METHODS(Toggle, CControl)
private:
    VSTGUI::SharedPointer<VSTGUI::CBitmap> bmp_;
};

// Square lamp push button: 2-frame bitmap (dim, lit). The lamp shows the plugin state; pressing calls onPress.
class LampButton : public VSTGUI::CView {
public:
    enum class Lamp { Off, On, Blink };
    LampButton(const VSTGUI::CRect& r, VSTGUI::CBitmap* frames2);
    void draw(VSTGUI::CDrawContext* ctx) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
    void setLamp(Lamp l, bool blinkPhase);
    void setOnPress(std::function<void(bool down)> fn) { onPress_ = std::move(fn); }
private:
    VSTGUI::SharedPointer<VSTGUI::CBitmap> bmp_;
    Lamp lamp_ = Lamp::Off;
    bool phase_ = false, pressed_ = false;
    std::function<void(bool)> onPress_;
};

// Segmented LED column (HEM cyan, amber near the top, red at the top), value 0..1.
void drawLedColumn(VSTGUI::CDrawContext* ctx, const VSTGUI::CRect& r, double value, int segments, bool redIsHigh);

} // namespace hem::ui
