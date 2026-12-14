// HEM CounterWave Render - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RenderEditor.h"

#include "RenderLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cfileselector.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::render {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }

const char* nameOf(ParamID id) {
    switch (id) {
    case kParamDenoise: return "DE-NOISE";
    case kParamDeclip: return "DE-CLIP";
    case kParamDeclick: return "DE-CLICK";
    case kParamHum: return "DE-HUM";
    case kParamSpectral: return "SPECTRAL";
    case kParamDeep: return "CLEAN MODE";
    case kParamDepth: return "RESTORATION DEPTH";
    case kParamGain: return "OUTPUT GAIN";
    case kParamGuard: return "BUDGET GUARD";
    case kParamBypass: return "BYPASS";
    case kParamMonitor: return "MONITOR";
    case kParamGapMethod: return "GAP METHOD";
    case kParamAiRecipe: return "AI REBUILD";
    default: return "";
    }
}

std::string formatValue(ParamID id, double v) {
    char b[96];
    switch (id) {
    case kParamDeep: return std::string(nameOf(id)) + ": " + (v > 0.5 ? "DEEP" : "GENTLE");
    case kParamGain: std::snprintf(b, sizeof b, "%s %+.1f dB", nameOf(id), gainDbFromNorm(v)); return b;
    case kParamGuard:
    case kParamBypass: return std::string(nameOf(id)) + (v > 0.5 ? " ON" : " OFF");
    case kParamMonitor: return std::string("MONITOR: ") + (v > 0.5 ? "REMOVED (what was taken out)" : "RESTORED");
    case kParamGapMethod: {
        static const char* n[kGapMethods] = {"LSAR (app default)", "FORWARD / BACKWARD AR", "REFEREE (app contenders)", "REFEREE + FORWARD / BACKWARD AR"};
        return std::string("DE-CLICK GAP METHOD: ") + n[listIndex(v, kGapMethods)];
    }
    case kParamAiRecipe: {
        static const char* n[kAiChoices] = {"OFF", "VOCALS", "GUITAR", "BASS", "KEYS", "SYNTH", "ORCHESTRAL", "DRUMS", "PERCUSSION"};
        const int i = listIndex(v, kAiChoices);
        return std::string("AI REBUILD: ") + n[i] + (i > 0 ? " (replaces the DSP modules; DEPTH mixes it in)" : "");
    }
    default: std::snprintf(b, sizeof b, "%s %.0f %%", nameOf(id), v * 100.0); return b;
    }
}

State stateFrom(double norm) { return static_cast<State>(std::clamp(static_cast<int>(std::lround(norm * 8.0)), 0, 8)); }

SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }
} // namespace

// ================================================================================================ display views
class RenderScreen : public CView {
public:
    explicit RenderScreen(const CRect& r) : CView(r) {}
    void set(const Snapshot* s, State st, double capturedSec, const std::string& readout, const std::string& message) {
        snap_ = s ? *s : Snapshot{};
        has_ = s != nullptr;
        state_ = st;
        captured_ = capturedSec;
        readout_ = readout;
        message_ = message;
        if (has_ && !snap_.planText.empty()) {
            std::string tip = snap_.planText.substr(0, 1800);
            if (tip != tip_) {
                tip_ = tip;
                setTooltipText(tip_.c_str());
            }
        }
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        // spectrum area
        const CRect sp(r.left + 6, r.top + 17, r.right - 6, r.bottom - 15);
        const double fs = has_ ? 0.0 : 0.0;
        (void)fs;
        ctx->setLineWidth(1.0);
        ctx->setFrameColor(CColor(0, 240, 255, 28));
        for (int db = -80; db <= -20; db += 20) {
            const double y = sp.top + (-10.0 - db) / 80.0 * sp.getHeight();
            ctx->drawLine(CPoint(sp.left, y), CPoint(sp.right, y));
        }
        // frequency grid at 100 Hz, 1 kHz, 10 kHz (log axis 20 Hz .. 24 kHz)
        const double lo = 20.0, hi = 24000.0;
        ctx->setFont(hem::ui::font(7.5, false));
        for (double f : {100.0, 1000.0, 10000.0}) {
            const double x = sp.left + std::log(f / lo) / std::log(hi / lo) * sp.getWidth();
            ctx->setFrameColor(CColor(0, 240, 255, 28));
            ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
            ctx->setFontColor(CColor(0, 240, 255, 110));
            ctx->drawString(f >= 1000.0 ? (f >= 10000.0 ? "10k" : "1k") : "100", CRect(x + 2, sp.bottom - 10, x + 30, sp.bottom), kLeftText);
        }
        const auto yOf = [&](float db) { return sp.top + std::clamp((-10.0 - db) / 80.0, 0.0, 1.0) * sp.getHeight(); };
        if (has_ && snap_.spectrumIn.size() == static_cast<std::size_t>(kSpectrumBands)) {
            const double bw = sp.getWidth() / kSpectrumBands;
            for (int i = 0; i < kSpectrumBands; ++i) {
                const double y = yOf(snap_.spectrumIn[static_cast<std::size_t>(i)]);
                const CRect bar(sp.left + i * bw + 0.5, y, sp.left + (i + 1) * bw - 0.5, sp.bottom);
                ctx->setFillColor(CColor(0, 240, 255, 150));
                ctx->drawRect(bar, kDrawFilled);
            }
            if (snap_.spectrumOut.size() == static_cast<std::size_t>(kSpectrumBands)) {
                CDrawContext::LineList lines;
                CPoint prev(sp.left + 0.5 * bw, yOf(snap_.spectrumOut[0]));
                for (int i = 1; i < kSpectrumBands; ++i) {
                    const CPoint p(sp.left + (i + 0.5) * bw, yOf(snap_.spectrumOut[static_cast<std::size_t>(i)]));
                    lines.emplace_back(prev, p);
                    prev = p;
                }
                ctx->setLineWidth(1.4);
                ctx->setFrameColor(hem::ui::kAmber);
                ctx->drawLines(lines);
            }
        } else {
            ctx->setFont(hem::ui::font(9.0));
            ctx->setFontColor(CColor(0, 240, 255, 170));
            const char* hint = state_ == State::Armed ? "ARMED: PLAY THE CLIP IN YOUR DAW"
                               : state_ == State::Capturing ? "CAPTURING... PRESS ANALYZE WHEN THE CLIP IS DONE"
                                                            : "PRESS ANALYZE, THEN PLAY THE CLIP";
            ctx->drawString(hint, sp, kCenterText);
        }
        // top line: state + capture length, right: readout or result
        ctx->setFont(hem::ui::font(8.5));
        char left[96];
        std::snprintf(left, sizeof left, "%s  %.1f s", toString(state_), captured_);
        ctx->setFontColor(hem::ui::kAmber);
        ctx->drawString(left, CRect(r.left + 6, r.top + 3, r.left + 170, r.top + 15), kLeftText);
        std::string right = readout_;
        if (right.empty() && has_ && snap_.dnaChecks > 0) {
            char b[96];
            std::snprintf(b, sizeof b, "DNA %d/%d  BUDGET %.0f%%  %.1f dB", snap_.dnaPassed, snap_.dnaChecks, snap_.budgetWorstSpent * 100.0,
                          snap_.changeDbReSong);
            right = b;
        }
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString(right.c_str(), CRect(r.left + 150, r.top + 3, r.right - 6, r.top + 15), kRightText);
        // bottom line: plain-English status
        ctx->setFont(hem::ui::font(7.5, false));
        ctx->setFontColor(hem::ui::kLabel);
        const std::string& st = !message_.empty() ? message_ : (has_ ? snap_.status : std::string("Ready."));
        ctx->drawString(st.c_str(), CRect(r.left + 6, r.bottom - 13, r.right - 6, r.bottom - 2), kLeftText);
        setDirty(false);
    }

private:
    Snapshot snap_;
    bool has_ = false;
    State state_ = State::Empty;
    double captured_ = 0.0;
    std::string readout_, message_, tip_;
};

class RenderScope : public CView {
public:
    explicit RenderScope(const CRect& r) : CView(r) {}
    void set(const Snapshot* s) {
        mid_ = s ? s->scopeMid : std::vector<float>{};
        side_ = s ? s->scopeSide : std::vector<float>{};
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const CPoint c = r.getCenter();
        ctx->setDrawMode(kAntiAliasing);
        ctx->setLineWidth(1.0);
        ctx->setFrameColor(CColor(0, 240, 255, 40));
        ctx->drawLine(CPoint(r.left + 4, r.top + 4), CPoint(r.right - 4, r.bottom - 4));
        ctx->drawLine(CPoint(r.left + 4, r.bottom - 4), CPoint(r.right - 4, r.top + 4));
        double pk = 1e-9;
        for (std::size_t i = 0; i < mid_.size() && i < side_.size(); ++i)
            pk = std::max({pk, static_cast<double>(std::abs(mid_[i])), static_cast<double>(std::abs(side_[i]))});
        const double sc = (r.getHeight() / 2.0 - 3.0) / pk;
        ctx->setFillColor(CColor(0, 240, 255, 170));
        for (std::size_t i = 0; i < mid_.size() && i < side_.size(); ++i) {
            const double x = c.x + side_[i] * sc, y = c.y - mid_[i] * sc;
            ctx->drawRect(CRect(x - 0.7, y - 0.7, x + 0.7, y + 0.7), kDrawFilled);
        }
        ctx->setFont(hem::ui::font(6.5, false));
        ctx->setFontColor(CColor(0, 240, 255, 110));
        ctx->drawString("STEREO", CRect(r.left + 3, r.top + 1, r.right, r.top + 9), kLeftText);
        setDirty(false);
    }
private:
    std::vector<float> mid_, side_;
};

class RenderWave : public CView {
public:
    explicit RenderWave(const CRect& r) : CView(r) {}
    void set(const Snapshot* s) {
        wave_ = s ? s->removedWave : std::vector<float>{};
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double cy = r.getCenter().y;
        ctx->setDrawMode(kAntiAliasing);
        ctx->setLineWidth(1.0);
        ctx->setFrameColor(CColor(0, 240, 255, 40));
        ctx->drawLine(CPoint(r.left + 3, cy), CPoint(r.right - 3, cy));
        double pk = 0.0;
        for (float v : wave_) pk = std::max(pk, static_cast<double>(std::abs(v)));
        if (pk > 0.0 && wave_.size() > 1) {
            const double sc = (r.getHeight() / 2.0 - 3.0) / pk;
            CDrawContext::LineList lines;
            const double w = r.getWidth() - 6.0;
            CPoint prev(r.left + 3, cy - wave_[0] * sc);
            for (std::size_t i = 1; i < wave_.size(); ++i) {
                const CPoint p(r.left + 3 + w * static_cast<double>(i) / static_cast<double>(wave_.size() - 1), cy - wave_[i] * sc);
                lines.emplace_back(prev, p);
                prev = p;
            }
            ctx->setLineWidth(1.2);
            ctx->setFrameColor(hem::ui::kCyan);
            ctx->drawLines(lines);
            char b[32];
            std::snprintf(b, sizeof b, "%.1f dBFS", 20.0 * std::log10(pk));
            ctx->setFont(hem::ui::font(6.5, false));
            ctx->setFontColor(CColor(255, 140, 0, 200));
            ctx->drawString(b, CRect(r.left + 3, r.bottom - 9, r.right - 3, r.bottom - 1), kRightText);
        }
        ctx->setFont(hem::ui::font(6.5, false));
        ctx->setFontColor(CColor(0, 240, 255, 110));
        ctx->drawString("REMOVED", CRect(r.left + 3, r.top + 1, r.right, r.top + 9), kLeftText);
        setDirty(false);
    }
private:
    std::vector<float> wave_;
};

class RenderMeters : public CView {
public:
    explicit RenderMeters(const CRect& r) : CView(r) {
        setTooltipText("MUSICAL DNA - PASS: share of the Musical DNA checks the restored clip passes; MARGIN: how far the worst "
                       "check stays from its limit.\nCORRECTION BUDGET - USED: the largest share of any budget item spent; CHANGE: "
                       "energy of what was changed, -60 dB (bottom) to 0 dB re song (top). All measured after RENDER.");
    }
    void set(double dnaPass, double dnaMargin, double budget, double change, bool valid) {
        v_[0] = dnaPass;
        v_[1] = dnaMargin;
        v_[2] = budget;
        v_[3] = change;
        valid_ = valid;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const double colW = 20.0, top = r.top + 10.0, bottom = r.bottom - 22.0;
        const double xs[4] = {r.left + 18.0, r.left + 58.0, r.right - 78.0, r.right - 38.0};
        const char* names[4] = {"PASS", "MARGIN", "USED", "CHANGE"};
        for (int i = 0; i < 4; ++i) {
            const CRect col(xs[i], top, xs[i] + colW, bottom);
            hem::ui::drawLedColumn(ctx, col, valid_ ? v_[i] : 0.0, 20, i >= 2);
            ctx->setFont(hem::ui::font(7.0));
            ctx->setFontColor(hem::ui::kLabel);
            ctx->drawString(names[i], CRect(col.left - 12, bottom + 4, col.right + 12, bottom + 14), kCenterText);
        }
        // shared percentage scales between the column pairs
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setFontColor(CColor(196, 201, 208, 170));
        for (int k = 0; k <= 4; ++k) {
            const double y = bottom - (bottom - top) * k / 4.0;
            char b[8];
            std::snprintf(b, sizeof b, "%d", k * 25);
            ctx->drawString(b, CRect(r.left + 38, y - 5, r.left + 58, y + 5), kCenterText);
            ctx->drawString(b, CRect(r.right - 58, y - 5, r.right - 38, y + 5), kCenterText);
        }
        ctx->setFrameColor(CColor(42, 48, 60, 255));
        ctx->setLineWidth(1.0);
        ctx->drawLine(CPoint(r.getCenter().x, top), CPoint(r.getCenter().x, bottom));
        setDirty(false);
    }
private:
    double v_[4] = {0, 0, 0, 0};
    bool valid_ = false;
};

// ================================================================================================ PRIVATE BUILD chips
// Small selector under the screen: click = next choice, right-click = previous. Shows "LABEL  VALUE".
class ChipSelector : public CControl {
public:
    ChipSelector(const CRect& r, IControlListener* l, int32_t ctlTag, const char* label, std::vector<std::string> names)
        : CControl(r, l, ctlTag), label_(label), names_(std::move(names)) {}
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const int n = static_cast<int>(names_.size());
        const int i = listIndex(getValueNormalized(), n);
        auto* path = ctx->createRoundRectGraphicsPath(CRect(r.left + 0.5, r.top + 0.5, r.right - 0.5, r.bottom - 0.5), 4.0);
        if (path) {
            ctx->setFillColor(hem::ui::kGunmetal);
            ctx->drawGraphicsPath(path, CDrawContext::kPathFilled);
            ctx->setFrameColor(i > 0 ? hem::ui::kAmber : hem::ui::kTitanium);
            ctx->setLineWidth(1.0);
            ctx->drawGraphicsPath(path, CDrawContext::kPathStroked);
            path->forget();
        }
        ctx->setFont(hem::ui::font(7.5));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString(label_.c_str(), CRect(r.left + 6, r.top, r.left + 70, r.bottom), kLeftText);
        ctx->setFontColor(i > 0 ? hem::ui::kAmber : hem::ui::kCyan);
        ctx->drawString(names_[static_cast<std::size_t>(i)].c_str(), CRect(r.left + 60, r.top, r.right - 6, r.bottom), kRightText);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        const int n = static_cast<int>(names_.size());
        int i = listIndex(getValueNormalized(), n);
        i = e.buttonState.isRight() ? (i + n - 1) % n : (i + 1) % n;
        beginEdit();
        setValueNormalized(static_cast<float>(listNorm(i, n)));
        valueChanged();
        endEdit();
        invalid();
        e.consumed = true;
    }
    CLASS_METHODS(ChipSelector, CControl)
private:
    std::string label_;
    std::vector<std::string> names_;
};

// AI PACK: shows the chosen folder's name; click opens a folder chooser.
class ChipButton : public CView {
public:
    explicit ChipButton(const CRect& r) : CView(r) {}
    void setText(const std::string& t) {
        if (t != text_) {
            text_ = t;
            invalid();
        }
    }
    void setOnClick(std::function<void()> fn) { onClick_ = std::move(fn); }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        auto* path = ctx->createRoundRectGraphicsPath(CRect(r.left + 0.5, r.top + 0.5, r.right - 0.5, r.bottom - 0.5), 4.0);
        if (path) {
            ctx->setFillColor(hem::ui::kGunmetal);
            ctx->drawGraphicsPath(path, CDrawContext::kPathFilled);
            ctx->setFrameColor(hem::ui::kTitanium);
            ctx->setLineWidth(1.0);
            ctx->drawGraphicsPath(path, CDrawContext::kPathStroked);
            path->forget();
        }
        ctx->setFont(hem::ui::font(7.5));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString("AI PACK", CRect(r.left + 6, r.top, r.left + 50, r.bottom), kLeftText);
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString(text_.c_str(), CRect(r.left + 46, r.top, r.right - 6, r.bottom), kRightText);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (onClick_) onClick_();
        e.consumed = true;
    }
private:
    std::string text_;
    std::function<void()> onClick_;
};

// ================================================================================================ panel
RenderPanel RenderPanel::build(const PanelData& data, IControlListener* listener) {
    RenderPanel p;
    auto bg = bitmap("render_bg.png");
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bg);
    constexpr int kFrames = 128;
    const double arcR = L::kKnobRadius.w / 2.0 + 2.0;

    struct K { ParamID id; L::Rect r; };
    for (const K& k : {K{kParamDenoise, L::kKnobNoise}, K{kParamDeclip, L::kKnobDeclip}, K{kParamDeclick, L::kKnobDeclick},
                       K{kParamHum, L::kKnobHum}, K{kParamSpectral, L::kKnobSpectral}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames, 0.0f);
        c->setArcRadius(arcR);
        c->setTooltipText(nameOf(k.id));
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* space = new hem::ui::NotBuiltKnob(rectOf(L::kKnobSpace), knob, kFrames,
                                            "SPACE RECLAIM (de-reverb) is not in this engine kit yet. It arrives with CounterWave v1.2.0; "
                                            "until then this knob does nothing and is not a parameter.");
    p.root->addView(space);

    auto* deep = new hem::ui::HFader(rectOf(L::kSliderDeep), listener, kParamDeep, handle, 0.0f, 1);
    auto* depth = new hem::ui::HFader(rectOf(L::kSliderDepth), listener, kParamDepth, handle, 0.0f);
    auto* gain = new hem::ui::HFader(rectOf(L::kSliderGain), listener, kParamGain, handle, 0.5f, 0, true);
    deep->setTooltipText("CLEAN MODE: GENTLE or DEEP spectral cleaning");
    depth->setTooltipText("RESTORATION DEPTH: master strength of every module (0 = nothing changes)");
    gain->setTooltipText("OUTPUT GAIN: -12 to +12 dB (double-click = 0 dB)");
    for (auto* f : {deep, depth, gain}) {
        p.root->addView(f);
        p.controls[static_cast<std::size_t>(f->getTag())] = f;
    }
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamGuard, L::kToggleGuard, "BUDGET GUARD: the Correction Budget backs off or rejects a stage that changes the song too much"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: output = input, bit for bit"},
                       T{kParamMonitor, L::kToggleMonitor, "MONITOR: up = hear only what was REMOVED, down = RESTORED"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.analyze = new hem::ui::LampButton(rectOf(L::kBtnAnalyze), bitmap("btn_analyze.png"));
    p.render = new hem::ui::LampButton(rectOf(L::kBtnRender), bitmap("btn_render.png"));
    p.analyze->setTooltipText("ANALYZE: 1st press arms the capture (then play the clip), 2nd press stops it and scans the clip");
    p.render->setTooltipText("RENDER: approves the plan on the screen and renders the clip with the CounterWave engines");
    p.root->addView(p.analyze);
    p.root->addView(p.render);

    p.screen = new RenderScreen(rectOf(L::kScreenMain));
    p.scope = new RenderScope(rectOf(L::kScreenScope));
    p.wave = new RenderWave(rectOf(L::kScreenWave));
    p.meters = new RenderMeters(rectOf(L::kMeters));
    for (CView* v : std::initializer_list<CView*>{p.screen, p.scope, p.wave, p.meters}) {
        v->setMouseEnabled(true);
        p.root->addView(v);
    }
    p.space = space;
    // PRIVATE BUILD: three chips in the free strip under the screen
    {
        constexpr double y0 = 233.0, y1 = 255.0;
        auto* gap = new ChipSelector(CRect(565, y0, 715, y1), listener, kParamGapMethod, "GAP METHOD", {"LSAR", "FWD/BWD AR", "REFEREE", "REF+FWD/BWD"});
        gap->setTooltipText("GAP METHOD (private build): how DE-CLICK rebuilds a click gap. LSAR = the app's default; FWD/BWD AR = forward/backward "
                            "AR extrapolation; REFEREE = per-gap holdout contest (app); REF+FWD/BWD = the contest with forward/backward AR added. "
                            "Click = next, right-click = previous");
        auto* ai = new ChipSelector(CRect(722, y0, 872, y1), listener, kParamAiRecipe, "AI REBUILD",
                                    {"OFF", "VOCALS", "GUITAR", "BASS", "KEYS", "SYNTH", "ORCHESTRA", "DRUMS", "PERC"});
        ai->setTooltipText("AI REBUILD (private build): the app's neural stem rebuild for this kind of track. Replaces the DSP modules; "
                           "RESTORATION DEPTH mixes it in. Needs the AI PACK folder. Click = next, right-click = previous");
        p.aiPack = new ChipButton(CRect(879, y0, 994, y1));
        p.aiPack->setTooltipText("AI PACK (private build): the folder with the .onnx models and onnxruntime.dll. Click to choose it");
        for (CControl* c : std::initializer_list<CControl*>{gap, ai}) {
            p.root->addView(c);
            p.controls[static_cast<std::size_t>(c->getTag())] = c;
        }
        p.root->addView(p.aiPack);
    }
    p.refresh(data, false);
    return p;
}

void RenderPanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void RenderPanel::showMessage(const std::string& text) {
    messageText = text;
    messageUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(5000);
}

void RenderPanel::refresh(const PanelData& data, bool blink) {
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CControl* c = controls[i];
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(static_cast<ParamID>(i)));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    const State st = stateFrom(data.param(kOutState));
    using Lamp = hem::ui::LampButton::Lamp;
    Lamp a = Lamp::Off, r = Lamp::Off;
    switch (st) {
    case State::Empty:
    case State::Captured: a = Lamp::On; break;
    case State::Armed:
    case State::Capturing:
    case State::Analyzing: a = Lamp::Blink; break;
    case State::PlanReady: r = Lamp::On; break;
    case State::Rendering: r = Lamp::Blink; break;
    case State::Rendered:
    case State::Failed: break;
    }
    if (analyze) analyze->setLamp(a, blink);
    if (render) render->setLamp(r, blink);
    const auto now = std::chrono::steady_clock::now();
    const std::string readout = now < readoutUntil ? readoutText : std::string();
    const std::string message = now < messageUntil ? messageText : std::string();
    const Snapshot* snap = data.snapshot();
    if (screen) screen->set(snap, st, data.param(kOutCaptured) * kMaxCaptureSeconds, readout, message);
    if (scope) scope->set(snap);
    if (wave) wave->set(snap && snap->state == State::Rendered ? snap : nullptr);
    if (aiPack) { // PRIVATE BUILD
        const std::string d = data.aiPackDir();
        const auto cut = d.find_last_of("/\\");
        aiPack->setText(d.empty() ? "AUTO" : (cut == std::string::npos ? d : d.substr(cut + 1)));
    }
    if (meters)
        meters->set(data.param(kOutDnaPass), data.param(kOutDnaMargin), data.param(kOutBudgetUsed), data.param(kOutChange),
                    st == State::Rendered);
}

// ================================================================================================ editor
RenderEditor::RenderEditor(RenderController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API RenderEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = RenderPanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        if (auto* k = dynamic_cast<hem::ui::FilmKnob*>(c))
            k->setReadout([this](CControl* cc) { panel_.showReadout(formatValue(static_cast<ParamID>(cc->getTag()), cc->getValueNormalized())); });
        if (auto* f = dynamic_cast<hem::ui::HFader*>(c))
            f->setReadout([this](CControl* cc) { panel_.showReadout(formatValue(static_cast<ParamID>(cc->getTag()), cc->getValueNormalized())); });
    }
    panel_.space->setOnClick([this](const std::string&) {
        panel_.showMessage("SPACE RECLAIM (de-reverb) is not built yet: it arrives with CounterWave v1.2.0.");
    });
    panel_.aiPack->setOnClick([this] { // PRIVATE BUILD: choose the AI pack folder
        auto* sel = CNewFileSelector::create(frame, CNewFileSelector::kSelectDirectory);
        if (!sel) return;
        sel->setTitle("Choose the AI Rebuild folder (models + onnxruntime.dll)");
        if (!ctl_->aiPackDir().empty()) sel->setInitialDirectory(ctl_->aiPackDir().c_str());
        sel->run([this](CNewFileSelector* fs) {
            if (fs->getNumSelectedFiles() > 0) {
                ctl_->setAiPackDir(fs->getSelectedFile(0));
                panel_.showMessage("AI PACK: " + ctl_->aiPackDir());
            }
        });
        sel->forget();
    });
    panel_.analyze->setOnPress([this](bool down) { ctl_->pressButton(kParamAnalyze, down); });
    panel_.render->setOnPress([this](bool down) { ctl_->pressButton(kParamRender, down); });
    frame->enableTooltips(true);
    frame->open(parent, platformType);
    ctl_->setSnapshotListener([this] { panel_.refresh(*this, (tick_ / 12) % 2 == 0); });
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33, true);
    ctl_->requestSnapshot();
    return true;
}

void PLUGIN_API RenderEditor::close() {
    timer_ = nullptr;
    ctl_->editorClosed();
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = RenderPanel{};
}

void RenderEditor::onTimer() {
    ++tick_;
    if (tick_ % 5 == 0) ctl_->requestSnapshot(); // the processor answers only when something changed
    panel_.refresh(*this, (tick_ / 12) % 2 == 0);
}

void RenderEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    const double v = control->getValueNormalized();
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
    if (id == kParamGuard || id == kParamBypass || id == kParamMonitor || id == kParamDeep || id == kParamGapMethod || id == kParamAiRecipe)
        panel_.showReadout(formatValue(id, v));
}

void RenderEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void RenderEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double RenderEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const Snapshot* RenderEditor::snapshot() const { return ctl_->hasSnapshot() ? &ctl_->snapshot() : nullptr; }
std::string RenderEditor::aiPackDir() const { return ctl_->aiPackDir(); }

} // namespace hem::render
