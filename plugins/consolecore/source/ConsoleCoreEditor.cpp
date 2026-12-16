// HEM ConsoleCore - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ConsoleCoreEditor.h"

#include "ConsoleCoreLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::ccore {

namespace L = layout;

static_assert(L::kFaderMarkBottomPos == kFaderMarkBottom, "the printed fader scale and the fader law must agree");

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const CColor kCyanText{40, 240, 255, 255};
const CColor kAmberText{255, 176, 40, 255};

std::string fmt(const char* f, double v) {
    char b[48];
    std::snprintf(b, sizeof b, f, v);
    return b;
}
std::string dbText(double db, bool sign = true) {
    const double r = std::round(db * 10.0) / 10.0;
    if (std::abs(r) < 0.05) return "0.0 dB";
    return fmt(sign ? "%+.1f dB" : "%.1f dB", r);
}
std::string hzText(double hz) {
    if (hz < 1000.0) return fmt("%.0f Hz", hz);
    return fmt(hz < 9995.0 ? "%.2f kHz" : "%.1f kHz", hz / 1000.0);
}
std::string msText(double ms) { return ms < 1000.0 ? fmt("%.0f ms", ms) : fmt("%.2f s", ms / 1000.0); }
} // namespace

std::string readoutText(ParamID id, double v) {
    switch (id) {
    case kParamLineGain: return dbText(linMap(v, -20.0, 20.0));
    case kParamDrive: return dbText(linMap(v, 0.0, 60.0), false);
    case kParamThd: return fmt("%.1f %%", linMap(v, 0.0, 10.0));
    case kParamHp: return v <= kOffEdge ? "OFF" : hzText(hpFromNorm(v));
    case kParamLp: return v >= 1.0 - kOffEdge ? "OFF" : hzText(lpFromNorm(v));
    case kParamCompThresh:
    case kParamGateThresh: return dbText(linMap(v, -60.0, 0.0), false);
    case kParamCompRatio: {
        const double r = ratioFromNorm(v);
        return r > 1e6 ? "INF :1" : fmt(r < 10.0 ? "%.1f :1" : "%.0f :1", r);
    }
    case kParamCompRelease:
    case kParamGateRelease: return msText(releaseFromNorm(v));
    case kParamGateRange: return dbText(linMap(v, 0.0, 60.0), false);
    case kParamLfFreq: return hzText(logMap(v, 20.0, 500.0));
    case kParamHmfFreq: return hzText(logMap(v, 500.0, 5000.0));
    case kParamLmfFreq: return hzText(logMap(v, 50.0, 1000.0));
    case kParamHfFreq: return hzText(logMap(v, 5000.0, 20000.0));
    case kParamLfGain:
    case kParamHmfGain:
    case kParamLmfGain:
    case kParamHfGain: return dbText(eqDbFromNorm(v));
    case kParamHmfQ:
    case kParamLmfQ: return fmt(qFromNorm(v) < 10.0 ? "%.1f" : "%.0f", qFromNorm(v));
    case kParamOutput: return v <= 0.0 ? "-inf dB" : dbText(faderDbFromNorm(v));
    case kParamWidth: return fmt("%.0f %%", linMap(v, 0.0, 200.0));
    case kParamProtectLows: return hzText(logMap(v, 20.0, 500.0));
    case kParamGateMode: return v > 0.5 ? "EXPAND" : "GATE";
    case kParamLfBell:
    case kParamHfBell: return v > 0.5 ? "BELL" : "SHELF";
    case kParamEqChar: return v > 0.5 ? "B" : "A";
    case kParamVuSource: return v > 0.5 ? "OUT" : "IN";
    case kParamFamily: return v > 0.5 ? "EXTENDED" : "CLASSIC";
    case kParamExtSc: return v > 0.5 ? "EXT" : "INT";
    case kParamRouting: return listIndex(v, 3) == 0 ? "PRE" : listIndex(v, 3) == 1 ? "INS" : "POST";
    case kParamOrder: {
        static const char* const names[kNumBlocks] = {"FILTER", "DYN", "EQ", "OUT"};
        const auto o = orderFromIndex(listIndex(v, kNumOrders));
        return std::string(names[o[0]]) + " > " + names[o[1]] + " > " + names[o[2]] + " > " + names[o[3]];
    }
    default: return v > 0.5 ? "ON" : "OFF";
    }
}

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
        hem::ui::drawGlowText(ctx, getViewSize(), text_.c_str(), size_, c);
        setDirty(false);
    }
private:
    double size_;
    CColor col_;
    std::string text_;
    bool dim_ = false;
};

// Gain reduction LED column: lights from the top (0 dB) down to the reduction, on the printed 0 .. -24 marks.
class GrMeter : public CView {
public:
    GrMeter(const CRect& r, const double* markY, const CColor& col, const char* tip) : CView(r), markY_(markY), col_(col) {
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
            const double row = markY_[0] + std::min(gr_, 26.0) / 24.0 * (markY_[4] - markY_[0]);
            const double top = r.top + 2.25, h = (r.getHeight() - 3.75) / 12.0;
            for (int k = 0; k < 12; ++k) {
                const double y0 = top + k * h, y1 = y0 + h - 1.5;
                if (0.5 * (y0 + y1) > row) break;
                ctx->setFillColor(CColor(col_.red, col_.green, col_.blue, 60));
                ctx->drawRect(CRect(r.left + 1.0, y0 - 1.0, r.right - 1.0, y1 + 1.0), kDrawFilled);
                ctx->setFillColor(col_);
                ctx->drawRect(CRect(r.left + 2.25, y0, r.right - 2.25, y1), kDrawFilled);
            }
        }
        setDirty(false);
    }
private:
    const double* markY_;
    CColor col_;
    double gr_ = 0.0;
};

// Output peak meter in the fader slot, on the fader's own dB scale (cyan, amber from -6 dBFS, red over 0 dBFS).
class OutMeter : public CView {
public:
    explicit OutMeter(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("Output peak level (dBFS) on the fader's scale");
    }
    static double rowOf(double db) { return L::kFaderYTop + (1.0 - faderPosFromDb(db)) * (L::kFaderYBottom - L::kFaderYTop); }
    void set(double db) {
        if (std::abs(db - db_) > 0.1) {
            db_ = db;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = std::max(r.top + 1.0, rowOf(db_));
        for (double y = r.bottom - 1.0; y > top; y -= 2.25) {
            double lo = -90.0, hi = 18.0; // dB at this row
            for (int i = 0; i < 24; ++i) {
                const double mid = 0.5 * (lo + hi);
                if (rowOf(mid) > y) lo = mid;
                else hi = mid;
            }
            const double segDb = 0.5 * (lo + hi);
            CColor c = hem::ui::kCyan;
            if (segDb > 0.0) c = CColor(255, 60, 45, 255);
            else if (segDb > -6.0) c = CColor(255, 150, 20, 255);
            ctx->setFillColor(c);
            ctx->drawRect(CRect(r.left, y - 1.5, r.right, y), kDrawFilled);
        }
        setDirty(false);
    }
private:
    double db_ = -80.0;
};

// The VU needle (the scale is printed on the plate with the same law: deflection follows the signal voltage).
class VuNeedle : public CView {
public:
    explicit VuNeedle(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("VU: 0 VU = -18 dBFS sine, 300 ms ballistics. VU SOURCE picks the strip's input or output.");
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
        // from where the needle enters the face (its bottom edge) to just past the scale
        const double r0 = (L::kVuPivotY - r.bottom + 1.0) / std::max(0.2, cy);
        const double r1 = L::kVuRadius + 9.0;
        const CPoint p0(L::kVuPivotX + sx * r0, L::kVuPivotY - cy * r0), p1(L::kVuPivotX + sx * r1, L::kVuPivotY - cy * r1);
        ctx->setClipRect(r);
        ctx->setDrawMode(kAntiAliasing);
        ctx->setLineWidth(2.2);
        ctx->setFrameColor(CColor(60, 40, 10, 60)); // soft shadow on the card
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

class ClipLamp : public CView {
public:
    explicit ClipLamp(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("CLIP: lights when the output goes over 0 dBFS and stays lit until CLIP RESET");
    }
    void set(bool on) {
        if (on != on_) {
            on_ = on;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        if (on_) {
            const double R = L::kClipLampR;
            ctx->setDrawMode(kAntiAliasing);
            ctx->setFillColor(CColor(255, 40, 30, 80));
            ctx->drawEllipse(CRect(L::kClipLampX - R - 3.0, L::kClipLampY - R - 3.0, L::kClipLampX + R + 3.0, L::kClipLampY + R + 3.0), kDrawFilled);
            ctx->setFillColor(CColor(255, 70, 50, 255));
            ctx->drawEllipse(CRect(L::kClipLampX - R + 0.5, L::kClipLampY - R + 0.5, L::kClipLampX + R - 0.5, L::kClipLampY + R - 0.5), kDrawFilled);
        }
        setDirty(false);
    }
private:
    bool on_ = false;
};

// SIGNAL ORDER: the four tiles in their slots; drag a tile onto another slot to move it there.
class OrderStrip : public CControl {
public:
    OrderStrip(const CRect& r, IControlListener* l, int32_t paramTag, float def) : CControl(r, l, paramTag) {
        const L::Rect slots[kNumBlocks] = {L::kSlot0, L::kSlot1, L::kSlot2, L::kSlot3};
        for (int i = 0; i < kNumBlocks; ++i) {
            slots_[static_cast<std::size_t>(i)] = rectOf(slots[i]);
            char name[32];
            std::snprintf(name, sizeof name, "tile_%d.png", i);
            tiles_[static_cast<std::size_t>(i)] = bitmap(name);
        }
        setDefaultValue(def);
        setTooltipText("SIGNAL ORDER: drag a block onto another place to change the order the audio flows through");
    }
    void setDimFilter(bool dim) {
        if (dim != dimFilter_) {
            dimFilter_ = dim;
            invalid();
        }
    }
    std::array<int, kNumBlocks> order() const { return orderFromIndex(listIndex(getValueNormalized(), kNumOrders)); }
    void draw(CDrawContext* ctx) override {
        const auto o = order();
        for (int k = 0; k < kNumBlocks; ++k) {
            const int b = o[static_cast<std::size_t>(k)];
            if (dragging_ && k == from_) continue;
            drawTile(ctx, b, slots_[static_cast<std::size_t>(k)], 1.0f);
        }
        if (dragging_) {
            CRect r = slots_[static_cast<std::size_t>(from_)];
            r.offset(dragX_ - grabX_, 0.0);
            drawTile(ctx, o[static_cast<std::size_t>(from_)], r, 0.85f);
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        from_ = slotAt(e.mousePosition.x);
        if (from_ < 0) return;
        dragging_ = true;
        grabX_ = dragX_ = e.mousePosition.x;
        invalid();
        e.consumed = true;
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!dragging_) return;
        dragX_ = e.mousePosition.x;
        invalid();
        e.consumed = true;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        if (!dragging_) return;
        dragging_ = false;
        int to = slotAt(e.mousePosition.x);
        if (to < 0) to = e.mousePosition.x < slots_[0].left ? 0 : kNumBlocks - 1;
        if (to != from_) {
            auto o = order();
            const int moved = o[static_cast<std::size_t>(from_)];
            std::array<int, kNumBlocks> rest{};
            int n = 0;
            for (int k = 0; k < kNumBlocks; ++k)
                if (k != from_) rest[static_cast<std::size_t>(n++)] = o[static_cast<std::size_t>(k)];
            n = 0;
            for (int k = 0; k < kNumBlocks; ++k) o[static_cast<std::size_t>(k)] = k == to ? moved : rest[static_cast<std::size_t>(n++)];
            beginEdit();
            setValueNormalized(static_cast<float>(listNorm(indexFromOrder(o), kNumOrders)));
            valueChanged();
            endEdit();
        }
        invalid();
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        dragging_ = false;
        invalid();
        e.consumed = true;
    }
    CLASS_METHODS(OrderStrip, CControl)
private:
    int slotAt(double x) const {
        for (int k = 0; k < kNumBlocks; ++k)
            if (x >= slots_[static_cast<std::size_t>(k)].left - 6.0 && x <= slots_[static_cast<std::size_t>(k)].right + 6.0) return k;
        return -1;
    }
    void drawTile(CDrawContext* ctx, int block, const CRect& r, float alpha) {
        auto& t = tiles_[static_cast<std::size_t>(block)];
        if (!t) return;
        const float a = (block == kBlockFilter && dimFilter_) ? alpha * 0.35f : alpha;
        t->draw(ctx, CRect(r.left, r.top, r.left + t->getWidth(), r.top + t->getHeight()), CPoint(0, 0), a);
    }
    std::array<CRect, kNumBlocks> slots_{};
    std::array<SharedPointer<CBitmap>, kNumBlocks> tiles_{};
    bool dragging_ = false, dimFilter_ = false;
    int from_ = -1;
    double grabX_ = 0.0, dragX_ = 0.0;
};

// A 2-frame switch whose lamp the panel sets (POST EQ, CLIP RESET) and whose press runs an action.
class LitButton : public CView {
public:
    LitButton(const CRect& r, CBitmap* frames2, std::function<void()> onPress, bool momentary)
        : CView(r), bmp_(frames2), onPress_(std::move(onPress)), momentary_(momentary) {}
    void setLit(bool lit) {
        if (lit != lit_) {
            lit_ = lit;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        if (bmp_) {
            const CCoord fh = bmp_->getHeight() / 2.0;
            bmp_->draw(ctx, getViewSize(), CPoint(0, (lit_ || (momentary_ && held_)) ? fh : 0.0), 1.0f);
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        held_ = true;
        if (onPress_) onPress_();
        invalid();
        e.consumed = true;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        held_ = false;
        invalid();
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        held_ = false;
        invalid();
        e.consumed = true;
    }
private:
    SharedPointer<CBitmap> bmp_;
    std::function<void()> onPress_;
    bool momentary_, lit_ = false, held_ = false;
};

class PresetWindow : public CView {
public:
    explicit PresetWindow(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("PRESET: the arrows step through the factory presets and your saved ones. A star means you changed it since loading.");
    }
    void set(const std::string& t) {
        if (t != text_) {
            text_ = t;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double size = std::clamp(r.getWidth() * 1.8 / std::max<double>(1.0, static_cast<double>(text_.size())), 8.0, 14.0);
        hem::ui::drawGlowText(ctx, r, text_.c_str(), size, kCyanText);
        setDirty(false);
    }
private:
    std::string text_;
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
        const double cx = r.getCenter().x, y = r.bottom - 4.0;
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
    explicit HelpOverlay(const CRect& r) : CView(r) { setVisible(false); }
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
        static const Line lines[] = {
            {"SIGNAL FLOW", "INPUT preamp first, then the four blocks in the SIGNAL ORDER at the bottom (drag a block to move it)."},
            {"INPUT", "LINE GAIN -20 to +20 dB. PAD = -20 dB. POLARITY flips the waveform. ANALOG THD = preamp harmonics"},
            {"", "(measured on a 1 kHz tone at -6 dBFS). PRE DRIVE = how hard the preamp is hit (level held; more = more grit)."},
            {"FILTERS", "HP (fully left = OFF) and LP (fully right = OFF). FAMILY MODE: CLASSIC 18 / 12 dB per octave, EXTENDED 24 / 24."},
            {"", "FILTER SPLIT ON = the filters are their own block; OFF = they move into the EQ block."},
            {"COMPRESSOR", "THRESHOLD, RATIO (1:1 to INF:1), FAST ATTACK (0.5 ms, off = 10 ms), RELEASE. GR meter shows the reduction."},
            {"GATE / EXPAND", "GATE drops quiet parts by RANGE; EXPAND pushes them down 2 dB for every 1 dB under THRESHOLD (up to RANGE)."},
            {"", "DYNAMICS ENABLE switches both. POST EQ = dynamics after the EQ (it moves the block in SIGNAL ORDER)."},
            {"SIDE-CHAIN", "ROUTING = what the dynamics listen to: PRE (the preamp), INS (their own input), POST (compressor"},
            {"", "listens to its own output: softer, vintage). EXT SC / INT-EXT = the host's side-chain input. EQ TO SC = the EQ shapes"},
            {"", "what the dynamics hear instead of the sound."},
            {"FOUR-BAND EQ", "LF and HF: SHELF or BELL. LMF / HMF: bells with Q. CHARACTER A = steady width, B = narrower as you boost."},
            {"", "EQ SOLO = hear only what the EQ changes. EQ ENABLE switches the whole EQ."},
            {"MASTER", "OUTPUT fader +18 to -36 dB (bottom = silent) with the output meter. WIDTH 0-200 % above PROTECT LOWS"},
            {"", "(the lows stay as they are). MAX WIDTH = as wide as it stays mono-safe. REVERSE L/R swaps left and right."},
            {"METERS", "VU (0 VU = -18 dBFS), source IN or OUT. CLIP lamp: over 0 dBFS, held until RESET."},
            {"MASTER BYPASS", "Lit = processing. Dark = the untouched input."},
            {"PRESETS", "Arrows step through presets. SAVE stores a User preset. A/B compares two settings. UNDO / REDO 64 steps."},
            {"", "Knobs: drag, double-click = default, Shift = fine, mouse wheel."},
        };
        ctx->setFont(hem::ui::font(14.0));
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString("HEM CONSOLECORE  -  HOW IT WORKS", CRect(r.left + 26.0, r.top + 16.0, r.right - 20.0, r.top + 34.0), kLeftText, true);
        ctx->setFont(hem::ui::font(10.0, false));
        ctx->setFontColor(CColor(150, 156, 164, 255));
        ctx->drawString("click anywhere to close", CRect(r.left + 20.0, r.top + 16.0, r.right - 26.0, r.top + 34.0), kRightText, true);
        double y = r.top + 46.0;
        for (const Line& l : lines) {
            ctx->setFont(hem::ui::font(11.5));
            ctx->setFontColor(hem::ui::kAmber);
            ctx->drawString(l.key, CRect(r.left + 26.0, y, r.left + 160.0, y + 17.0), kLeftText, true);
            ctx->setFont(hem::ui::font(11.5, false));
            ctx->setFontColor(hem::ui::kLabel);
            ctx->drawString(l.text, CRect(r.left + 160.0, y, r.right - 20.0, y + 17.0), kLeftText, true);
            y += 21.0;
        }
        ctx->setFont(hem::ui::font(10.5, false));
        ctx->setFontColor(CColor(150, 156, 164, 255));
        ctx->drawString("Runs entirely on your computer. Free from The Hybrid Elite Mafia.", CRect(r.left + 26.0, r.bottom - 26.0, r.right - 20.0, r.bottom - 10.0),
                        kLeftText, true);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        setVisible(false);
        if (getParentView()) getParentView()->invalid();
        e.consumed = true;
    }
};

// ================================================================================================ panel
ConsoleCorePanel ConsoleCorePanel::build(const PanelData& data, IControlListener* listener, const PanelActions& act) {
    ConsoleCorePanel p;
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("consolecore_bg.png"));
    const auto defaults = defaultParams();
    const auto track = [&p](CControl* c, ParamID id) { p.controls.emplace_back(c, id); };
    // a knob whose chrome cap is printed on the plate: live glowing arc in the well + pointer over the cap
    const auto knob = [&](const L::Pt& c, char kind, ParamID id, const CColor& col, float arcFrom, const char* tip) {
        const double cap = kind == 'b' ? L::kCap_big : kind == 'c' ? L::kCap_cmp : L::kCap_sm;
        const double dots = kind == 'b' ? L::kDots_big : kind == 'c' ? L::kDots_cmp : L::kDots_sm;
        const double r = dots + 2.0;
        auto* kn = new hem::ui::FilmKnob(CRect(c.x - r, c.y - r, c.x + r, c.y + r), listener, static_cast<int32_t>(id), nullptr, 1,
                                         static_cast<float>(defaults[id]));
        kn->setArcRadius(0.5 * (cap + dots) + 0.3);
        kn->setArcStyle(col, std::max(1.6, (dots - cap) * 0.34));
        kn->setArcFrom(arcFrom);
        kn->setPointer(cap * 0.3, cap + 1.5, std::max(1.6, cap * 0.13), col);
        kn->setTooltipText(tip);
        p.root->addView(kn);
        track(kn, id);
        return kn;
    };
    const auto readout = [&](const L::Rect& r, ParamID id, double size = 12.5, const CColor& col = kCyanText) {
        auto* v = new Readout(rectOf(r), size, col);
        p.root->addView(v);
        p.readouts.emplace_back(v, id);
        return v;
    };
    using SB = hem::ui::SelectButton;
    const auto button = [&](const L::Rect& r, const char* res, ParamID id, SB::Mode mode, float target, const char* tip, bool invert = false) {
        auto* b = new SB(rectOf(r), listener, static_cast<int32_t>(id), bitmap(res), mode, target, invert);
        b->setTooltipText(tip);
        p.root->addView(b);
        track(b, id);
        return b;
    };
    const CColor cyan = hem::ui::kCyan, amber = hem::ui::kAmber;
    // the SIGNAL ORDER strip is made first (POST EQ reads it) and added with the bottom row
    {
        CRect band = rectOf(L::kOrderBand);
        for (const L::Rect& s : {L::kSlot0, L::kSlot1, L::kSlot2, L::kSlot3}) band.unite(rectOf(s));
        p.order = new OrderStrip(band, listener, static_cast<int32_t>(kParamOrder), static_cast<float>(defaults[kParamOrder]));
    }

    // ---- INPUT
    knob(L::kCLineGain, 'b', kParamLineGain, cyan, 0.5f, "LINE GAIN: -20 to +20 dB, clean");
    p.driveKnob = knob(L::kCDrive, 'b', kParamDrive, cyan, 0.0f, "PRE DRIVE: how hard the preamp's analog stage is hit (level held). Works with ANALOG THD.");
    knob(L::kCThd, 'b', kParamThd, cyan, 0.0f, "ANALOG THD: preamp harmonics, 0-10 % (measured on a 1 kHz tone at -6 dBFS)");
    knob(L::kCHp, 'b', kParamHp, cyan, 0.0f, "HP FREQ: high-pass filter, fully left = OFF, then 20 Hz - 1 kHz");
    knob(L::kCLp, 'b', kParamLp, cyan, 0.0f, "LP FREQ: low-pass filter, 1 - 20 kHz, fully right = OFF");
    readout(L::kReadLineGain, kParamLineGain);
    readout(L::kReadDrive, kParamDrive);
    readout(L::kReadThd, kParamThd);
    readout(L::kReadHp, kParamHp);
    readout(L::kReadLp, kParamLp);
    button(L::kBtnPad, "btn_pad.png", kParamPad, SB::Mode::Toggle, 1.0f, "PAD: -20 dB before the preamp");
    button(L::kBtnPolarity, "btn_polarity.png", kParamPolarity, SB::Mode::Toggle, 1.0f, "POLARITY: flips the waveform upside down");
    button(L::kBtnSplitOn, "btn_spliton.png", kParamFilterSplit, SB::Mode::Select, 1.0f, "FILTER SPLIT ON: the filters are their own block in SIGNAL ORDER");
    button(L::kBtnSplitOff, "btn_splitoff.png", kParamFilterSplit, SB::Mode::Select, 0.0f, "FILTER SPLIT OFF: the filters run inside the EQ block");

    // ---- DYNAMICS
    knob(L::kCCompThresh, 'c', kParamCompThresh, cyan, 0.0f, "COMPRESSOR THRESHOLD: -60 to 0 dBFS");
    knob(L::kCCompRatio, 'c', kParamCompRatio, cyan, 0.0f, "RATIO: 1:1 (off) to INF:1 (limiting)");
    knob(L::kCCompRelease, 'c', kParamCompRelease, cyan, 0.0f, "RELEASE: 10 ms to 2 s");
    readout(L::kReadCompThresh, kParamCompThresh);
    readout(L::kReadCompRatio, kParamCompRatio);
    readout(L::kReadCompRelease, kParamCompRelease);
    button(L::kBtnCompFastOn, "btn_compfaston.png", kParamCompFast, SB::Mode::Select, 1.0f, "FAST ATTACK ON: 0.5 ms (catches the very start of hits)");
    button(L::kBtnCompFastOff, "btn_compfastoff.png", kParamCompFast, SB::Mode::Select, 0.0f, "FAST ATTACK OFF: 10 ms (lets the punch through)");
    button(L::kBtnGate, "btn_gate.png", kParamGateMode, SB::Mode::Select, 0.0f, "GATE: quiet parts drop by RANGE");
    button(L::kBtnExpand, "btn_expand.png", kParamGateMode, SB::Mode::Select, 1.0f, "EXPAND: quiet parts go down 2 dB per dB under THRESHOLD (up to RANGE)");
    knob(L::kCGateThresh, 's', kParamGateThresh, cyan, 0.0f, "GATE THRESHOLD: -60 to 0 dBFS");
    knob(L::kCGateRange, 's', kParamGateRange, cyan, 0.0f, "RANGE: how far the gate / expander turns it down, 0-60 dB (0 = off)");
    knob(L::kCGateRelease, 's', kParamGateRelease, cyan, 0.0f, "GATE RELEASE: 10 ms to 2 s");
    readout(L::kReadGateThresh, kParamGateThresh);
    readout(L::kReadGateRange, kParamGateRange);
    readout(L::kReadGateRelease, kParamGateRelease);
    button(L::kBtnGateFastOn, "btn_gatefaston.png", kParamGateFast, SB::Mode::Select, 1.0f, "FAST ATTACK ON: the gate opens in 0.1 ms");
    button(L::kBtnGateFastOff, "btn_gatefastoff.png", kParamGateFast, SB::Mode::Select, 0.0f, "FAST ATTACK OFF: the gate opens in 2 ms (softer)");
    button(L::kBtnDynEnable, "btn_dynenable.png", kParamDynEnable, SB::Mode::Toggle, 1.0f, "DYNAMICS ENABLE: lit = gate and compressor working");
    p.postEq = new LitButton(rectOf(L::kBtnPostEq), bitmap("btn_posteq.png"), [ord = p.order, a = act.setOrder] {
        if (!a) return;
        auto o = ord->order();
        const auto pd = std::find(o.begin(), o.end(), static_cast<int>(kBlockDynamics)), pe = std::find(o.begin(), o.end(), static_cast<int>(kBlockEq));
        std::iter_swap(pd, pe);
        a(indexFromOrder(o));
    }, false);
    p.postEq->setTooltipText("POST EQ: lit = the dynamics come after the EQ (it swaps the two blocks in SIGNAL ORDER)");
    p.root->addView(p.postEq);
    button(L::kBtnExtSc, "btn_extsc.png", kParamExtSc, SB::Mode::Toggle, 1.0f, "EXT SC: the dynamics listen to the host's side-chain input");
    p.gr[0] = new GrMeter(rectOf(L::kGr0), L::kGrMarkY0, cyan, "Compressor gain reduction, dB");
    p.gr[1] = new GrMeter(rectOf(L::kGr1), L::kGrMarkY1, amber, "Gate / expander gain reduction, dB");
    p.root->addView(p.gr[0]);
    p.root->addView(p.gr[1]);

    // ---- FOUR-BAND EQ
    knob(L::kCLfFreq, 's', kParamLfFreq, cyan, 0.0f, "LF FREQ: 20-500 Hz");
    knob(L::kCLfGain, 's', kParamLfGain, amber, 0.5f, "LF GAIN: -18 to +18 dB");
    knob(L::kCHmfFreq, 's', kParamHmfFreq, cyan, 0.0f, "HMF FREQ: 500 Hz - 5 kHz");
    knob(L::kCHmfGain, 's', kParamHmfGain, amber, 0.5f, "HMF GAIN: -18 to +18 dB");
    knob(L::kCHmfQ, 's', kParamHmfQ, cyan, 0.0f, "HMF Q: 0.3 (wide) to 10 (narrow)");
    knob(L::kCLmfFreq, 's', kParamLmfFreq, cyan, 0.0f, "LMF FREQ: 50 Hz - 1 kHz");
    knob(L::kCLmfGain, 's', kParamLmfGain, amber, 0.5f, "LMF GAIN: -18 to +18 dB");
    knob(L::kCLmfQ, 's', kParamLmfQ, cyan, 0.0f, "LMF Q: 0.3 (wide) to 10 (narrow)");
    knob(L::kCHfFreq, 's', kParamHfFreq, cyan, 0.0f, "HF FREQ: 5-20 kHz");
    knob(L::kCHfGain, 's', kParamHfGain, amber, 0.5f, "HF GAIN: -18 to +18 dB");
    readout(L::kReadLfFreq, kParamLfFreq);
    readout(L::kReadLfGain, kParamLfGain);
    readout(L::kReadHmfFreq, kParamHmfFreq);
    readout(L::kReadHmfGain, kParamHmfGain);
    readout(L::kReadHmfQ, kParamHmfQ);
    readout(L::kReadLmfFreq, kParamLmfFreq);
    readout(L::kReadLmfGain, kParamLmfGain);
    readout(L::kReadLmfQ, kParamLmfQ);
    readout(L::kReadHfFreq, kParamHfFreq);
    readout(L::kReadHfGain, kParamHfGain);
    button(L::kBtnLfShelf, "btn_lfshelf.png", kParamLfBell, SB::Mode::Select, 0.0f, "LF SHELF: lifts / cuts everything below the frequency");
    button(L::kBtnLfBell, "btn_lfbell.png", kParamLfBell, SB::Mode::Select, 1.0f, "LF BELL: a bump / dip around the frequency");
    button(L::kBtnHfShelf, "btn_hfshelf.png", kParamHfBell, SB::Mode::Select, 0.0f, "HF SHELF: lifts / cuts everything above the frequency");
    button(L::kBtnHfBell, "btn_hfbell.png", kParamHfBell, SB::Mode::Select, 1.0f, "HF BELL: a bump / dip around the frequency");
    button(L::kBtnCharA, "btn_chara.png", kParamEqChar, SB::Mode::Select, 0.0f, "EQ CHARACTER A: the bells keep their width at any gain");
    button(L::kBtnCharB, "btn_charb.png", kParamEqChar, SB::Mode::Select, 1.0f, "EQ CHARACTER B: bells get narrower as you boost; shelves dip before they lift");
    button(L::kBtnEqSolo, "btn_eqsolo.png", kParamEqSolo, SB::Mode::Toggle, 1.0f, "EQ SOLO: hear only what the EQ adds or takes away");
    button(L::kBtnEqEnable, "btn_eqenable.png", kParamEqEnable, SB::Mode::Toggle, 1.0f, "EQ ENABLE: lit = the EQ is in");
    button(L::kBtnEqToSc, "btn_eqtosc.png", kParamEqToSc, SB::Mode::Toggle, 1.0f, "EQ TO SC: the EQ shapes what the dynamics hear instead of the sound");

    // ---- MASTER
    auto* fader = new hem::ui::VFader(rectOf(L::kFader), listener, static_cast<int32_t>(kParamOutput), bitmap("fader_cap.png"),
                                      static_cast<float>(defaults[kParamOutput]), cyan);
    fader->setScale(L::kFaderYTop, 0.5 * (L::kFaderYTop + L::kFaderYBottom), L::kFaderYBottom);
    fader->setSlot(L::kSlotCX, L::kSlotBottom, 6.0);
    fader->setCapOffsetY(1.5);
    fader->setTooltipText("OUTPUT: +18 to -36 dB, bottom = silent. Double-click = 0 dB, Shift = fine.");
    p.outMeter = new OutMeter(rectOf(L::kOutMeter));
    p.root->addView(p.outMeter);
    p.root->addView(fader);
    track(fader, kParamOutput);
    readout(L::kReadOutput, kParamOutput);
    p.widthKnob = knob(L::kCWidth, 'b', kParamWidth, cyan, 0.5f, "WIDTH: 0 % (mono) to 200 % above PROTECT LOWS");
    knob(L::kCProtect, 'b', kParamProtectLows, cyan, 0.0f, "PROTECT LOWS: below this frequency WIDTH leaves the stereo alone (20-500 Hz)");
    readout(L::kReadWidth, kParamWidth);
    readout(L::kReadProtect, kParamProtectLows);
    button(L::kBtnReverse, "btn_reverse.png", kParamReverse, SB::Mode::Toggle, 1.0f, "REVERSE L/R: swaps left and right");
    button(L::kBtnMaxWidth, "btn_maxwidth.png", kParamMaxWidth, SB::Mode::Toggle, 1.0f, "MAX WIDTH: as wide as it gets while staying mono-safe (overrides WIDTH)");
    button(L::kBtnVuIn, "btn_vuin.png", kParamVuSource, SB::Mode::Select, 0.0f, "VU SOURCE IN: the VU shows what comes into the strip");
    button(L::kBtnVuOut, "btn_vuout.png", kParamVuSource, SB::Mode::Select, 1.0f, "VU SOURCE OUT: the VU shows what leaves the strip");
    p.reset = new LitButton(rectOf(L::kBtnClipReset), bitmap("btn_clipreset.png"), act.clipReset, true);
    p.reset->setTooltipText("CLIP RESET: turns the CLIP lamp off");
    p.root->addView(p.reset);
    button(L::kBtnClassic, "btn_classic.png", kParamFamily, SB::Mode::Select, 0.0f, "FAMILY CLASSIC: HP 18 dB / octave, LP 12 dB / octave");
    button(L::kBtnExtended, "btn_extended.png", kParamFamily, SB::Mode::Select, 1.0f, "FAMILY EXTENDED: steeper filters, 24 dB / octave both");
    button(L::kBtnMaster, "btn_master.png", kParamBypass, SB::Mode::Toggle, 1.0f, "MASTER BYPASS: lit = processing, dark = bypassed (the untouched input)", true);

    // ---- bottom row
    p.root->addView(p.order);
    track(p.order, kParamOrder);
    button(L::kBtnRoutePre, "btn_routepre.png", kParamRouting, SB::Mode::Exact, 0.0f, "ROUTING PRE: the dynamics listen to the preamp output");
    button(L::kBtnRouteIns, "btn_routeins.png", kParamRouting, SB::Mode::Exact, 0.5f, "ROUTING INS: the dynamics listen to their own input (normal)");
    button(L::kBtnRoutePost, "btn_routepost.png", kParamRouting, SB::Mode::Exact, 1.0f, "ROUTING POST: the compressor listens to its own output (feedback, softer)");
    button(L::kBtnScInt, "btn_scint.png", kParamExtSc, SB::Mode::Select, 0.0f, "EXT SC INT: the dynamics listen inside the strip");
    button(L::kBtnScExt, "btn_scext.png", kParamExtSc, SB::Mode::Select, 1.0f, "EXT SC EXT: the dynamics listen to the host's side-chain input");
    p.vu = new VuNeedle(rectOf(L::kVu));
    p.root->addView(p.vu);
    p.clip = new ClipLamp(rectOf(L::kClipLamp));
    p.root->addView(p.clip);

    // ---- header: presets, A/B, undo, help
    p.preset = new PresetWindow(rectOf(L::kPresetName));
    p.root->addView(p.preset);
    const auto spot = [&](const L::Rect& r, const char* tip, std::function<void()> fn) {
        auto* h = new hem::ui::HotSpot(rectOf(r));
        h->setTooltipText(tip);
        h->setOnPress(std::move(fn));
        p.root->addView(h);
        return h;
    };
    spot(L::kHotPrev, "Previous preset", [a = act.stepPreset] { if (a) a(-1); });
    spot(L::kHotNext, "Next preset", [a = act.stepPreset] { if (a) a(+1); });
    spot(L::kHotSave, "SAVE: store the current settings as a new User preset", act.save);
    spot(L::kHotAB, "A / B: two settings to compare. Press to store this one and switch to the other.", act.ab);
    p.abLabel = new AbLabel(rectOf(L::kHotAB));
    p.root->addView(p.abLabel);
    spot(L::kHotUndo, "UNDO the last change (64 steps)", act.undo);
    spot(L::kHotRedo, "REDO", act.redo);
    p.help = new HelpOverlay(CRect(20, 70, L::kEditorW - 20, 560));
    const auto toggleHelp = [h = p.help] {
        h->setVisible(!h->isVisible());
        if (h->getParentView()) h->getParentView()->invalid();
    };
    spot(L::kHotHelp, "HELP: how every control works", toggleHelp);
    spot(L::kHotHelpText, "HELP: how every control works", toggleHelp);
    p.root->addView(p.help);
    p.refresh(data, 0.0);
    return p;
}

void ConsoleCorePanel::showHelp(bool on) {
    if (help) help->setVisible(on);
}

void ConsoleCorePanel::flash(const std::string& text) {
    flashText = text;
    flashUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1400);
}

void ConsoleCorePanel::refresh(const PanelData& data, double dt) {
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
        const float alpha = enabled ? 1.0f : 0.28f;
        if (v->getAlphaValue() != alpha) {
            v->setAlphaValue(alpha);
            v->invalid();
        }
        v->setMouseEnabled(enabled);
    };
    const bool thdOn = data.param(kParamThd) > 1e-6;       // PRE DRIVE only drives the analog stage
    const bool mw = data.param(kParamMaxWidth) > 0.5;      // MAX WIDTH sets the width itself
    grey(driveKnob, thdOn);
    grey(widthKnob, !mw);
    for (auto& [r, id] : readouts) {
        if (id == kParamWidth && mw) {
            r->set("AUTO");
            continue;
        }
        r->set(readoutText(id, data.param(id)), (id == kParamDrive && !thdOn));
    }
    // POST EQ lamp follows the order; the FILTER tile dims while its filters sit in the EQ block
    const auto o = orderFromIndex(listIndex(data.param(kParamOrder), kNumOrders));
    const auto pos = [&o](int b) { return static_cast<int>(std::find(o.begin(), o.end(), b) - o.begin()); };
    postEq->setLit(pos(kBlockDynamics) > pos(kBlockEq));
    order->setDimFilter(data.param(kParamFilterSplit) < 0.5);
    // meters: GR falls back at 30 dB / s, the output peak at 20 dB / s, both rise at once
    const double grT[2] = {data.param(kOutCompGr) * kGrMeterDb, data.param(kOutGateGr) * kGrMeterDb};
    for (int i = 0; i < 2; ++i) {
        double& g = grLevel[static_cast<std::size_t>(i)];
        if (dt <= 0.0 || grT[i] >= g) g = grT[i];
        else g = std::max(grT[i], g - 30.0 * dt);
        gr[static_cast<std::size_t>(i)]->set(g);
    }
    const double pk = std::max(meterDb(data.param(kOutPeakL)), meterDb(data.param(kOutPeakR)));
    if (dt <= 0.0 || pk >= outLevel) outLevel = pk;
    else outLevel = std::max(pk, outLevel - 20.0 * dt);
    outMeter->set(outLevel);
    vu->set(data.param(kOutVu) <= 0.0 ? -30.0 : vuDbFromNorm(data.param(kOutVu)));
    clip->set(data.param(kOutClip) > 0.5);
    preset->set(std::chrono::steady_clock::now() < flashUntil ? flashText : data.presetLabel());
    abLabel->set(data.abSlot());
}

// ================================================================================================ editor
ConsoleCoreEditor::ConsoleCoreEditor(ConsoleCoreController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API ConsoleCoreEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    ctl_->rescanUserPresets();
    PanelActions a;
    a.stepPreset = [this](int d) { ctl_->loadPreset(ctl_->currentPreset() + d); };
    a.save = [this] {
        const int i = ctl_->saveUserPreset();
        panel_.flash(i >= 0 ? "SAVED " + ctl_->presetName(i) : "COULD NOT SAVE");
    };
    a.ab = [this] { ctl_->toggleAB(); };
    a.undo = [this] { if (!ctl_->undo()) panel_.flash("NOTHING TO UNDO"); };
    a.redo = [this] { if (!ctl_->redo()) panel_.flash("NOTHING TO REDO"); };
    a.clipReset = [this] { ctl_->edit(kParamClipReset, ctl_->getParamNormalized(kParamClipReset) > 0.5 ? 0.0 : 1.0); };
    a.setOrder = [this](int idx) {
        ctl_->recordUndo();
        ctl_->edit(kParamOrder, listNorm(idx, kNumOrders));
    };
    panel_ = ConsoleCorePanel::build(*this, this, a);
    frame->addView(panel_.root);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33);
    return true;
}

void PLUGIN_API ConsoleCoreEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = ConsoleCorePanel{};
}

void ConsoleCoreEditor::onTimer() {
    if (!panel_.root) return;
    const auto now = std::chrono::steady_clock::now();
    const double dt = lastTick_.time_since_epoch().count() == 0 ? 0.033 : std::chrono::duration<double>(now - lastTick_).count();
    lastTick_ = now;
    panel_.refresh(*this, std::clamp(dt, 0.001, 0.2));
}

void ConsoleCoreEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id >= static_cast<ParamID>(kNumParams)) return;
    const double v = control->getValueNormalized();
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void ConsoleCoreEditor::controlBeginEdit(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id < static_cast<ParamID>(kSnapshotParams)) ctl_->recordUndo();
    ctl_->beginEdit(id);
}

void ConsoleCoreEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double ConsoleCoreEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }

std::string ConsoleCoreEditor::presetLabel() const {
    const int i = ctl_->currentPreset();
    return ctl_->presetName(i) + (ctl_->presetModified() ? " *" : "");
}

int ConsoleCoreEditor::abSlot() const { return ctl_->activeSlot(); }

} // namespace hem::ccore
