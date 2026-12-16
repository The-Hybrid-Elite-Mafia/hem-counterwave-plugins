// HEM ChannelMatrix - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChannelMatrixEditor.h"

#include "ChannelMatrixLayout.h"
#include "ChannelMatrixText.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <tuple>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::cmatrix {

namespace L = layout;

static_assert(L::kFaderMarkBottomPos == kFaderMarkBottom, "the printed fader scale and the fader law must agree");

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const CColor kCyanText{40, 240, 255, 255};
const CColor kAmberText{255, 176, 40, 255};
const CColor kRedText{255, 80, 60, 255};
constexpr double kSpritePad = 7.5; // the glow margin round every switch sprite (10 art px x 0.75)

CColor moduleColour(int m, uint8_t alpha = 255) {
    const auto& c = L::kModuleRgb[static_cast<std::size_t>(std::clamp(m, 0, kNumModules - 1))];
    return CColor(static_cast<uint8_t>(c[0]), static_cast<uint8_t>(c[1]), static_cast<uint8_t>(c[2]), alpha);
}

// Pops a menu under a view; `chosen` gets the item index (separators count as items).
void popMenu(CView* owner, const std::vector<std::string>& items, int current, std::function<void(int)> chosen) {
    CFrame* frame = owner->getFrame();
    if (!frame || items.empty()) return;
    auto menu = makeOwned<COptionMenu>(CRect(0, 0, 0, 0), nullptr, -1, nullptr, nullptr, COptionMenu::kPopupStyle | COptionMenu::kCheckStyle);
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const std::string& t = items[static_cast<std::size_t>(i)];
        if (t == "-") menu->addSeparator();
        else {
            auto* item = menu->addEntry(t.c_str());
            if (item && i == current) item->setChecked(true);
        }
    }
    CPoint where(owner->getViewSize().left, owner->getViewSize().bottom);
    owner->getParentView()->localToFrame(where);
    SharedPointer<CFrame> f = frame;
    frame->doAfterEventProcessing([menu, f, where, chosen = std::move(chosen)] {
        menu->popup(f, where, [chosen](COptionMenu* m) {
            const int r = m->getLastResult();
            if (r >= 0 && chosen) chosen(r);
        });
    });
}
} // namespace

// ================================================================================================ display views
class Readout : public CView {
public:
    Readout(const CRect& r, double size, const CColor& col) : CView(r), size_(size), col_(col) { setMouseEnabled(false); }
    void set(const std::string& t, bool dim = false) {
        if (t != text_ || dim != dim_) {
            text_ = t;
            dim_ = dim;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        CColor c = col_;
        if (dim_) c.alpha = 90;
        const CRect r = getViewSize();
        const double size = std::min(size_, r.getWidth() * 1.75 / std::max<double>(1.0, static_cast<double>(text_.size())));
        hem::ui::drawGlowText(ctx, r, text_.c_str(), std::max(7.5, size), c);
        setDirty(false);
    }
private:
    double size_;
    CColor col_;
    std::string text_;
    bool dim_ = false;
};

// Gain reduction LED column: lights from the 0 mark down to the reduction on the printed 0 .. -24 scale.
class GrMeter : public CView {
public:
    GrMeter(const CRect& r, double top, double bottom, const CColor& col, const char* tip) : CView(r), top_(top), bottom_(bottom), col_(col) {
        setMouseEnabled(false);
        setTooltipText(tip);
    }
    void set(double grDb) {
        if (std::abs(grDb - gr_) > 0.05) {
            gr_ = grDb;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        if (gr_ > 0.3) {
            const double row = top_ + std::min(gr_, 26.0) / 24.0 * (bottom_ - top_);
            const double h = (bottom_ - top_) / 12.0;
            for (int k = 0; k < 13; ++k) {
                const double y0 = top_ - 0.5 * h + k * h + 0.75, y1 = y0 + h - 1.5;
                if (0.5 * (y0 + y1) > row + 0.5 * h || y1 > r.bottom) break;
                ctx->setFillColor(CColor(col_.red, col_.green, col_.blue, 60));
                ctx->drawRect(CRect(r.left + 1.0, y0 - 1.0, r.right - 1.0, y1 + 1.0), kDrawFilled);
                ctx->setFillColor(col_);
                ctx->drawRect(CRect(r.left + 3.0, y0, r.right - 3.0, y1), kDrawFilled);
            }
        }
        setDirty(false);
    }
private:
    double top_, bottom_;
    CColor col_;
    double gr_ = 0.0;
};

// Output peak meter (two columns, L and R): the printed +18 mark is 0 dBFS, -24 is -42 dBFS. A thin line holds each
// side's highest peak until PEAK RESET; it turns red if the output went over 0 dBFS.
class OutMeter : public CView {
public:
    explicit OutMeter(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("OUTPUT peak meter, left and right (dBFS). The top mark (+18) is 0 dBFS = the loudest a file can hold. "
                       "The line above each bar holds the highest peak until PEAK RESET.");
    }
    static double rowOf(double db) { return L::kOutTopY + (-db) / 42.0 * (L::kOutBottomY - L::kOutTopY); }
    void set(double l, double r, double hl, double hr, bool listening) {
        if (std::abs(l - db_[0]) > 0.1 || std::abs(r - db_[1]) > 0.1 || hl != hold_[0] || hr != hold_[1] || listening != listen_) {
            db_ = {l, r};
            hold_ = {hl, hr};
            listen_ = listening;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double cols[2][2] = {{L::kOutCol0X0, L::kOutCol0X1}, {L::kOutCol1X0, L::kOutCol1X1}};
        for (int c = 0; c < 2; ++c) {
            const double top = std::max(r.top + 1.0, rowOf(db_[static_cast<std::size_t>(c)]));
            for (double y = r.bottom - 2.0; y > top; y -= 2.25) {
                const double segDb = -42.0 * (y - L::kOutTopY) / (L::kOutBottomY - L::kOutTopY);
                CColor col = hem::ui::kCyan;
                if (segDb > -0.1) col = CColor(255, 60, 45, 255);
                else if (segDb > -6.0) col = CColor(255, 150, 20, 255);
                ctx->setFillColor(col);
                ctx->drawRect(CRect(cols[c][0], y - 1.5, cols[c][1], y), kDrawFilled);
            }
            const double h = hold_[static_cast<std::size_t>(c)];
            if (h > -60.0) {
                const double y = std::max(r.top + 1.0, rowOf(h));
                ctx->setFillColor(h > -0.1 ? CColor(255, 60, 45, 255) : CColor(230, 250, 255, 230));
                ctx->drawRect(CRect(cols[c][0], y - 1.2, cols[c][1], y + 0.3), kDrawFilled);
            }
        }
        if (listen_) { // a LISTEN button is on: what you hear is not the finished channel
            ctx->setDrawMode(kAntiAliasing);
            ctx->setLineWidth(1.5);
            ctx->setFrameColor(CColor(255, 140, 0, 200));
            CRect f = r;
            f.inset(0.75, 0.75);
            ctx->drawRect(f, kDrawStroked);
        }
        setDirty(false);
    }
private:
    std::array<double, 2> db_{-80.0, -80.0}, hold_{-80.0, -80.0};
    bool listen_ = false;
};

// The VU needle (the scale printed on the plate follows the signal voltage, -20 .. +3 VU).
class VuNeedle : public CView {
public:
    explicit VuNeedle(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("VU: 0 VU = -18 dBFS sine (moved by VU CAL), 300 ms ballistics. VU SOURCE: IN, OUT or GR (gain reduction).");
    }
    static double angleOf(double vu) {
        const double lo = std::pow(10.0, -1.0), hi = std::pow(10.0, 3.0 / 20.0);
        const double f = (std::pow(10.0, std::clamp(vu, -22.0, 4.0) / 20.0) - lo) / (hi - lo);
        return -L::kVuSweepDeg + 2.0 * L::kVuSweepDeg * f;
    }
    void set(double vu) {
        if (std::abs(vu - vu_) > 0.02) {
            vu_ = vu;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double a = angleOf(vu_) * 3.14159265358979 / 180.0;
        const double sx = std::sin(a), cy = std::cos(a);
        const double r0 = (L::kVuPivotY - r.bottom + 1.0) / std::max(0.2, cy);
        const double r1 = L::kVuRadius + 9.0;
        const CPoint p0(L::kVuPivotX + sx * r0, L::kVuPivotY - cy * r0), p1(L::kVuPivotX + sx * r1, L::kVuPivotY - cy * r1);
        ctx->setClipRect(r);
        ctx->setDrawMode(kAntiAliasing);
        ctx->setLineWidth(2.2);
        ctx->setFrameColor(CColor(60, 40, 10, 60));
        ctx->drawLine(CPoint(p0.x + 2.0, p0.y + 1.5), CPoint(p1.x + 2.0, p1.y + 1.5));
        ctx->setLineWidth(1.4);
        ctx->setFrameColor(CColor(22, 18, 16, 255));
        ctx->drawLine(p0, p1);
        ctx->resetClipRect();
        setDirty(false);
    }
private:
    double vu_ = -30.0;
};

// MODULE ORDER: the six coloured tabs in their slots. Drag a tab onto another slot to move that module there; click a
// tab to make it the CURRENT (EXPANDed) module.
class OrderStrip : public CControl {
public:
    OrderStrip(const CRect& r, IControlListener* l, int32_t paramTag, float def, std::function<void(int)> onFocus)
        : CControl(r, l, paramTag), onFocus_(std::move(onFocus)) {
        const L::Rect slots[kNumModules] = {L::kSlot0, L::kSlot1, L::kSlot2, L::kSlot3, L::kSlot4, L::kSlot5};
        for (int i = 0; i < kNumModules; ++i) {
            slots_[static_cast<std::size_t>(i)] = rectOf(slots[i]);
            char name[32];
            std::snprintf(name, sizeof name, "tab_%d.png", i);
            tiles_[static_cast<std::size_t>(i)] = bitmap(name);
        }
        setDefaultValue(def);
        setWantsFocus(false);
        setTooltipText("MODULE ORDER: the audio flows left to right through these six. Drag a tab onto another place to move "
                       "that module there. Click a tab to make it the CURRENT module (EXPAND). The arrows move the CURRENT module.");
    }
    void setState(int focus, const std::array<bool, kNumModules>& enabled) {
        if (focus != focus_ || enabled != enabled_) {
            focus_ = focus;
            enabled_ = enabled;
            invalid();
        }
    }
    std::array<int, kNumModules> order() const { return orderFromIndex(listIndex(getValueNormalized(), kNumOrders)); }
    void draw(CDrawContext* ctx) override {
        const auto o = order();
        for (int k = 0; k < kNumModules; ++k) {
            if (dragging_ && moved_ && k == from_) continue;
            drawTile(ctx, o[static_cast<std::size_t>(k)], k, slots_[static_cast<std::size_t>(k)], 1.0f);
        }
        if (dragging_ && moved_) {
            CRect r = slots_[static_cast<std::size_t>(from_)];
            r.offset(dragX_ - grabX_, 0.0);
            drawTile(ctx, o[static_cast<std::size_t>(from_)], from_, r, 0.85f);
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        from_ = slotAt(e.mousePosition.x);
        if (from_ < 0) return;
        dragging_ = true;
        moved_ = false;
        grabX_ = dragX_ = e.mousePosition.x;
        e.consumed = true;
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!dragging_) return;
        dragX_ = e.mousePosition.x;
        if (std::abs(dragX_ - grabX_) > 4.0) moved_ = true;
        invalid();
        e.consumed = true;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        if (!dragging_) return;
        dragging_ = false;
        const auto o = order();
        if (!moved_) {
            if (onFocus_) onFocus_(o[static_cast<std::size_t>(from_)]);
        } else {
            int to = slotAt(e.mousePosition.x);
            if (to < 0) to = e.mousePosition.x < slots_[0].left ? 0 : kNumModules - 1;
            if (to != from_) {
                beginEdit();
                setValueNormalized(static_cast<float>(listNorm(indexFromOrder(moveSlot(o, from_, to)), kNumOrders)));
                valueChanged();
                endEdit();
            }
        }
        invalid();
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        dragging_ = false;
        invalid();
        e.consumed = true;
    }
    static std::array<int, kNumModules> moveSlot(std::array<int, kNumModules> o, int from, int to) {
        const int moved = o[static_cast<std::size_t>(from)];
        std::array<int, kNumModules> rest{};
        int n = 0;
        for (int k = 0; k < kNumModules; ++k)
            if (k != from) rest[static_cast<std::size_t>(n++)] = o[static_cast<std::size_t>(k)];
        n = 0;
        for (int k = 0; k < kNumModules; ++k) o[static_cast<std::size_t>(k)] = k == to ? moved : rest[static_cast<std::size_t>(n++)];
        return o;
    }
    CLASS_METHODS(OrderStrip, CControl)
private:
    int slotAt(double x) const {
        for (int k = 0; k < kNumModules; ++k)
            if (x >= slots_[static_cast<std::size_t>(k)].left - 4.0 && x <= slots_[static_cast<std::size_t>(k)].right + 4.0) return k;
        return -1;
    }
    void drawTile(CDrawContext* ctx, int mod, int pos, const CRect& r, float alpha) {
        auto& t = tiles_[static_cast<std::size_t>(mod)];
        const bool en = enabled_[static_cast<std::size_t>(mod)];
        const float a = en ? alpha : alpha * 0.4f;
        if (t) t->draw(ctx, CRect(r.left - L::kTabPad, r.top - L::kTabPad, r.left - L::kTabPad + t->getWidth(), r.top - L::kTabPad + t->getHeight()),
                       CPoint(0, 0), a);
        char label[48];
        std::snprintf(label, sizeof label, "%d  %s", pos + 1, kModuleNames[static_cast<std::size_t>(mod)]);
        ctx->setFont(hem::ui::font(11.0));
        CRect tr = r;
        tr.offset(0.8, 0.8);
        ctx->setFontColor(CColor(0, 0, 0, static_cast<uint8_t>(150 * a)));
        ctx->drawString(label, tr, kCenterText, true);
        ctx->setFontColor(CColor(255, 255, 255, static_cast<uint8_t>(240 * a)));
        ctx->drawString(label, r, kCenterText, true);
        if (mod == focus_) { // the CURRENT module: a bright bar under its tab
            ctx->setFillColor(moduleColour(mod, 90));
            ctx->drawRect(CRect(r.left + 10.0, r.bottom + 1.0, r.right - 10.0, r.bottom + 5.0), kDrawFilled);
            ctx->setFillColor(CColor(255, 255, 255, 230));
            ctx->drawRect(CRect(r.left + 14.0, r.bottom + 2.0, r.right - 14.0, r.bottom + 3.5), kDrawFilled);
        }
    }
    std::function<void(int)> onFocus_;
    std::array<CRect, kNumModules> slots_{};
    std::array<SharedPointer<CBitmap>, kNumModules> tiles_{};
    std::array<bool, kNumModules> enabled_{true, true, true, true, true, true};
    int focus_ = 0;
    bool dragging_ = false, moved_ = false;
    int from_ = -1;
    double grabX_ = 0.0, dragX_ = 0.0;
};

// A switch sprite whose glow margin overlaps its neighbours: only its body answers the mouse.
class PadButton : public hem::ui::SelectButton {
public:
    using SelectButton::SelectButton;
    bool hitTest(const CPoint& where, const Event&) override {
        CRect r = getViewSize();
        r.inset(kSpritePad, kSpritePad);
        return r.pointInside(where);
    }
};

// LINK SCOPE / EXCLUDE SIDECHAIN tick boxes (printed on the plate; the tick is drawn).
class CheckBox : public CControl {
public:
    CheckBox(const CRect& area, const CRect& box, IControlListener* l, int32_t paramTag) : CControl(area, l, paramTag), box_(box) { setWantsFocus(false); }
    void draw(CDrawContext* ctx) override {
        if (getValueNormalized() > 0.5f) {
            CRect b = box_;
            ctx->setDrawMode(kAntiAliasing);
            ctx->setFillColor(CColor(0, 240, 255, 50));
            ctx->drawRect(CRect(b.left - 1.5, b.top - 1.5, b.right + 1.5, b.bottom + 1.5), kDrawFilled);
            ctx->setLineWidth(2.0);
            ctx->setFrameColor(hem::ui::kCyan);
            ctx->drawLine(CPoint(b.left + 1.8, b.top + 5.2), CPoint(b.left + 4.2, b.bottom - 1.6));
            ctx->drawLine(CPoint(b.left + 4.2, b.bottom - 1.6), CPoint(b.right - 1.2, b.top + 1.4));
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        beginEdit();
        setValueNormalized(getValueNormalized() > 0.5f ? 0.0f : 1.0f);
        valueChanged();
        endEdit();
        invalid();
        e.consumed = true;
    }
    CLASS_METHODS(CheckBox, CControl)
private:
    CRect box_;
};

// A dropdown printed on the plate: shows its text, click opens the list.
class DropBox : public CView {
public:
    DropBox(const CRect& r, const CRect& textRect, std::function<std::vector<std::string>()> items, std::function<int()> current,
            std::function<void(int)> chosen)
        : CView(r), text_r_(textRect), items_(std::move(items)), current_(std::move(current)), chosen_(std::move(chosen)) {}
    void set(const std::string& t, const CColor& col = kCyanText) {
        if (t != text_ || col != col_) {
            text_ = t;
            col_ = col;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const double size = std::min(11.5, text_r_.getWidth() * 1.7 / std::max<double>(1.0, static_cast<double>(text_.size())));
        hem::ui::drawGlowText(ctx, text_r_, text_.c_str(), std::max(7.0, size), col_);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft() || !items_) return;
        popMenu(this, items_(), current_ ? current_() : -1, chosen_);
        e.consumed = true;
    }
private:
    CRect text_r_;
    std::function<std::vector<std::string>()> items_;
    std::function<int()> current_;
    std::function<void(int)> chosen_;
    std::string text_;
    CColor col_ = kCyanText;
};

// GROUP: which of the four link groups this channel is in (click = next group). Lit while LINK is on.
class GroupButton : public CView {
public:
    GroupButton(const CRect& r, CBitmap* frames2, std::function<void()> onPress) : CView(r), bmp_(frames2), onPress_(std::move(onPress)) {
        setTooltipText("GROUP: click to step A, B, C, D. Every ChannelMatrix with LINK on in the same group moves together.");
    }
    void set(int group, bool linkOn, int partners) {
        if (group != group_ || linkOn != on_ || partners != partners_) {
            group_ = group;
            on_ = linkOn;
            partners_ = partners;
            invalid();
        }
    }
    bool hitTest(const CPoint& where, const Event&) override {
        CRect r = getViewSize();
        r.inset(kSpritePad, kSpritePad);
        return r.pointInside(where);
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        if (bmp_) bmp_->draw(ctx, r, CPoint(0, on_ ? bmp_->getHeight() / 2.0 : 0.0), 1.0f);
        CRect in = r;
        in.inset(kSpritePad + 2.0, kSpritePad + 2.0);
        char t[24];
        std::snprintf(t, sizeof t, "GROUP %c", static_cast<char>('A' + group_));
        const CColor col = on_ ? kCyanText : CColor(200, 206, 214, 255);
        if (on_) {
            hem::ui::drawGlowText(ctx, CRect(in.left, in.top - 1.0, in.right, in.top + in.getHeight() * 0.62), t, 9.5, col);
            char p[24];
            if (partners_ > 0) std::snprintf(p, sizeof p, "+%d LINKED", partners_);
            else std::snprintf(p, sizeof p, "ALONE");
            hem::ui::drawGlowText(ctx, CRect(in.left, in.top + in.getHeight() * 0.52, in.right, in.bottom + 1.0), p, 7.5,
                                  partners_ > 0 ? kAmberText : CColor(150, 156, 164, 255));
        } else {
            hem::ui::drawGlowText(ctx, in, t, 9.5, col);
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        if (onPress_) onPress_();
        e.consumed = true;
    }
private:
    SharedPointer<CBitmap> bmp_;
    std::function<void()> onPress_;
    int group_ = 0, partners_ = 0;
    bool on_ = false;
};

// The CHANNEL LINK / COPY / EXT SIDECHAIN / GUIDE tabs: each opens its help page (lit while it is open).
class HelpTab : public CView {
public:
    HelpTab(const CRect& r, CBitmap* frames2, std::function<void()> onPress) : CView(r), bmp_(frames2), onPress_(std::move(onPress)) {}
    void setLit(bool lit) {
        if (lit != lit_) {
            lit_ = lit;
            invalid();
        }
    }
    bool hitTest(const CPoint& where, const Event&) override {
        CRect r = getViewSize();
        r.inset(kSpritePad, kSpritePad);
        return r.pointInside(where);
    }
    void draw(CDrawContext* ctx) override {
        if (bmp_) bmp_->draw(ctx, getViewSize(), CPoint(0, lit_ ? bmp_->getHeight() / 2.0 : 0.0), 1.0f);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        if (onPress_) onPress_();
        e.consumed = true;
    }
private:
    SharedPointer<CBitmap> bmp_;
    std::function<void()> onPress_;
    bool lit_ = false;
};

// The INSERT screen: what is loaded, its delay, or why it could not load. Click = the plug-in's own window.
class InsertBox : public CView {
public:
    InsertBox(const CRect& r, std::function<void()> onPress) : CView(r), onPress_(std::move(onPress)) {
        setTooltipText("INSERT: pick a VST3 effect in the list above. Click here to open its own window.");
    }
    void set(const std::string& name, const std::string& error, int latency, bool enabled) {
        if (name != name_ || error != error_ || latency != latency_ || enabled != enabled_) {
            name_ = name;
            error_ = error;
            latency_ = latency;
            enabled_ = enabled;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        CRect r = getViewSize();
        r.inset(L::kInsBoxInset + 2.0, L::kInsBoxInset + 1.0);
        const double lh = r.getHeight() / 5.0;
        const auto line = [&](int row, int rows) { return CRect(r.left, r.top + row * lh, r.right, r.top + (row + rows) * lh); };
        const CColor dim(150, 156, 164, 255);
        if (!error_.empty()) {
            hem::ui::drawGlowText(ctx, line(0, 1), "COULD NOT LOAD", 9.0, kRedText);
            const auto parts = split(error_, 22);
            for (std::size_t i = 0; i < parts.size() && i < 4; ++i) hem::ui::drawGlowText(ctx, line(1 + static_cast<int>(i), 1), parts[i].c_str(), 8.0, kAmberText);
        } else if (name_.empty()) {
            hem::ui::drawGlowText(ctx, line(1, 1), "EMPTY SLOT", 10.0, dim);
            hem::ui::drawGlowText(ctx, line(2, 1), "pick a VST3 effect", 8.0, dim);
            hem::ui::drawGlowText(ctx, line(3, 1), "in the list above", 8.0, dim);
        } else {
            const auto parts = split(name_, 16);
            const CColor c = enabled_ ? kCyanText : CColor(40, 240, 255, 110);
            for (std::size_t i = 0; i < parts.size() && i < 2; ++i)
                hem::ui::drawGlowText(ctx, line(static_cast<int>(i) + (parts.size() == 1 ? 1 : 0), 1), parts[i].c_str(), 10.5, c);
            char t[48];
            if (latency_ > 0) std::snprintf(t, sizeof t, "DELAY %d SAMPLES", latency_);
            else std::snprintf(t, sizeof t, "NO DELAY");
            hem::ui::drawGlowText(ctx, line(2, 1), enabled_ ? t : "SWITCHED OFF", 7.5, enabled_ ? dim : kAmberText);
            hem::ui::drawGlowText(ctx, line(3, 2), "CLICK = OPEN ITS WINDOW", 7.5, CColor(255, 176, 40, 220));
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        if (onPress_) onPress_();
        e.consumed = true;
    }
    static std::vector<std::string> split(const std::string& s, std::size_t width) {
        std::vector<std::string> out;
        std::string cur, word;
        const auto flushWord = [&] {
            while (word.size() > width) {
                if (!cur.empty()) {
                    out.push_back(cur);
                    cur.clear();
                }
                out.push_back(word.substr(0, width));
                word.erase(0, width);
            }
            if (word.empty()) return;
            if (cur.empty()) cur = word;
            else if (cur.size() + 1 + word.size() <= width) cur += " " + word;
            else {
                out.push_back(cur);
                cur = word;
            }
            word.clear();
        };
        for (char ch : s) {
            if (ch == ' ') flushWord();
            else word += ch;
        }
        flushWord();
        if (!cur.empty()) out.push_back(cur);
        return out;
    }
private:
    std::function<void()> onPress_;
    std::string name_, error_;
    int latency_ = 0;
    bool enabled_ = true;
};

class PresetWindow : public CView {
public:
    PresetWindow(const CRect& r, std::function<std::vector<std::string>()> names, std::function<void(int)> load)
        : CView(r), names_(std::move(names)), load_(std::move(load)) {
        setTooltipText("PRESET: click for the list. The arrows step through factory and your saved presets. A star = changed since loading.");
    }
    void set(const std::string& t) {
        if (t != text_) {
            text_ = t;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double size = std::clamp(r.getWidth() * 1.8 / std::max<double>(1.0, static_cast<double>(text_.size())), 7.5, 12.5);
        hem::ui::drawGlowText(ctx, r, text_.c_str(), size, kCyanText);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft() || !names_ || !load_) return;
        popMenu(this, names_(), current_, load_);
        e.consumed = true;
    }
    void setCurrent(int i) { current_ = i; }
private:
    std::function<std::vector<std::string>()> names_;
    std::function<void(int)> load_;
    std::string text_;
    int current_ = -1;
};

class AbLabel : public CView {
public:
    explicit AbLabel(const CRect& r) : CView(r) { setMouseEnabled(false); }
    void set(int slot) {
        if (slot != slot_) {
            slot_ = slot;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double cx = r.getCenter().x, y = r.bottom - 3.0;
        const CRect line = slot_ == 0 ? CRect(cx - 9.0, y, cx - 2.5, y + 2.0) : CRect(cx + 2.5, y, cx + 9.0, y + 2.0);
        ctx->setFillColor(CColor(0, 230, 255, 70));
        ctx->drawRect(CRect(line.left - 2, line.top - 2, line.right + 2, line.bottom + 2), kDrawFilled);
        ctx->setFillColor(kCyanText);
        ctx->drawRect(line, kDrawFilled);
        setDirty(false);
    }
private:
    int slot_ = 0;
};

class HelpOverlay : public CView {
public:
    HelpOverlay(const CRect& r, std::function<void()> onClose) : CView(r), onClose_(std::move(onClose)) { setVisible(false); }
    void setPage(HelpPage p) {
        page_ = p;
        setVisible(p != HelpPage::None);
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        ctx->setFillColor(CColor(8, 10, 13, 248));
        ctx->drawRect(r, kDrawFilled);
        ctx->setFrameColor(CColor(0, 240, 255, 160));
        ctx->setLineWidth(1.5);
        CRect f = r;
        f.inset(6, 6);
        ctx->drawRect(f, kDrawStroked);
        struct Line { const char* key; const char* text; };
        static const Line guide[] = {
            {"SIGNAL FLOW", "INPUT fader, then the six modules left to right in the coloured tabs, then WIDTH, LIMITER and the OUTPUT fader."},
            {"", "Drag a tab to change the order. Click a tab (or its EXPAND button) to make it the CURRENT module; the arrows move it."},
            {"EVERY MODULE", "Power button = ENABLE (lit = working). STEREO / DUAL / M/S: STEREO = both sides together, DUAL = left and right"},
            {"", "dynamics listen on their own, M/S = works on the middle and the sides. DUAL is only for the dynamics modules."},
            {"PRE", "SATURATION amount and type (ODD, EVEN, DENSE, EXTREME). HP / LP filters (fully left / right = OFF), SLOPE, RESO, LOW BUMP."},
            {"EQ", "Four bands: FREQ, GAIN, Q. LOW / HIGH = SHELF or BELL. LOW-MID / HIGH-MID = WIDE, NARROW or PARAM (your Q)."},
            {"DUAL DYNAMICS", "Two bands (BAND 1 lows, BAND 2 highs): COMP, EXPAND or LIMIT at THRESH, then OUTPUT. Headphones = hear only that band."},
            {"COMPRESSOR", "THRESH, RATIO, ATTACK, RELEASE, MIX (parallel), OUTPUT. CHARACTER: VCA tight, FET fast and bitey, OPT smooth,"},
            {"", "SOFT gentle. SIDECHAIN FILTER (LOW SHELF, BELL, HP + FREQ, Q) shapes what it listens to; headphones = hear that."},
            {"GATE", "GATE or EXPAND. THRESH opens it, CLOSE (lower) shuts it, FLOOR = how far down it goes. SC HP / LP filter what it hears."},
            {"INSERT", "Any VST3 effect you own, inside the strip. DRY/WET + MIX blends it. SIDECHAIN MAIN / EXT. Headphones = hear what it adds."},
            {"MASTER", "WIDTH (100 % = as is), MONITOR (STEREO, MONO, L, R, M, S: listening only), LIMITER (-0.3 dBFS), polarity flip,"},
            {"", "INPUT / OUTPUT faders, output meter (top mark = 0 dBFS), VU (IN / OUT / GR, VU CAL), MASTER BYPASS (lit = processing)."},
            {"PRESETS", "Arrows step, click the name for the list, SAVE stores yours, A/B compares two settings, UNDO / REDO 64 steps."},
            {"", "Knobs: drag, double-click = default, Shift = fine, mouse wheel. The tabs at the bottom open more help pages."},
        };
        static const Line link[] = {
            {"CHANNEL LINK", "Ties several ChannelMatrix channels together (CH numbers count up as you open them in your project)."},
            {"OFF / LINK", "LINK on = this channel joins its GROUP. Turn a knob here and every linked channel in that group follows."},
            {"GROUP", "Click to step A, B, C, D. Only channels in the same group follow each other. It shows how many are linked."},
            {"LINK SCOPE", "Which modules follow: ALL, or tick EQ, DYN (dual dynamics), GATE, COMP, INSERT. PRE and MASTER need ALL."},
            {"EXCLUDE SC", "Side-chain settings (key filters, SC FREQ / Q, EXT) stay separate on every channel."},
            {"FOCUS", "CURRENT = only the CURRENT (EXPANDed) module links. ALL = everything inside LINK SCOPE links."},
            {"EXAMPLE", "Three banjo mics: LINK on, GROUP A, scope COMP, FOCUS ALL. One compressor move sets all three."},
        };
        static const Line copy[] = {
            {"COPY", "Copies settings from one ChannelMatrix channel to another, once (it does not keep them linked)."},
            {"FROM / TO", "Pick the channel numbers. This channel is shown in amber. Then press COPY."},
            {"WHAT IS COPIED", "The LINK SCOPE ticks and FOCUS of THIS channel decide which settings are copied (ALL = everything)."},
            {"UNDO", "The channel that received the copy can UNDO it with its own UNDO button."},
            {"EXAMPLE", "Dial in a lead vocal strip, open the double's ChannelMatrix, COPY FROM the lead TO the double."},
        };
        static const Line extsc[] = {
            {"EXT SIDECHAIN", "Lets another track drive this channel's dynamics, like the kick ducking the bass or 808."},
            {"IN YOUR DAW", "Send the other track into ChannelMatrix's side-chain input (its second input). Audacity has no side-chain input."},
            {"KEY SOURCE", "INT = the channel listens to itself. EXT = it listens to the side-chain input (silent input = it falls back to INT)."},
            {"CHANNEL", "L+R, L, R, M or S: which part of the key it listens to. HP / LP: key filters at 100 Hz and 8 kHz."},
            {"WHO LISTENS", "DUAL DYNAMICS, COMPRESSOR and GATE follow KEY SOURCE. The INSERT's own side-chain uses SIDECHAIN MAIN / EXT."},
        };
        const Line* lines = guide;
        std::size_t n = std::size(guide);
        const char* title = "HEM CHANNELMATRIX  -  HOW IT WORKS";
        if (page_ == HelpPage::Link) { lines = link; n = std::size(link); title = "CHANNEL LINK"; }
        else if (page_ == HelpPage::Copy) { lines = copy; n = std::size(copy); title = "COPY"; }
        else if (page_ == HelpPage::ExtSc) { lines = extsc; n = std::size(extsc); title = "EXT SIDECHAIN"; }
        ctx->setFont(hem::ui::font(14.0));
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString(title, CRect(r.left + 26.0, r.top + 16.0, r.right - 20.0, r.top + 34.0), kLeftText, true);
        ctx->setFont(hem::ui::font(10.0, false));
        ctx->setFontColor(CColor(150, 156, 164, 255));
        ctx->drawString("click anywhere to close", CRect(r.left + 20.0, r.top + 16.0, r.right - 26.0, r.top + 34.0), kRightText, true);
        double y = r.top + 48.0;
        for (std::size_t i = 0; i < n; ++i) {
            ctx->setFont(hem::ui::font(11.5));
            ctx->setFontColor(hem::ui::kAmber);
            ctx->drawString(lines[i].key, CRect(r.left + 26.0, y, r.left + 150.0, y + 17.0), kLeftText, true);
            ctx->setFont(hem::ui::font(11.5, false));
            ctx->setFontColor(hem::ui::kLabel);
            ctx->drawString(lines[i].text, CRect(r.left + 150.0, y, r.right - 20.0, y + 17.0), kLeftText, true);
            y += 22.0;
        }
        ctx->setFont(hem::ui::font(10.5, false));
        ctx->setFontColor(CColor(150, 156, 164, 255));
        ctx->drawString("Runs entirely on your computer. Free from The Hybrid Elite Mafia.", CRect(r.left + 26.0, r.bottom - 26.0, r.right - 20.0, r.bottom - 10.0),
                        kLeftText, true);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (onClose_) onClose_();
        e.consumed = true;
    }
private:
    std::function<void()> onClose_;
    HelpPage page_ = HelpPage::None;
};

// ================================================================================================ panel
ChannelMatrixPanel ChannelMatrixPanel::build(const PanelData& data, IControlListener* listener, const PanelActions& act) {
    ChannelMatrixPanel p;
    p.state = std::make_shared<PanelState>();
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("channelmatrix_bg.png"));
    const auto defaults = defaultParams();
    const auto track = [&p](CControl* c, ParamID id) { p.controls.emplace_back(c, id); };
    const auto edit = [a = act.edit](ParamID id, double v) { if (a) a(id, v); };
    const CColor cyan = hem::ui::kCyan, amber = hem::ui::kAmber;

    // a knob whose chrome cap is printed on the plate: live glowing arc in the well + pointer over the cap
    const auto knob = [&](const L::KnobGeo& g, ParamID id, float arcFrom, const char* tip) {
        const double r = g.dots + 2.0;
        auto* kn = new hem::ui::FilmKnob(CRect(g.c.x - r, g.c.y - r, g.c.x + r, g.c.y + r), listener, static_cast<int32_t>(id), nullptr, 1,
                                         static_cast<float>(defaults[id]));
        const CColor col = g.amber ? amber : cyan;
        kn->setArcRadius(0.5 * (g.cap + g.dots) + 0.3);
        kn->setArcStyle(col, std::max(1.6, (g.dots - g.cap) * 0.34));
        kn->setArcFrom(arcFrom);
        kn->setPointer(g.cap * 0.3, g.cap + 1.5, std::max(1.6, g.cap * 0.13), col);
        kn->setTooltipText(tip);
        p.root->addView(kn);
        track(kn, id);
        return kn;
    };
    const auto readout = [&](const L::Rect& r, ParamID id, double size = 11.0, const CColor& col = kCyanText) {
        auto* v = new Readout(rectOf(r), size, col);
        p.root->addView(v);
        p.readouts.emplace_back(v, id);
        return v;
    };
    using SB = hem::ui::SelectButton;
    const auto button = [&](const L::Rect& r, const char* res, ParamID id, SB::Mode mode, float target, const char* tip, bool invert = false) {
        auto* b = new PadButton(rectOf(r), listener, static_cast<int32_t>(id), bitmap(res), mode, target, invert);
        b->setTooltipText(tip);
        p.root->addView(b);
        track(b, id);
        return b;
    };
    const auto check = [&](const L::Rect& area, const L::Rect& box, ParamID id, const char* tip) {
        auto* c = new CheckBox(rectOf(area), rectOf(box), listener, static_cast<int32_t>(id));
        c->setTooltipText(tip);
        p.root->addView(c);
        track(c, id);
    };
    const auto spot = [&](const L::Rect& r, const char* tip, std::function<void()> fn) {
        auto* h = new hem::ui::HotSpot(rectOf(r));
        h->setTooltipText(tip);
        h->setOnPress(std::move(fn));
        p.root->addView(h);
        return h;
    };
    // a dropdown for a list parameter
    const auto listDrop = [&](const L::Rect& box, const L::Rect& text, ParamID id, const char* tip) {
        const int n = static_cast<int>(paramText(id).items.size());
        auto items = std::make_shared<std::vector<std::string>>();
        for (const char* s : paramText(id).items) items->push_back(s);
        auto* d = new DropBox(rectOf(box), rectOf(text), [items] { return *items; },
                              [&data, id, n] { return listIndex(data.param(id), n); }, [edit, id, n](int i) { edit(id, listNorm(i, n)); });
        d->setTooltipText(tip);
        p.root->addView(d);
        return d;
    };

    // ---- module rows: ENABLE / EXPAND / STEREO / DUAL / M/S and the power button
    struct ModRow {
        L::Rect en, ex, st, du, ms, pw;
        const char *ren, *rex, *rst, *rdu, *rms, *rpw;
        ParamID enable, mode;
    };
    const ModRow rows[kNumModules] = {
        {L::kBtnPreEnable, L::kBtnPreExpand, L::kBtnPreStereo, L::kBtnPreDualMode, L::kBtnPreMs, L::kBtnPrePower, "btn_preenable.png",
         "btn_preexpand.png", "btn_prestereo.png", "btn_predualmode.png", "btn_prems.png", "btn_prepower.png", kParamPreEnable, kParamPreMode},
        {L::kBtnEqEnable, L::kBtnEqExpand, L::kBtnEqStereo, L::kBtnEqDualMode, L::kBtnEqMs, L::kBtnEqPower, "btn_eqenable.png",
         "btn_eqexpand.png", "btn_eqstereo.png", "btn_eqdualmode.png", "btn_eqms.png", "btn_eqpower.png", kParamEqEnable, kParamEqMode},
        {L::kBtnDualEnable, L::kBtnDualExpand, L::kBtnDualStereo, L::kBtnDualDualMode, L::kBtnDualMs, L::kBtnDualPower, "btn_dualenable.png",
         "btn_dualexpand.png", "btn_dualstereo.png", "btn_dualdualmode.png", "btn_dualms.png", "btn_dualpower.png", kParamDualEnable, kParamDualMode},
        {L::kBtnCompEnable, L::kBtnCompExpand, L::kBtnCompStereo, L::kBtnCompDualMode, L::kBtnCompMs, L::kBtnCompPower, "btn_compenable.png",
         "btn_compexpand.png", "btn_compstereo.png", "btn_compdualmode.png", "btn_compms.png", "btn_comppower.png", kParamCompEnable, kParamCompMode},
        {L::kBtnGateEnable, L::kBtnGateExpand, L::kBtnGateStereo, L::kBtnGateDualMode, L::kBtnGateMs, L::kBtnGatePower, "btn_gateenable.png",
         "btn_gateexpand.png", "btn_gatestereo.png", "btn_gatedualmode.png", "btn_gatems.png", "btn_gatepower.png", kParamGateEnable, kParamGateMode},
        {L::kBtnInsEnable, L::kBtnInsExpand, L::kBtnInsStereo, L::kBtnInsDualMode, L::kBtnInsMs, L::kBtnInsPower, "btn_insenable.png",
         "btn_insexpand.png", "btn_insstereo.png", "btn_insdualmode.png", "btn_insms.png", "btn_inspower.png", kParamInsEnable, kParamInsMode},
    };
    for (int m = 0; m < kNumModules; ++m) {
        const ModRow& r = rows[m];
        const std::string name = kModuleNames[static_cast<std::size_t>(m)];
        static std::array<std::array<std::string, 6>, kNumModules> tips; // tooltips keep a pointer: built once
        auto& t = tips[static_cast<std::size_t>(m)];
        t[0] = name + " ENABLE: lit = the module is working, dark = it is skipped (no sound change, no CPU)";
        t[1] = "EXPAND: make " + name + " the CURRENT module (CHANNEL LINK with FOCUS CURRENT links only this one)";
        t[2] = name + " STEREO: left and right are treated together";
        t[3] = m == kModDual || m == kModComp || m == kModGate ? name + " DUAL: left and right dynamics work on their own"
                                                               : std::string("DUAL is only for the dynamics modules (DUAL DYNAMICS, COMPRESSOR, GATE)");
        t[4] = name + " M/S: works on the middle (centre) and the sides separately";
        t[5] = name + " power: same as ENABLE";
        button(r.en, r.ren, r.enable, SB::Mode::Toggle, 1.0f, t[0].c_str());
        button(r.ex, r.rex, kParamFocus, SB::Mode::Exact, static_cast<float>(listNorm(m, kNumModules)), t[1].c_str());
        button(r.st, r.rst, r.mode, SB::Mode::Exact, 0.0f, t[2].c_str());
        auto* du = button(r.du, r.rdu, r.mode, SB::Mode::Exact, 0.5f, t[3].c_str());
        if (m == kModPre || m == kModEq || m == kModInsert) p.neverUsed.push_back(du);
        button(r.ms, r.rms, r.mode, SB::Mode::Exact, 1.0f, t[4].c_str());
        button(r.pw, r.rpw, r.enable, SB::Mode::Toggle, 1.0f, t[5].c_str());
    }

    // ---- MODULE ORDER strip + arrows
    {
        CRect band = rectOf(L::kOrderBand);
        for (const L::Rect& s : {L::kSlot0, L::kSlot1, L::kSlot2, L::kSlot3, L::kSlot4, L::kSlot5}) band.unite(rectOf(s));
        band.bottom += 6.0;
        p.order = new OrderStrip(band, listener, static_cast<int32_t>(kParamOrder), static_cast<float>(defaults[kParamOrder]),
                                 [edit](int mod) { edit(kParamFocus, listNorm(mod, kNumModules)); });
        p.root->addView(p.order);
        track(p.order, kParamOrder);
        const auto moveFocused = [&data, edit](int dir) {
            const auto o = orderFromIndex(listIndex(data.param(kParamOrder), kNumOrders));
            const int focus = listIndex(data.param(kParamFocus), kNumModules);
            const int at = static_cast<int>(std::find(o.begin(), o.end(), focus) - o.begin());
            const int to = std::clamp(at + dir, 0, kNumModules - 1);
            if (to != at) edit(kParamOrder, listNorm(indexFromOrder(OrderStrip::moveSlot(o, at, to)), kNumOrders));
        };
        spot(L::kHotTabLeft, "Move the CURRENT module one place earlier (left)", [moveFocused] { moveFocused(-1); });
        spot(L::kHotTabRight, "Move the CURRENT module one place later (right)", [moveFocused] { moveFocused(+1); });
    }

    // ---- PRE
    knob(L::kGSatAmount, kParamSatAmount, 0.0f, "SATURATION: how much harmonic colour, 0-100 % (0 = clean)");
    knob(L::kGPreHp, kParamPreHp, 0.0f, "HP (high-pass): fully left = OFF, then 20 Hz - 20 kHz. Removes rumble below it.");
    knob(L::kGPreLp, kParamPreLp, 0.0f, "LP (low-pass): fully right = OFF. Removes fizz above it.");
    knob(L::kGPreReso, kParamPreReso, 0.0f, "RESO: the filters' resonance (bump at the cut-off), 0.10-2.00 (0.71 = none)");
    readout(L::kReadSatAmount, kParamSatAmount);
    readout(L::kReadPreHp, kParamPreHp);
    readout(L::kReadPreLp, kParamPreLp);
    readout(L::kReadPreReso, kParamPreReso);
    button(L::kBtnSatOdd, "btn_satodd.png", kParamSatType, SB::Mode::Exact, 0.0f, "ODD: tape / tube grit (odd harmonics)");
    button(L::kBtnSatEven, "btn_sateven.png", kParamSatType, SB::Mode::Exact, static_cast<float>(listNorm(1, 4)), "EVEN: warm and sweet (even harmonics)");
    button(L::kBtnSatDense, "btn_satdense.png", kParamSatType, SB::Mode::Exact, static_cast<float>(listNorm(2, 4)), "DENSE: thick, both kinds");
    button(L::kBtnSatExtreme, "btn_satextreme.png", kParamSatType, SB::Mode::Exact, 1.0f, "EXTREME: hard drive, for effect");
    button(L::kBtnBumpOff, "btn_bumpoff.png", kParamPreBump, SB::Mode::Exact, 0.0f, "LOW BUMP OFF");
    button(L::kBtnBumpP2, "btn_bumpp2.png", kParamPreBump, SB::Mode::Exact, 0.5f, "LOW BUMP +2 dB: a gentle lift around 60 Hz (just above HP when HP is on)");
    button(L::kBtnBumpP4, "btn_bumpp4.png", kParamPreBump, SB::Mode::Exact, 1.0f, "LOW BUMP +4 dB: a bigger lift around 60 Hz (just above HP when HP is on)");
    p.dropSlope = listDrop(L::kDropSlope, L::kDropTextSlope, kParamPreSlope, "SLOPE: how steep the HP and LP filters cut (6, 12, 18 or 24 dB per octave)");

    // ---- EQ
    knob(L::kGLowFreq, kParamLowFreq, 0.0f, "LOW FREQ: 20-500 Hz");
    knob(L::kGLowGain, kParamLowGain, 0.5f, "LOW GAIN: -18 to +18 dB");
    knob(L::kGLowQ, kParamLowQ, 0.0f, "LOW Q: wide (0.1) to narrow (10)");
    knob(L::kGLmFreq, kParamLmFreq, 0.0f, "LOW-MID FREQ: 50 Hz - 1 kHz");
    knob(L::kGLmGain, kParamLmGain, 0.5f, "LOW-MID GAIN: -18 to +18 dB");
    knob(L::kGLmQ, kParamLmQ, 0.0f, "LOW-MID Q (PARAM): wide (0.1) to narrow (10)");
    knob(L::kGHmFreq, kParamHmFreq, 0.0f, "HIGH-MID FREQ: 500 Hz - 5 kHz");
    knob(L::kGHmGain, kParamHmGain, 0.5f, "HIGH-MID GAIN: -18 to +18 dB");
    knob(L::kGHmQ, kParamHmQ, 0.0f, "HIGH-MID Q (PARAM): wide (0.1) to narrow (10)");
    knob(L::kGHiFreq, kParamHiFreq, 0.0f, "HIGH FREQ: 5-20 kHz");
    knob(L::kGHiGain, kParamHiGain, 0.5f, "HIGH GAIN: -18 to +18 dB");
    knob(L::kGHiQ, kParamHiQ, 0.0f, "HIGH Q: wide (0.1) to narrow (10)");
    for (const auto& [r, id] : {std::pair{L::kReadLowFreq, kParamLowFreq}, {L::kReadLowGain, kParamLowGain}, {L::kReadLowQ, kParamLowQ},
                                {L::kReadLmFreq, kParamLmFreq}, {L::kReadLmGain, kParamLmGain}, {L::kReadLmQ, kParamLmQ},
                                {L::kReadHmFreq, kParamHmFreq}, {L::kReadHmGain, kParamHmGain}, {L::kReadHmQ, kParamHmQ},
                                {L::kReadHiFreq, kParamHiFreq}, {L::kReadHiGain, kParamHiGain}, {L::kReadHiQ, kParamHiQ}})
        readout(r, id, 10.0);
    button(L::kBtnLowShelf, "btn_lowshelf.png", kParamLowType, SB::Mode::Exact, 0.0f, "LOW SHELF: lifts / cuts everything below FREQ");
    button(L::kBtnLowBell, "btn_lowbell.png", kParamLowType, SB::Mode::Exact, 1.0f, "LOW BELL: a bump / dip around FREQ");
    button(L::kBtnLmWide, "btn_lmwide.png", kParamLmType, SB::Mode::Exact, 0.0f, "LOW-MID WIDE: a broad musical bell (Q 0.5)");
    button(L::kBtnLmNarrow, "btn_lmnarrow.png", kParamLmType, SB::Mode::Exact, 0.5f, "LOW-MID NARROW: a tight bell for problem notes (Q 3)");
    button(L::kBtnLmParam, "btn_lmparam.png", kParamLmType, SB::Mode::Exact, 1.0f, "LOW-MID PARAM: the Q knob sets the width");
    button(L::kBtnHmWide, "btn_hmwide.png", kParamHmType, SB::Mode::Exact, 0.0f, "HIGH-MID WIDE: a broad musical bell (Q 0.5)");
    button(L::kBtnHmNarrow, "btn_hmnarrow.png", kParamHmType, SB::Mode::Exact, 0.5f, "HIGH-MID NARROW: a tight bell for harsh spots (Q 3)");
    button(L::kBtnHmParam, "btn_hmparam.png", kParamHmType, SB::Mode::Exact, 1.0f, "HIGH-MID PARAM: the Q knob sets the width");
    button(L::kBtnHiShelf, "btn_hishelf.png", kParamHiType, SB::Mode::Exact, 0.0f, "HIGH SHELF: lifts / cuts everything above FREQ");
    button(L::kBtnHiBell, "btn_hibell.png", kParamHiType, SB::Mode::Exact, 1.0f, "HIGH BELL: a bump / dip around FREQ");

    // ---- DUAL DYNAMICS
    knob(L::kGB1Freq, kParamB1Freq, 0.0f, "BAND 1 FREQ: the low band is everything below this (20 Hz - 5 kHz)");
    knob(L::kGB1Thresh, kParamB1Thresh, 0.0f, "BAND 1 THRESH: -60 to 0 dB. The band starts working above it.");
    knob(L::kGB1Out, kParamB1Out, 0.5f, "BAND 1 OUTPUT: -24 to +24 dB on the low band");
    knob(L::kGB2Freq, kParamB2Freq, 0.0f, "BAND 2 FREQ: the high band is everything above this (500 Hz - 20 kHz)");
    knob(L::kGB2Thresh, kParamB2Thresh, 0.0f, "BAND 2 THRESH: -60 to 0 dB. The band starts working above it.");
    knob(L::kGB2Out, kParamB2Out, 0.5f, "BAND 2 OUTPUT: -24 to +24 dB on the high band");
    readout(L::kReadB1Freq, kParamB1Freq, 10.0);
    readout(L::kReadB1Thresh, kParamB1Thresh, 10.0);
    readout(L::kReadB1Out, kParamB1Out, 10.0);
    readout(L::kReadB2Freq, kParamB2Freq, 10.0);
    readout(L::kReadB2Thresh, kParamB2Thresh, 10.0);
    readout(L::kReadB2Out, kParamB2Out, 10.0);
    button(L::kBtnB1Comp, "btn_b1comp.png", kParamB1Type, SB::Mode::Exact, 0.0f, "BAND 1 COMP: turns the lows down when they get loud");
    button(L::kBtnB1Expand, "btn_b1expand.png", kParamB1Type, SB::Mode::Exact, 0.5f, "BAND 1 EXPAND: turns the lows down when they get quiet (cleans mud)");
    button(L::kBtnB1Limit, "btn_b1limit.png", kParamB1Type, SB::Mode::Exact, 1.0f, "BAND 1 LIMIT: the lows never go over THRESH (808 control)");
    button(L::kBtnB2Comp, "btn_b2comp.png", kParamB2Type, SB::Mode::Exact, 0.0f, "BAND 2 COMP: turns the highs down when they get loud (de-harsh)");
    button(L::kBtnB2Expand, "btn_b2expand.png", kParamB2Type, SB::Mode::Exact, 0.5f, "BAND 2 EXPAND: turns the highs down when they get quiet (hiss)");
    button(L::kBtnB2Limit, "btn_b2limit.png", kParamB2Type, SB::Mode::Exact, 1.0f, "BAND 2 LIMIT: the highs never go over THRESH (hats, S's)");
    button(L::kBtnB1Listen, "btn_b1listen.png", kParamB1Listen, SB::Mode::Toggle, 1.0f, "BAND 1 LISTEN: hear only the low band");
    button(L::kBtnB2Listen, "btn_b2listen.png", kParamB2Listen, SB::Mode::Toggle, 1.0f, "BAND 2 LISTEN: hear only the high band");
    p.gr[0] = new GrMeter(rectOf(L::kGr0), L::kGrTop0, L::kGrBottom0, amber, "BAND 1 gain reduction, dB");
    p.gr[1] = new GrMeter(rectOf(L::kGr1), L::kGrTop1, L::kGrBottom1, amber, "BAND 2 gain reduction, dB");
    p.root->addView(p.gr[0]);
    p.root->addView(p.gr[1]);

    // ---- COMPRESSOR
    knob(L::kGCompThresh, kParamCompThresh, 0.0f, "THRESH: -60 to 0 dB. Louder than this gets turned down.");
    knob(L::kGCompRatio, kParamCompRatio, 0.0f, "RATIO: 1:1 (nothing) to 20:1 (almost a limiter)");
    knob(L::kGCompAttack, kParamCompAttack, 0.0f, "ATTACK: 0.1-200 ms. Slower lets the punch of each hit through.");
    knob(L::kGCompRelease, kParamCompRelease, 0.0f, "RELEASE: 5 ms - 2 s. How fast it lets go.");
    knob(L::kGCompMix, kParamCompMix, 0.0f, "MIX: 100 % = fully compressed, lower blends the untouched sound back in (parallel)");
    knob(L::kGCompOut, kParamCompOut, 0.5f, "OUTPUT: -24 to +24 dB make-up gain");
    knob(L::kGCompScFreq, kParamCompScFreq, 0.0f, "SIDECHAIN FREQ: 20 Hz - 1 kHz, where the side-chain filter works");
    knob(L::kGCompScQ, kParamCompScQ, 0.0f, "SIDECHAIN Q: width of the side-chain filter");
    for (const auto& [r, id] : {std::pair{L::kReadCompThresh, kParamCompThresh}, {L::kReadCompRatio, kParamCompRatio},
                                {L::kReadCompAttack, kParamCompAttack}, {L::kReadCompRelease, kParamCompRelease}, {L::kReadCompMix, kParamCompMix},
                                {L::kReadCompOut, kParamCompOut}, {L::kReadCompScFreq, kParamCompScFreq}, {L::kReadCompScQ, kParamCompScQ}})
        readout(r, id, 10.0);
    button(L::kBtnCharVca, "btn_charvca.png", kParamCompChar, SB::Mode::Exact, 0.0f, "VCA: clean and tight, follows the beat");
    button(L::kBtnCharFet, "btn_charfet.png", kParamCompChar, SB::Mode::Exact, static_cast<float>(listNorm(1, 4)), "FET: fast and bitey, adds a little grit");
    button(L::kBtnCharOpt, "btn_charopt.png", kParamCompChar, SB::Mode::Exact, static_cast<float>(listNorm(2, 4)), "OPT: smooth and slow to let go (vocals)");
    button(L::kBtnCharSoft, "btn_charsoft.png", kParamCompChar, SB::Mode::Exact, 1.0f, "SOFT: gentle soft knee, glue");
    button(L::kBtnScLowShelf, "btn_sclowshelf.png", kParamCompScType, SB::Mode::Exact, 0.0f,
           "SIDECHAIN LOW SHELF: the compressor hears less low end (808s stop pumping it)");
    button(L::kBtnScBell, "btn_scbell.png", kParamCompScType, SB::Mode::Exact, 0.5f, "SIDECHAIN BELL: the compressor listens harder around FREQ");
    button(L::kBtnScHp, "btn_schp.png", kParamCompScType, SB::Mode::Exact, 1.0f, "SIDECHAIN HP: the compressor ignores everything below FREQ");
    button(L::kBtnCompListen, "btn_complisten.png", kParamCompListen, SB::Mode::Toggle, 1.0f, "SIDECHAIN LISTEN: hear what the compressor listens to");

    // ---- GATE
    knob(L::kGGateThresh, kParamGateThresh, 0.0f, "THRESH: -60 to 0 dB. The gate opens when the sound goes above it.");
    knob(L::kGGateFloor, kParamGateFloor, 0.0f, "FLOOR: how far down the closed gate turns it (-60 dB = nearly silent)");
    knob(L::kGGateClose, kParamGateClose, 0.0f, "CLOSE: the gate shuts again when the sound falls below this (set it under THRESH)");
    knob(L::kGGateAttack, kParamGateAttack, 0.0f, "ATTACK: how fast it opens, 0.1-100 ms");
    knob(L::kGGateRelease, kParamGateRelease, 0.0f, "RELEASE: how fast it closes, 10 ms - 2 s");
    auto* hpKnob = knob(L::kGGateHpFreq, kParamGateHpFreq, 0.0f, "SC HP FREQ: the gate ignores lows below this (switch SC HP on)");
    auto* lpKnob = knob(L::kGGateLpFreq, kParamGateLpFreq, 0.0f, "SC LP FREQ: the gate ignores highs above this (switch SC LP on)");
    for (const auto& [r, id] : {std::pair{L::kReadGateThresh, kParamGateThresh}, {L::kReadGateFloor, kParamGateFloor},
                                {L::kReadGateClose, kParamGateClose}, {L::kReadGateAttack, kParamGateAttack}, {L::kReadGateRelease, kParamGateRelease},
                                {L::kReadGateHpFreq, kParamGateHpFreq}, {L::kReadGateLpFreq, kParamGateLpFreq}})
        readout(r, id, 10.0);
    p.needsOn.emplace_back(hpKnob, kParamGateScHp);
    p.needsOn.emplace_back(lpKnob, kParamGateScLp);
    button(L::kBtnGtGate, "btn_gtgate.png", kParamGateExpand, SB::Mode::Select, 0.0f, "GATE: closed = turned down to FLOOR");
    button(L::kBtnGtExpand, "btn_gtexpand.png", kParamGateExpand, SB::Mode::Select, 1.0f, "EXPAND: a softer gate, quiet parts slide down gradually");
    button(L::kBtnGateScHp, "btn_gateschp.png", kParamGateScHp, SB::Mode::Toggle, 1.0f, "SC HP: switch on the gate's low cut (kick spill on a snare mic)");
    button(L::kBtnGateScLp, "btn_gatesclp.png", kParamGateScLp, SB::Mode::Toggle, 1.0f, "SC LP: switch on the gate's high cut (hats spill)");
    button(L::kBtnGateListen, "btn_gatelisten.png", kParamGateListen, SB::Mode::Toggle, 1.0f, "SC LISTEN: hear what the gate listens to");
    button(L::kBtnGateLink, "btn_gatelink.png", kParamGateLink, SB::Mode::Toggle, 1.0f,
           "SC LINK: the gate listens through the COMPRESSOR's side-chain filter");

    // ---- INSERT
    {
        auto* d = new DropBox(rectOf(L::kDropInsSelect), rectOf(L::kDropTextInsSelect),
                              [names = act.pluginNames] {
                                  std::vector<std::string> v{"(none - empty slot)", "-"};
                                  if (names) for (auto& s : names()) v.push_back(s);
                                  if (v.size() == 2) v.push_back("(no VST3 effects found - press SCAN)");
                                  return v;
                              },
                              [] { return -1; },
                              [choose = act.chooseInsert, names = act.pluginNames](int i) {
                                  if (!choose) return;
                                  if (i == 0) choose(-1);
                                  else if (i >= 2 && names && i - 2 < static_cast<int>(names().size())) choose(i - 2);
                              });
        d->setTooltipText("INSERT: pick any VST3 effect on your computer to run inside the strip");
        p.root->addView(d);
        p.dropInsert = d;
    }
    spot(L::kHotScan, "SCAN: look for VST3 effects again (after you install new ones)", [rescan = act.rescan, st = p.state] {
        if (rescan) st->flash("FOUND " + std::to_string(rescan()) + " PLUG-INS");
    });
    p.insert = new InsertBox(rectOf(L::kInsBox), act.openInsert ? std::function<void()>([o = act.openInsert] { o(); }) : std::function<void()>());
    p.root->addView(p.insert);
    auto* mixKnob = knob(L::kGInsMix, kParamInsMix, 0.0f, "INSERT MIX: 0 % = dry, 100 % = only the plug-in (switch DRY/WET on)");
    readout(L::kReadInsMix, kParamInsMix);
    p.needsOn.emplace_back(mixKnob, kParamInsDryWet);
    button(L::kBtnInsDryWet, "btn_insdrywet.png", kParamInsDryWet, SB::Mode::Toggle, 1.0f, "DRY/WET: switch on to blend the plug-in with MIX");
    button(L::kBtnInsListen, "btn_inslisten.png", kParamInsListen, SB::Mode::Toggle, 1.0f, "INSERT LISTEN: hear only what the plug-in changes");
    p.dropInsSc = listDrop(L::kDropInsSc, L::kDropTextInsSc, kParamInsScExt,
             "SIDECHAIN for the inserted plug-in: MAIN = this channel, EXT = the side-chain input");

    // ---- MASTER
    knob(L::kGWidth, kParamWidth, 0.5f, "WIDTH: 0 % = mono, 100 % = as is, 200 % = extra wide");
    readout(L::kReadWidth, kParamWidth);
    button(L::kBtnMonStereo, "btn_monstereo.png", kParamMonitor, SB::Mode::Exact, 0.0f, "MONITOR STEREO: normal listening");
    button(L::kBtnMonMono, "btn_monmono.png", kParamMonitor, SB::Mode::Exact, static_cast<float>(listNorm(1, kNumMonitors)), "MONITOR MONO: check the mix in mono");
    button(L::kBtnMonL, "btn_monl.png", kParamMonitor, SB::Mode::Exact, static_cast<float>(listNorm(2, kNumMonitors)), "MONITOR L: left side only");
    button(L::kBtnMonR, "btn_monr.png", kParamMonitor, SB::Mode::Exact, static_cast<float>(listNorm(3, kNumMonitors)), "MONITOR R: right side only");
    button(L::kBtnMonM, "btn_monm.png", kParamMonitor, SB::Mode::Exact, static_cast<float>(listNorm(4, kNumMonitors)), "MONITOR M: the middle only");
    button(L::kBtnMonS, "btn_mons.png", kParamMonitor, SB::Mode::Exact, 1.0f, "MONITOR S: the sides only");
    button(L::kBtnLimiter, "btn_limiter.png", kParamLimiter, SB::Mode::Toggle, 1.0f, "LIMITER: the output never goes over -0.3 dBFS");
    button(L::kBtnPolarity, "btn_polarity.png", kParamPolarity, SB::Mode::Toggle, 1.0f, "POLARITY: flips the waveform (fix two mics fighting)");
    button(L::kBtnMaster, "btn_master.png", kParamBypass, SB::Mode::Toggle, 1.0f, "MASTER BYPASS: lit = processing, dark = the untouched input", true);
    for (const auto& [rect, id, tip] : {std::tuple{L::kFaderInput, kParamInput, "INPUT: -24 to +18 dB into the strip. Double-click = 0 dB, Shift = fine."},
                                        {L::kFaderOutput, kParamOutput, "OUTPUT: -24 to +18 dB, bottom = silent. Double-click = 0 dB, Shift = fine."}}) {
        auto* fader = new hem::ui::VFader(rectOf(rect), listener, static_cast<int32_t>(id), bitmap("fader_cap.png").get(),
                                          static_cast<float>(defaults[id]), cyan);
        fader->setScale(L::kFaderYTop, 0.5 * (L::kFaderYTop + L::kFaderYBottom), L::kFaderYBottom);
        fader->setSlot(id == kParamInput ? L::kSlotCXInput : L::kSlotCXOutput, L::kSlotBottom, 6.0);
        fader->setCapOffsetY(1.5);
        fader->setTooltipText(tip);
        p.root->addView(fader);
        track(fader, id);
    }
    readout(L::kReadInput, kParamInput, 10.0);
    readout(L::kReadOutput, kParamOutput, 10.0);
    p.outMeter = new OutMeter(rectOf(L::kOutMeter));
    p.root->addView(p.outMeter);
    spot(L::kHotPeakReset, "PEAK RESET: clears the held peaks on the output meter", [st = p.state] { st->peakReset = true; });
    button(L::kBtnVuIn, "btn_vuin.png", kParamVuSource, SB::Mode::Exact, 0.0f, "VU IN: the VU shows what comes into the strip");
    button(L::kBtnVuOut, "btn_vuout.png", kParamVuSource, SB::Mode::Exact, 0.5f, "VU OUT: the VU shows what leaves the strip");
    button(L::kBtnVuGr, "btn_vugr.png", kParamVuSource, SB::Mode::Exact, 1.0f, "VU GR: the VU shows the compressor + gate gain reduction");
    knob(L::kGVuCal, kParamVuCal, 0.5f, "VU CAL: moves the VU's 0 (-24 to +24 dB). +6 = the needle reads 6 dB higher.");
    readout(L::kReadVuCal, kParamVuCal, 10.0);
    p.vu = new VuNeedle(rectOf(L::kVu));
    p.root->addView(p.vu);

    // ---- bottom: help tabs, CHANNEL LINK, COPY, KEY
    p.help = new HelpOverlay(CRect(16, 60, L::kEditorW - 16, 600), [st = p.state] { st->page = HelpPage::None; });
    const L::Rect tabRects[4] = {L::kBtnTabGuide, L::kBtnTabLink, L::kBtnTabCopy, L::kBtnTabExtSc};
    const char* tabRes[4] = {"btn_tabguide.png", "btn_tablink.png", "btn_tabcopy.png", "btn_tabextsc.png"};
    const char* tabTips[4] = {"GUIDE: how the whole strip works", "CHANNEL LINK: how linking channels works", "COPY: how copying between channels works",
                              "EXT SIDECHAIN: how to let another track drive the dynamics"};
    for (int i = 0; i < 4; ++i) {
        const auto page = static_cast<HelpPage>(i);
        p.tabs[static_cast<std::size_t>(i)] = new HelpTab(rectOf(tabRects[i]), bitmap(tabRes[i]), [st = p.state, page] {
            st->page = st->page == page ? HelpPage::None : page;
        });
        p.tabs[static_cast<std::size_t>(i)]->setTooltipText(tabTips[i]);
        p.root->addView(p.tabs[static_cast<std::size_t>(i)]);
    }
    button(L::kBtnLinkOff, "btn_linkoff.png", kParamLinkMode, SB::Mode::Select, 0.0f, "LINK OFF: this channel works on its own");
    button(L::kBtnLinkOn, "btn_linkon.png", kParamLinkMode, SB::Mode::Select, 1.0f,
           "LINK: this channel moves together with every other ChannelMatrix in the same GROUP");
    p.group = new GroupButton(rectOf(L::kBtnLinkGroup), bitmap("btn_linkgroup.png"), [&data, edit] {
        edit(kParamGroup, listNorm((listIndex(data.param(kParamGroup), kNumGroups) + 1) % kNumGroups, kNumGroups));
    });
    p.root->addView(p.group);
    check(L::kCheckScopeAll, L::kBoxScopeAll, kParamScopeAll, "LINK SCOPE ALL: every module links (and COPY copies everything)");
    check(L::kCheckScopeEq, L::kBoxScopeEq, kParamScopeEq, "LINK SCOPE EQ");
    check(L::kCheckScopeDyn, L::kBoxScopeDyn, kParamScopeDyn, "LINK SCOPE DYN: the DUAL DYNAMICS module");
    check(L::kCheckScopeGate, L::kBoxScopeGate, kParamScopeGate, "LINK SCOPE GATE");
    check(L::kCheckScopeComp, L::kBoxScopeComp, kParamScopeComp, "LINK SCOPE COMP");
    check(L::kCheckScopeInsert, L::kBoxScopeInsert, kParamScopeInsert, "LINK SCOPE INSERT: its MIX and switches (not the plug-in itself)");
    check(L::kCheckExcludeSc, L::kBoxExcludeSc, kParamExcludeSc, "EXCLUDE SIDECHAIN: side-chain settings never link or copy");
    {
        const auto chanItems = [&data] {
            std::vector<std::string> v;
            for (int c : data.channels()) v.push_back("CH " + std::to_string(c) + (c == data.channel() ? "  (this one)" : ""));
            return v;
        };
        const auto chanAt = [&data](int i) {
            const auto ch = data.channels();
            return i >= 0 && i < static_cast<int>(ch.size()) ? ch[static_cast<std::size_t>(i)] : 0;
        };
        const auto indexOf = [&data](int c) {
            const auto ch = data.channels();
            const auto it = std::find(ch.begin(), ch.end(), c);
            return it == ch.end() ? -1 : static_cast<int>(it - ch.begin());
        };
        auto* from = new DropBox(rectOf(L::kDropCopyFrom), rectOf(L::kDropTextCopyFrom), chanItems,
                                 [st = p.state, indexOf] { return indexOf(st->copyFrom); },
                                 [st = p.state, chanAt](int i) { st->copyFrom = chanAt(i); });
        from->setTooltipText("COPY FROM: the channel whose settings are copied");
        auto* to = new DropBox(rectOf(L::kDropCopyTo), rectOf(L::kDropTextCopyTo), chanItems, [st = p.state, indexOf] { return indexOf(st->copyTo); },
                               [st = p.state, chanAt](int i) { st->copyTo = chanAt(i); });
        to->setTooltipText("COPY TO: the channel that receives them");
        p.root->addView(from);
        p.root->addView(to);
        p.dropFrom = from;
        p.dropTo = to;
    }
    spot(L::kHotCopy, "COPY: copies FROM -> TO once (what is copied = this channel's LINK SCOPE + FOCUS)", [copy = act.copy, st = p.state] {
        if (!copy) return;
        const bool ok = st->copyFrom > 0 && st->copyTo > 0 && copy(st->copyFrom, st->copyTo);
        st->flash(ok ? "COPIED CH " + std::to_string(st->copyFrom) + " > " + std::to_string(st->copyTo) : "OPEN 2 CHANNELS TO COPY");
    });
    p.dropKeySource = listDrop(L::kDropKeySource, L::kDropTextKeySource, kParamKeySource,
             "KEY SOURCE: INT = the dynamics listen to this channel, EXT = to the side-chain input");
    p.dropKeyChannel = listDrop(L::kDropKeyChannel, L::kDropTextKeyChannel, kParamKeyChannel,
             "KEY CHANNEL: which part of the key the dynamics listen to (L+R, L, R, Mid, Side)");
    button(L::kBtnKeyHp, "btn_keyhp.png", kParamKeyHp, SB::Mode::Toggle, 1.0f, "KEY HP: the dynamics ignore the key below 100 Hz");
    button(L::kBtnKeyLp, "btn_keylp.png", kParamKeyLp, SB::Mode::Toggle, 1.0f, "KEY LP: the dynamics ignore the key above 8 kHz");
    button(L::kBtnFocusCurrent, "btn_focuscurrent.png", kParamFocusAll, SB::Mode::Select, 0.0f,
           "FOCUS CURRENT: LINK and COPY cover only the CURRENT (EXPANDed) module");
    button(L::kBtnFocusAll, "btn_focusall.png", kParamFocusAll, SB::Mode::Select, 1.0f, "FOCUS ALL: LINK and COPY cover everything ticked in LINK SCOPE");

    // ---- header: presets, A/B, undo, help
    p.preset = new PresetWindow(rectOf(L::kPresetName), act.presetNames, act.loadPreset);
    p.root->addView(p.preset);
    spot(L::kHotPrev, "Previous preset", [a = act.stepPreset] { if (a) a(-1); });
    spot(L::kHotNext, "Next preset", [a = act.stepPreset] { if (a) a(+1); });
    spot(L::kHotSave, "SAVE: store the current settings as a new User preset", act.save);
    spot(L::kHotAB, "A / B: two settings to compare. Press to store this one and switch to the other.", act.ab);
    p.abLabel = new AbLabel(rectOf(L::kHotAB));
    p.root->addView(p.abLabel);
    spot(L::kHotUndo, "UNDO the last change (64 steps)", act.undo);
    spot(L::kHotRedo, "REDO", act.redo);
    spot(L::kHotHelp, "HELP: how every control works", [st = p.state] { st->page = st->page == HelpPage::None ? HelpPage::Guide : HelpPage::None; });
    p.root->addView(p.help);
    p.refresh(data, 0.0);
    return p;
}

void ChannelMatrixPanel::showHelp(HelpPage page) {
    if (state) state->page = page;
    if (help) help->setPage(page);
}

void ChannelMatrixPanel::flash(const std::string& text) {
    if (state) state->flash(text);
}

void ChannelMatrixPanel::refresh(const PanelData& data, double dt) {
    for (auto& [c, id] : controls) {
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(id));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    const auto grey = [](CView* v, bool enabled) {
        if (!v) return;
        const float alpha = enabled ? 1.0f : 0.3f;
        if (v->getAlphaValue() != alpha) {
            v->setAlphaValue(alpha);
            v->invalid();
        }
        v->setMouseEnabled(enabled);
    };
    for (auto& [v, id] : needsOn) grey(v, on(data.param(id)));
    for (auto* v : neverUsed) grey(v, false);
    for (auto& [r, id] : readouts) {
        const bool dim = (id == kParamGateHpFreq && !on(data.param(kParamGateScHp))) || (id == kParamGateLpFreq && !on(data.param(kParamGateScLp))) ||
                         (id == kParamInsMix && !on(data.param(kParamInsDryWet)));
        r->set(readoutText(id, data.param(id)), dim);
    }
    // the dropdowns' text
    {
        const auto setList = [&](DropBox* d, ParamID id, const std::vector<const char*>& shown) {
            if (d) d->set(shown[static_cast<std::size_t>(listIndex(data.param(id), static_cast<int>(shown.size())))]);
        };
        setList(dropSlope, kParamPreSlope, {"6 dB", "12 dB", "18 dB", "24 dB"});
        const std::string ins = data.insertName();
        if (dropInsert) dropInsert->set(ins.empty() ? "SELECT PLUG-IN" : ins, ins.empty() ? CColor(150, 156, 164, 255) : kCyanText);
        setList(dropInsSc, kParamInsScExt, {"MAIN", "EXT"});
        setList(dropKeySource, kParamKeySource, {"INT", "EXT"});
        setList(dropKeyChannel, kParamKeyChannel, {"L+R", "L", "R", "M", "S"});
        const auto ch = data.channels();
        const int self = data.channel();
        const auto open = [&ch](int c) { return c > 0 && std::find(ch.begin(), ch.end(), c) != ch.end(); };
        if (!open(state->copyFrom)) state->copyFrom = self;
        if (!open(state->copyTo) || state->copyTo == state->copyFrom) {
            state->copyTo = 0;
            for (int c : ch)
                if (c != state->copyFrom) {
                    state->copyTo = c;
                    break;
                }
        }
        const auto chText = [](int c) { return c > 0 ? "CH " + std::to_string(c) : std::string("--"); };
        if (dropFrom) dropFrom->set(chText(state->copyFrom), state->copyFrom == self ? kAmberText : kCyanText);
        if (dropTo) dropTo->set(chText(state->copyTo), state->copyTo == self ? kAmberText : kCyanText);
    }
    insert->set(data.insertName(), data.insertError(), data.insertLatency(), on(data.param(kParamInsEnable)));
    group->set(listIndex(data.param(kParamGroup), kNumGroups), on(data.param(kParamLinkMode)), data.partners());
    std::array<bool, kNumModules> en{};
    const ParamID enIds[kNumModules] = {kParamPreEnable, kParamEqEnable, kParamDualEnable, kParamCompEnable, kParamGateEnable, kParamInsEnable};
    for (int m = 0; m < kNumModules; ++m) en[static_cast<std::size_t>(m)] = on(data.param(enIds[m]));
    order->setState(listIndex(data.param(kParamFocus), kNumModules), en);
    // help page and its tab lamp
    if (help) {
        const bool vis = state->page != HelpPage::None;
        if (vis != help->isVisible()) help->setPage(state->page);
        else if (vis) help->setPage(state->page);
        for (int i = 0; i < 4; ++i) tabs[static_cast<std::size_t>(i)]->setLit(static_cast<int>(state->page) == i);
    }
    // meters: GR falls back at 30 dB / s, the output peak at 20 dB / s, both rise at once
    const double grT[2] = {data.param(kOutB1Gr) * kGrMeterDb, data.param(kOutB2Gr) * kGrMeterDb};
    for (int i = 0; i < 2; ++i) {
        double& g = grLevel[static_cast<std::size_t>(i)];
        if (dt <= 0.0 || grT[i] >= g) g = grT[i];
        else g = std::max(grT[i], g - 30.0 * dt);
        gr[static_cast<std::size_t>(i)]->set(g);
    }
    if (state->peakReset) {
        outHold = {-80.0, -80.0};
        state->peakReset = false;
    }
    const double pk[2] = {meterDb(data.param(kOutOutPeakL)), meterDb(data.param(kOutOutPeakR))};
    for (int i = 0; i < 2; ++i) {
        double& o = outLevel[static_cast<std::size_t>(i)];
        const double v = pk[i] <= kMeterFloorDb + 0.01 ? -80.0 : pk[i];
        if (dt <= 0.0 || v >= o) o = v;
        else o = std::max(v, o - 20.0 * dt);
        outHold[static_cast<std::size_t>(i)] = std::max(outHold[static_cast<std::size_t>(i)], v);
    }
    outMeter->set(outLevel[0], outLevel[1], outHold[0], outHold[1], on(data.param(kOutListening)));
    vu->set(data.param(kOutVu) <= 0.0 ? -30.0 : vuDbFromNorm(data.param(kOutVu)));
    preset->set(std::chrono::steady_clock::now() < state->flashUntil ? state->flashText : data.presetLabel());
    preset->setCurrent(static_cast<int>(presetFromNorm(data.param(kParamPreset))));
    abLabel->set(data.abSlot());
}

// ================================================================================================ editor
ChannelMatrixEditor::ChannelMatrixEditor(ChannelMatrixController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

ChannelMatrixEditor::~ChannelMatrixEditor() {
    if (ctl_) ctl_->onInsertChanged = nullptr;
}

bool PLUGIN_API ChannelMatrixEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    parentWindow_ = parent;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    ctl_->rescanUserPresets();
    PanelActions a;
    a.stepPreset = [this](int d) { ctl_->loadPreset(ctl_->currentPreset() + d); };
    a.presetNames = [this] {
        std::vector<std::string> v;
        for (int i = 0; i < ctl_->presetCount(); ++i) v.push_back(ctl_->presetName(i));
        return v;
    };
    a.loadPreset = [this](int i) { ctl_->loadPreset(i); };
    a.save = [this] {
        const int i = ctl_->saveUserPreset();
        panel_.flash(i >= 0 ? "SAVED " + ctl_->presetName(i) : "COULD NOT SAVE");
    };
    a.ab = [this] { ctl_->toggleAB(); };
    a.undo = [this] { if (!ctl_->undo()) panel_.flash("NOTHING TO UNDO"); };
    a.redo = [this] { if (!ctl_->redo()) panel_.flash("NOTHING TO REDO"); };
    a.edit = [this](ParamID id, double v) {
        if (id < static_cast<ParamID>(kSnapshotParams)) ctl_->recordUndo();
        ctl_->edit(id, v);
    };
    a.pluginNames = [this] {
        std::vector<std::string> v;
        for (const auto& e : ctl_->pluginList()) v.push_back(e.vendor.empty() ? e.name : e.name + "  (" + e.vendor + ")");
        return v;
    };
    a.chooseInsert = [this](int i) {
        if (i < 0) ctl_->requestUnloadInsert();
        else if (i < static_cast<int>(ctl_->pluginList().size())) ctl_->requestInsert(ctl_->pluginList()[static_cast<std::size_t>(i)]);
    };
    a.rescan = [this] {
        ctl_->rescanPlugins();
        return static_cast<int>(ctl_->pluginList().size());
    };
    a.openInsert = [this] {
        if (ctl_->insertName().empty()) {
            panel_.flash("SLOT IS EMPTY");
            return false;
        }
        const bool ok = ctl_->openInsertEditor(parentWindow_);
        if (!ok) panel_.flash("NO WINDOW TO OPEN");
        return ok;
    };
    a.copy = [this](int from, int to) { return ctl_->copyChannel(from, to); };
    panel_ = ChannelMatrixPanel::build(*this, this, a);
    ctl_->onInsertChanged = [this] {
        if (!panel_.root) return;
        if (!ctl_->insertError().empty()) panel_.flash("INSERT FAILED");
        else if (!ctl_->insertName().empty()) panel_.flash("LOADED " + ctl_->insertName());
    };
    frame->addView(panel_.root);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33);
    return true;
}

void PLUGIN_API ChannelMatrixEditor::close() {
    timer_ = nullptr;
    ctl_->onInsertChanged = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = ChannelMatrixPanel{};
    parentWindow_ = nullptr;
}

void ChannelMatrixEditor::onTimer() {
    if (!panel_.root) return;
    ctl_->idle();
    const auto now = std::chrono::steady_clock::now();
    const double dt = lastTick_.time_since_epoch().count() == 0 ? 0.033 : std::chrono::duration<double>(now - lastTick_).count();
    lastTick_ = now;
    panel_.refresh(*this, std::clamp(dt, 0.001, 0.2));
}

void ChannelMatrixEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id >= static_cast<ParamID>(kNumParams)) return;
    ctl_->perform(id, control->getValueNormalized());
}

void ChannelMatrixEditor::controlBeginEdit(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id < static_cast<ParamID>(kSnapshotParams)) ctl_->recordUndo();
    ctl_->beginEdit(id);
}

void ChannelMatrixEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double ChannelMatrixEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }

std::string ChannelMatrixEditor::presetLabel() const {
    const int i = ctl_->currentPreset();
    return ctl_->presetName(i) + (ctl_->presetModified() ? " *" : "");
}

int ChannelMatrixEditor::abSlot() const { return ctl_->activeSlot(); }
int ChannelMatrixEditor::channel() const { return ctl_->channelNumber(); }
std::vector<int> ChannelMatrixEditor::channels() const { return ChannelMatrixController::openChannels(); }
int ChannelMatrixEditor::partners() const { return ctl_->linkedPartners(); }
std::string ChannelMatrixEditor::insertName() const { return ctl_->insertName(); }
std::string ChannelMatrixEditor::insertError() const { return ctl_->insertError(); }
int ChannelMatrixEditor::insertLatency() const { return ctl_->insertLatency(); }

} // namespace hem::cmatrix
