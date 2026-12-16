// HEM GraphicForge - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GraphicForgeEditor.h"

#include "GraphicForgeLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numbers>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::gforge {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }
// the faceplate alternates cyan and amber from band to band
const CColor& bandColour(int b) { return (b % 2 == 0) ? hem::ui::kCyan : hem::ui::kAmber; }
const CColor kAmberText{255, 176, 40, 255};
constexpr const char* kBandNames[kBands] = {"31 Hz", "63 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz"};

std::string dbText(double db) {
    char b[32];
    const double r = std::round(db * 10.0) / 10.0;
    std::snprintf(b, sizeof b, std::abs(r) < 0.05 ? "0.0" : "%+.1f", r);
    return b;
}
} // namespace

std::string formatValue(ParamID id, double v) {
    if (id < kBands) return std::string(kBandNames[id]) + " " + dbText(bandDbFromNorm(v)) + " dB";
    switch (id) {
    case kParamEqIn: return v > 0.5 ? "EQ IN" : "EQ OUT";
    case kParamAnalog: return v > 0.5 ? "ANALOG ON" : "ANALOG OFF";
    case kParamPolL: return v > 0.5 ? "LEFT INVERTED" : "LEFT NORMAL";
    case kParamPolR: return v > 0.5 ? "RIGHT INVERTED" : "RIGHT NORMAL";
    case kParamOutput: return "OUTPUT " + dbText(outDbFromNorm(v)) + " dB";
    case kParamBypass: return v > 0.5 ? "BYPASSED" : "PROCESSING";
    default: return "";
    }
}

// ================================================================================================ display views
// value + small "dB" in a readout box, LED-style glow
static void drawDbReadout(CDrawContext* ctx, const CRect& r, const std::string& value, const CColor& col, double size, bool withUnit = true) {
    const double unit = size * 0.62;
    const double valW = size * 0.56 * static_cast<double>(value.size());
    const double total = valW + (withUnit ? unit * 1.5 : 0.0);
    const double x0 = r.getCenter().x - total / 2.0;
    hem::ui::drawGlowText(ctx, CRect(x0, r.top, x0 + valW, r.bottom), value.c_str(), size, col, kRightText);
    if (withUnit) hem::ui::drawGlowText(ctx, CRect(x0 + valW + unit * 0.3, r.top + size * 0.12, x0 + total + 4, r.bottom), "dB", unit, col, kLeftText);
}

class BandReadout : public CView {
public:
    BandReadout(const CRect& r, int band) : CView(r), band_(band) {
        setTooltipText("The slider's level at its centre frequency. The EQ is solved so the sound really lands on this number "
                       "(within about 0.3 dB for musical curves).");
    }
    void set(double db) {
        const std::string t = dbText(db);
        if (t != text_) {
            text_ = t;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        drawDbReadout(ctx, getViewSize(), text_, band_ % 2 == 0 ? hem::ui::kCyan : kAmberText, 18.0);
        setDirty(false);
    }
private:
    int band_;
    std::string text_ = "0.0";
};

class ValueReadout : public CView {
public:
    explicit ValueReadout(const CRect& r) : CView(r) {}
    void set(const std::string& t) {
        if (t != text_) {
            text_ = t;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        drawDbReadout(ctx, getViewSize(), text_, hem::ui::kCyan, 19.0);
        setDirty(false);
    }
private:
    std::string text_ = "0.0";
};

// TRIM: the highest output peak since RESET. Clicking it trims OUTPUT so that peak lands at -1.0 dBFS.
class PeakReadout : public CView {
public:
    explicit PeakReadout(const CRect& r) : CView(r) {}
    void set(double heldDb) {
        char b[32];
        if (heldDb <= kMeterFloorDb + 0.05) std::snprintf(b, sizeof b, "--");
        else std::snprintf(b, sizeof b, "%.1f", heldDb);
        const bool over = heldDb > 0.0;
        if (b != text_ || over != over_) {
            text_ = b;
            over_ = over;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        CRect r = getViewSize();
        r.top += r.getHeight() * 0.32; // under the plate's PEAK label
        drawDbReadout(ctx, r, text_, over_ ? hem::ui::kRed : hem::ui::kCyan, 18.0, text_ != "--");
        setDirty(false);
    }
private:
    std::string text_ = "--";
    bool over_ = false;
};

// Live needle on the printed dBFS face, plus the clip lamp.
class VuNeedle : public CView {
public:
    VuNeedle(const CRect& r, int which) : CView(r), which_(which) {
        setTooltipText("OUTPUT PEAK: peak level of the output in dBFS on the printed scale (fast rise, 20 dB per second fall). "
                       "The red lamp lights when the output went over 0 dBFS; CLIP RESET turns it off.");
    }
    void set(double db, bool clip) {
        if (std::abs(db - db_) > 0.05 || clip != clip_) {
            db_ = db;
            clip_ = clip;
            invalid();
        }
    }
    double angleOf(double db) const {
        const auto& deg = L::kVuDeg[which_];
        if (db <= L::kVuDb[0]) return deg[0];
        for (int i = 1; i < 7; ++i)
            if (db <= L::kVuDb[i]) {
                const double t = (db - L::kVuDb[i - 1]) / (L::kVuDb[i] - L::kVuDb[i - 1]);
                return deg[i - 1] + t * (deg[i] - deg[i - 1]);
            }
        return deg[6];
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CPoint pivot(L::kVuPivotX[which_], L::kVuPivotY);
        const double a = angleOf(db_) * std::numbers::pi / 180.0;
        const CPoint tip(pivot.x + std::sin(a) * L::kVuNeedleLen, pivot.y - std::cos(a) * L::kVuNeedleLen);
        ctx->saveGlobalState();
        CRect clip = r;
        clip.inset(1.5, 1.5);
        ctx->setClipRect(clip);
        // shadow, then the needle
        ctx->setLineStyle(kLineSolid);
        ctx->setLineWidth(3.0);
        ctx->setFrameColor(CColor(60, 40, 10, 60));
        ctx->drawLine(CPoint(pivot.x + 2.0, pivot.y + 1.0), CPoint(tip.x + 2.0, tip.y + 1.0));
        ctx->setLineWidth(1.8);
        ctx->setFrameColor(CColor(18, 16, 14, 255));
        ctx->drawLine(pivot, tip);
        ctx->restoreGlobalState();
        // clip lamp, top right of the face
        const CRect lamp(r.right - 15.0, r.top + 5.0, r.right - 7.0, r.top + 13.0);
        ctx->setFillColor(clip_ ? CColor(255, 40, 30, 255) : CColor(90, 30, 25, 200));
        ctx->drawEllipse(lamp, kDrawFilled);
        if (clip_) {
            ctx->setFillColor(CColor(255, 60, 40, 70));
            CRect g = lamp;
            g.extend(4.0, 4.0);
            ctx->drawEllipse(g, kDrawFilled);
        }
        ctx->setFont(hem::ui::font(6.0));
        ctx->setFontColor(CColor(90, 60, 30, 230));
        ctx->drawString("CLIP", CRect(lamp.left - 22.0, lamp.top - 1.0, lamp.left - 2.0, lamp.bottom + 1.0), kRightText);
        setDirty(false);
    }
private:
    int which_;
    double db_ = -80.0;
    bool clip_ = false;
};

class PresetWindow : public CView {
public:
    explicit PresetWindow(const CRect& r) : CView(r) {
        setTooltipText("PRESET: the arrows step through the factory presets and your saved ones. A star means you changed it since loading.");
    }
    void set(const std::string& t) {
        if (t != text_) {
            text_ = t;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        CRect r = getViewSize();
        const double size = std::clamp(r.getWidth() * 1.75 / std::max<double>(1.0, static_cast<double>(text_.size())), 8.0, 13.0);
        hem::ui::drawGlowText(ctx, r, text_.c_str(), size, hem::ui::kCyan);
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
        const double cx = r.getCenter().x;
        const CRect a(cx - 15, r.top, cx - 4, r.bottom), s(cx - 4, r.top, cx + 4, r.bottom), b(cx + 4, r.top, cx + 15, r.bottom);
        const CColor dim(226, 229, 233, 255);
        ctx->setFont(hem::ui::font(11.5));
        if (slot_ == 0) hem::ui::drawGlowText(ctx, a, "A", 11.5, hem::ui::kCyan);
        else {
            ctx->setFontColor(dim);
            ctx->drawString("A", a, kCenterText, true);
        }
        ctx->setFontColor(dim);
        ctx->drawString("/", s, kCenterText, true);
        if (slot_ == 1) hem::ui::drawGlowText(ctx, b, "B", 11.5, hem::ui::kCyan);
        else {
            ctx->setFont(hem::ui::font(11.5));
            ctx->setFontColor(dim);
            ctx->drawString("B", b, kCenterText, true);
        }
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
            {"SLIDERS", "31 Hz to 16 kHz, -12 to +12 dB. Drag the cap, click the slot to jump, double-click for 0 dB,"},
            {"", "wheel = 0.5 dB steps, Shift + drag or Shift + wheel = fine. The ten filters are solved together, so each"},
            {"", "frequency really lands on the number its slider shows (within about 0.3 dB on musical curves)."},
            {"EQ IN / OUT", "All ten bands in or out (10 ms crossfade, no click)."},
            {"ANALOG", "Warm saturation after the EQ: about 1 % harmonics at -6 dBFS, quiet parts untouched."},
            {"POLARITY", "Flips the left or right channel upside down (fixes a stereo pair that cancels)."},
            {"OUTPUT", "-18 to +18 dB after everything."},
            {"TRIM", "Shows the highest output peak since RESET. Click the number to set OUTPUT so that peak lands at -1.0 dBFS."},
            {"OUTPUT PEAK", "Live peak needles in dBFS on the printed scale. The red lamp = went over 0 dBFS (CLIP RESET clears it)."},
            {"MASTER BYPASS", "Lit = processing. Dark = the untouched input."},
            {"PRESET", "The arrows step through the factory presets, then yours. A star = changed since it was loaded."},
            {"SAVE", "Stores the current settings as a new User preset (a small text file in your HEM presets folder)."},
            {"A / B", "Two settings to compare. Press to store this one and switch to the other."},
            {"UNDO / REDO", "Up to 64 steps.          FLAT: every slider back to 0 dB."},
        };
        ctx->setFont(hem::ui::font(13.0));
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString("HEM GRAPHICFORGE  -  HOW IT WORKS", CRect(r.left + 26.0, r.top + 16.0, r.right - 20.0, r.top + 34.0), kLeftText, true);
        ctx->setFont(hem::ui::font(9.5, false));
        ctx->setFontColor(CColor(150, 156, 164, 255));
        ctx->drawString("click anywhere to close", CRect(r.left + 20.0, r.top + 16.0, r.right - 26.0, r.top + 34.0), kRightText, true);
        double y = r.top + 46.0;
        for (const Line& l : lines) {
            ctx->setFont(hem::ui::font(11.0));
            ctx->setFontColor(hem::ui::kAmber);
            ctx->drawString(l.key, CRect(r.left + 26.0, y, r.left + 150.0, y + 16.0), kLeftText, true);
            ctx->setFont(hem::ui::font(11.0, false));
            ctx->setFontColor(hem::ui::kLabel);
            ctx->drawString(l.text, CRect(r.left + 150.0, y, r.right - 20.0, y + 16.0), kLeftText, true);
            y += 19.0;
        }
        ctx->setFont(hem::ui::font(10.0, false));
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
GraphicForgePanel GraphicForgePanel::build(const PanelData& data, IControlListener* listener, const PanelActions& act) {
    GraphicForgePanel p;
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("graphicforge_bg.png"));
    auto cap = bitmap("fader_cap.png");
    const L::Rect faders[kBands] = {L::kFader0, L::kFader1, L::kFader2, L::kFader3, L::kFader4, L::kFader5, L::kFader6, L::kFader7, L::kFader8, L::kFader9};
    const L::Rect reads[kBands] = {L::kReadout0, L::kReadout1, L::kReadout2, L::kReadout3, L::kReadout4,
                                   L::kReadout5, L::kReadout6, L::kReadout7, L::kReadout8, L::kReadout9};
    for (int b = 0; b < kBands; ++b) {
        auto* f = new hem::ui::VFader(rectOf(faders[b]), listener, kParamBand0 + b, cap, 0.5f, bandColour(b));
        f->setScale(L::kYPlus12, L::kY0, L::kYMinus12);
        f->setSlot(L::kBandX[b], L::kSlotBottom - 2.0, 10.0);
        f->setCapOffsetY(2.0);
        char tip[160];
        std::snprintf(tip, sizeof tip, "%s: -12 to +12 dB. Double-click = 0 dB, wheel = 0.5 dB, Shift = fine.", kBandNames[b]);
        f->setTooltipText(tip);
        p.root->addView(f);
        p.controls[static_cast<std::size_t>(b)] = f;
        p.readouts[static_cast<std::size_t>(b)] = new BandReadout(rectOf(reads[b]), b);
        p.root->addView(p.readouts[static_cast<std::size_t>(b)]);
    }
    // OUTPUT knob: the cap stays still, the pointer turns over the printed -18 .. +18 dB dial
    auto* knob = new hem::ui::FilmKnob(rectOf(L::kKnobOutput), listener, kParamOutput, bitmap("output_knob.png"), 128, 0.5f);
    knob->setSweep(-L::kKnobSweepDeg, L::kKnobSweepDeg);
    knob->setTooltipText("OUTPUT: -18 to +18 dB after everything. Double-click = 0 dB, Shift + drag = fine.");
    p.root->addView(knob);
    p.controls[kParamOutput] = knob;
    p.output = new ValueReadout(rectOf(L::kOutputReadout));
    p.root->addView(p.output);
    using SB = hem::ui::SelectButton;
    struct Pair { ParamID id; L::Rect on, off; const char* onRes; const char* offRes; const char* tipOn; const char* tipOff; };
    const Pair pairs[2] = {
        {kParamEqIn, L::kBtnEqIn, L::kBtnEqOut, "btn_eqin.png", "btn_eqout.png", "EQ IN: the ten bands are working", "EQ OUT: the ten bands are skipped (10 ms crossfade)"},
        {kParamAnalog, L::kBtnAnalogOn, L::kBtnAnalogOff, "btn_analogon.png", "btn_analogoff.png",
         "ANALOG ON: warm saturation after the EQ (about 1 % harmonics at -6 dBFS)", "ANALOG OFF: clean"},
    };
    for (int i = 0; i < 2; ++i) {
        const Pair& pr = pairs[i];
        auto* on = new SB(rectOf(pr.on), listener, static_cast<int32_t>(pr.id), bitmap(pr.onRes), SB::Mode::Select, 1.0f);
        auto* off = new SB(rectOf(pr.off), listener, static_cast<int32_t>(pr.id), bitmap(pr.offRes), SB::Mode::Select, 0.0f);
        on->setTooltipText(pr.tipOn);
        off->setTooltipText(pr.tipOff);
        p.root->addView(on);
        p.root->addView(off);
        p.controls[pr.id] = on;
        p.partners[static_cast<std::size_t>(i)] = off;
    }
    auto* pl = new SB(rectOf(L::kBtnPolL), listener, kParamPolL, bitmap("btn_poll.png"), SB::Mode::Toggle);
    auto* pr = new SB(rectOf(L::kBtnPolR), listener, kParamPolR, bitmap("btn_polr.png"), SB::Mode::Toggle);
    pl->setTooltipText("POLARITY L: lit = the left channel is turned upside down");
    pr->setTooltipText("POLARITY R: lit = the right channel is turned upside down");
    p.root->addView(pl);
    p.root->addView(pr);
    p.controls[kParamPolL] = pl;
    p.controls[kParamPolR] = pr;
    auto* mb = new SB(rectOf(L::kBtnMaster), listener, kParamBypass, bitmap("btn_master.png"), SB::Mode::Toggle, 1.0f, true);
    mb->setTooltipText("MASTER BYPASS: lit = processing, dark = bypassed (the untouched input)");
    p.root->addView(mb);
    p.controls[kParamBypass] = mb;
    // readouts and meters
    p.trim = new PeakReadout(rectOf(L::kTrimReadout));
    p.root->addView(p.trim);
    p.vu[0] = new VuNeedle(rectOf(L::kVuFace0), 0);
    p.vu[1] = new VuNeedle(rectOf(L::kVuFace1), 1);
    p.root->addView(p.vu[0]);
    p.root->addView(p.vu[1]);
    p.preset = new PresetWindow(rectOf(L::kPresetName));
    p.root->addView(p.preset);
    // the plate's own buttons
    const auto spot = [&](const L::Rect& r, const char* tip, std::function<void()> fn) {
        auto* h = new hem::ui::HotSpot(rectOf(r));
        h->setTooltipText(tip);
        h->setOnPress(std::move(fn));
        p.root->addView(h);
        return h;
    };
    spot(L::kHotPrev, "Previous preset", [a = act.stepPreset] { if (a) a(-1); });
    spot(L::kHotNext, "Next preset", [a = act.stepPreset] { if (a) a(+1); });
    p.saveSpot = spot(L::kHotSave, "SAVE: store the current settings as a new User preset", act.save);
    auto* ab = spot(L::kHotAB, "A / B: two settings to compare. Press to store this one and switch to the other.", act.ab);
    (void)ab;
    p.abLabel = new AbLabel(rectOf(L::kHotAB));
    p.root->addView(p.abLabel);
    spot(L::kHotUndo, "UNDO the last change (64 steps)", act.undo);
    spot(L::kHotRedo, "REDO", act.redo);
    spot(L::kHotFlat, "FLAT: every slider to 0 dB", act.flat);
    spot(L::kHotTrim, "TRIM: click to set OUTPUT so the held peak lands at -1.0 dBFS", act.trim);
    spot(L::kHotTrimReset, "RESET the peak hold", act.trimReset);
    spot(L::kHotClipReset, "CLIP RESET: turn the red clip lamps off", act.clipReset);
    p.help = new HelpOverlay(CRect(20, 100, L::kEditorW - 20, 470));
    spot(L::kHotHelp, "HELP", [h = p.help] {
        h->setVisible(!h->isVisible());
        if (h->getParentView()) h->getParentView()->invalid();
    });
    p.root->addView(p.help);
    p.refresh(data, 0.0);
    return p;
}

void GraphicForgePanel::showHelp(bool on) {
    if (help) help->setVisible(on);
}

void GraphicForgePanel::flash(const std::string& text) {
    flashText = text;
    flashUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1400);
}

void GraphicForgePanel::refresh(const PanelData& data, double dt) {
    const auto sync = [&](CControl* c, ParamID id) {
        if (!c || c->isEditing()) return;
        const auto v = static_cast<float>(data.param(id));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    };
    for (int i = 0; i < kNumParams; ++i) sync(controls[static_cast<std::size_t>(i)], static_cast<ParamID>(i));
    sync(partners[0], kParamEqIn);
    sync(partners[1], kParamAnalog);
    for (int b = 0; b < kBands; ++b) readouts[static_cast<std::size_t>(b)]->set(bandDbFromNorm(data.param(static_cast<ParamID>(kParamBand0 + b))));
    output->set(dbText(outDbFromNorm(data.param(kParamOutput))));
    trim->set(meterDb(data.param(kOutHeld)));
    const ParamID peaks[2] = {kOutPeakL, kOutPeakR}, clips[2] = {kOutClipL, kOutClipR};
    for (int c = 0; c < 2; ++c) {
        const double target = meterDb(data.param(peaks[c]));
        double& n = needleDb[static_cast<std::size_t>(c)];
        if (dt <= 0.0 || target >= n) n = target;          // fast rise
        else n = std::max(target, n - 20.0 * dt);          // 20 dB per second fall
        vu[static_cast<std::size_t>(c)]->set(n, data.param(clips[c]) > 0.5);
    }
    preset->set(std::chrono::steady_clock::now() < flashUntil ? flashText : data.presetLabel());
    abLabel->set(data.abSlot());
}

// ================================================================================================ editor
GraphicForgeEditor::GraphicForgeEditor(GraphicForgeController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API GraphicForgeEditor::open(void* parent, const PlatformType& platformType) {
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
    a.flat = [this] {
        ctl_->recordUndo();
        for (int b = 0; b < kBands; ++b) ctl_->edit(static_cast<ParamID>(kParamBand0 + b), 0.5);
    };
    a.trim = [this] {
        const double held = meterDb(ctl_->getParamNormalized(kOutHeld));
        if (held <= kMeterFloorDb + 0.05) {
            panel_.flash("PLAY AUDIO FIRST");
            return;
        }
        ctl_->recordUndo();
        const double now = outDbFromNorm(ctl_->getParamNormalized(kParamOutput));
        const double target = std::clamp(now + (-1.0 - held), kOutMinDb, kOutMaxDb);
        ctl_->edit(kParamOutput, normFromOutDb(target));
        ctl_->sendReset(1);
        panel_.flash("OUTPUT " + dbText(target) + " dB");
    };
    a.trimReset = [this] { ctl_->sendReset(1); };
    a.clipReset = [this] { ctl_->sendReset(2); };
    panel_ = GraphicForgePanel::build(*this, this, a);
    frame->addView(panel_.root);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33);
    return true;
}

void PLUGIN_API GraphicForgeEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = GraphicForgePanel{};
}

void GraphicForgeEditor::onTimer() {
    if (!panel_.root) return;
    const auto now = std::chrono::steady_clock::now();
    const double dt = lastTick_.time_since_epoch().count() == 0 ? 0.033 : std::chrono::duration<double>(now - lastTick_).count();
    lastTick_ = now;
    panel_.refresh(*this, std::clamp(dt, 0.001, 0.2));
}

void GraphicForgeEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id >= static_cast<ParamID>(kNumParams)) return;
    const double v = control->getValueNormalized();
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void GraphicForgeEditor::controlBeginEdit(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id < static_cast<ParamID>(kSnapshotParams)) ctl_->recordUndo();
    ctl_->beginEdit(id);
}

void GraphicForgeEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double GraphicForgeEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }

std::string GraphicForgeEditor::presetLabel() const {
    const int i = ctl_->currentPreset();
    return ctl_->presetName(i) + (ctl_->presetModified() ? " *" : "");
}

int GraphicForgeEditor::abSlot() const { return ctl_->activeSlot(); }

} // namespace hem::gforge
