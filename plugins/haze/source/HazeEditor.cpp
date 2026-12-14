// HEM Haze Clean - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HazeEditor.h"

#include "HazeLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::haze {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const char* nameOf(ParamID id) {
    switch (id) {
    case kParamThreshold: return "THRESHOLD";
    case kParamDepth: return "HAZE DEPTH";
    case kParamFocus: return "HF FOCUS";
    case kParamTransient: return "TRANSIENT PRESERVE";
    case kParamSmoothing: return "SMOOTHING";
    case kParamBudget: return "BUDGET LIMIT";
    case kParamMix: return "MIX";
    case kParamMode: return "MODE";
    case kParamBypass: return "BYPASS";
    case kParamListen: return "LISTEN";
    case kParamAutoClean: return "AUTO CLEAN";
    default: return "";
    }
}
const char* smoothName(int r) { return r == 0 ? "FAST (no smoothing)" : r == 1 ? "NATURAL (3 x 3, app)" : "DEEP (5 x 5)"; }
} // namespace

std::string formatValue(ParamID id, double v) {
    char b[112];
    const double c = std::clamp(v, 0.0, 1.0);
    switch (id) {
    case kParamThreshold: {
        const double db = kThrMinDb + c * (kThrMaxDb - kThrMinDb);
        std::snprintf(b, sizeof b, "THRESHOLD %+.1f dB on the haze floor%s", db, std::abs(db) < 0.05 ? " (app)" : "");
        return b;
    }
    case kParamDepth: std::snprintf(b, sizeof b, c == 0.0 ? "HAZE DEPTH 0 %% (no change)" : "HAZE DEPTH %.0f %% (app Gentle 51, Deep 100)", c * 100.0); return b;
    case kParamFocus: std::snprintf(b, sizeof b, "HF FOCUS %.2f kHz (full cleaning above, ramp from %.2f kHz)", focusHzFromNorm(c) / 1000.0, focusHzFromNorm(c) / 2500.0); return b;
    case kParamTransient: std::snprintf(b, sizeof b, "TRANSIENT PRESERVE %.0f %% (50 %% = app)", c * 100.0); return b;
    case kParamSmoothing: return std::string("SMOOTHING ") + smoothName(smoothFromNorm(c));
    case kParamBudget: std::snprintf(b, sizeof b, "BUDGET LIMIT %.1f dB per band over 4 s (with AUTO CLEAN)", kBudgetMinDb + c * (kBudgetMaxDb - kBudgetMinDb)); return b;
    case kParamMix: std::snprintf(b, sizeof b, "MIX %.0f %% of the correction", c * 100.0); return b;
    case kParamMode: return c > 0.5 ? "MODE AUTO: only steady haze is cleaned (app)" : "MODE MANUAL: everything near the haze floor is cleaned";
    case kParamListen: return c > 0.5 ? "LISTEN: only the haze being removed" : "LISTEN OFF: processed output";
    case kParamAutoClean: return c > 0.5 ? "AUTO CLEAN ON: BUDGET LIMIT holds the cleaning back" : "AUTO CLEAN OFF: no budget limit (app)";
    default: return std::string(nameOf(id)) + (c > 0.5 ? " ON" : " OFF");
    }
}

// ================================================================================================ display views
// Screen: live input spectrum (cyan fill), output (bright cyan line), the haze floor estimate (amber) and the HF FOCUS ramp.
class HazeScreen : public CView {
public:
    explicit HazeScreen(const CRect& r) : CView(r) {
        setTooltipText("1 to 20 kHz. Cyan fill: input. Bright line: output. Amber: the haze floor the cleaner is working against. "
                       "Shaded band: the HF FOCUS ramp, full cleaning to its right.");
    }
    void set(const DisplayData& d, double focusHz, const std::string& top, const std::string& bottom) {
        d_ = d;
        focus_ = focusHz;
        top_ = top;
        bottom_ = bottom;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect sp(r.left + 30, r.top + 18, r.right - 8, r.bottom - 26);
        const auto xOf = [&](double hz) { return sp.left + std::log(std::clamp(hz, 1000.0, 20000.0) / 1000.0) / std::log(20.0) * sp.getWidth(); };
        constexpr double kTop = -12.0, kSpan = 108.0; // -12 .. -120 dBFS
        const auto yOf = [&](double db) { return sp.top + std::clamp((kTop - db) / kSpan, 0.0, 1.0) * sp.getHeight(); };
        ctx->setLineWidth(1.0);
        ctx->setFont(hem::ui::font(7.5, false));
        for (int db = -12; db >= -120; db -= 18) {
            const double y = yOf(db);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(sp.left, y), CPoint(sp.right, y));
            char t[8];
            std::snprintf(t, sizeof t, "%d", db);
            ctx->setFontColor(CColor(0, 240, 255, 110));
            ctx->drawString(t, CRect(r.left + 2, y - 5, sp.left - 3, y + 5), kRightText);
        }
        struct G { double hz; const char* t; };
        for (const G& g : {G{1000, "1 kHz"}, G{2000, "2k"}, G{4000, "4k"}, G{8000, "8k"}, G{12000, "12k"}, G{16000, "16k"}, G{20000, "20k"}}) {
            const double x = xOf(g.hz);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
            ctx->setFontColor(CColor(0, 240, 255, 130));
            const double w = 34.0;
            const double lx = g.hz == 20000 ? x - w : g.hz == 1000 ? x : x - w / 2;
            ctx->drawString(g.t, CRect(lx, sp.bottom + 2, lx + w, sp.bottom + 12), g.hz == 20000 ? kRightText : g.hz == 1000 ? kLeftText : kCenterText);
        }
        // HF FOCUS ramp (f/2.5 -> f) and full-weight region
        const double xr0 = xOf(focus_ / 2.5), xr1 = xOf(focus_);
        ctx->setFillColor(CColor(255, 140, 0, 12));
        ctx->drawRect(CRect(xr0, sp.top, xr1, sp.bottom), kDrawFilled);
        ctx->setFillColor(CColor(0, 240, 255, 12));
        ctx->drawRect(CRect(xr1, sp.top, sp.right, sp.bottom), kDrawFilled);
        ctx->setFrameColor(CColor(255, 140, 0, 140));
        ctx->drawLine(CPoint(xr1, sp.top), CPoint(xr1, sp.bottom));
        constexpr int B = HazeCore::kDisplayBands;
        if (d_.valid) {
            const double bw = sp.getWidth() / B;
            for (int i = 0; i < B; ++i) {
                const double y = yOf(d_.inDb[static_cast<std::size_t>(i)]);
                ctx->setFillColor(CColor(0, 240, 255, 70));
                ctx->drawRect(CRect(sp.left + i * bw, y, sp.left + (i + 1) * bw, sp.bottom), kDrawFilled);
            }
            // a line through the bands; bands at -119 dB or lower (the floor outside the cleaned range) are left out
            const auto line = [&](const std::array<float, B>& v, const CColor& col, double width) {
                CDrawContext::LineList lines;
                for (int i = 1; i < B; ++i) {
                    const float v0 = v[static_cast<std::size_t>(i - 1)], v1 = v[static_cast<std::size_t>(i)];
                    if (v0 <= -119.0f || v1 <= -119.0f) continue;
                    lines.emplace_back(CPoint(sp.left + (i - 0.5) * bw, yOf(v0)), CPoint(sp.left + (i + 0.5) * bw, yOf(v1)));
                }
                ctx->setLineWidth(width);
                ctx->setFrameColor(col);
                ctx->drawLines(lines);
            };
            line(d_.floorDb, CColor(255, 140, 0, 200), 1.3);
            line(d_.outDb, hem::ui::kCyan, 1.5);
        } else {
            ctx->setFont(hem::ui::font(9.0));
            ctx->setFontColor(CColor(0, 240, 255, 170));
            ctx->drawString("WAITING FOR AUDIO", sp, kCenterText);
        }
        ctx->setFont(hem::ui::font(8.5));
        ctx->setFontColor(hem::ui::kAmber);
        ctx->drawString(top_.c_str(), CRect(r.left + 8, r.top + 3, r.right - 8, r.top + 15), kLeftText);
        ctx->setFont(hem::ui::font(7.5, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString(bottom_.c_str(), CRect(r.left + 8, r.bottom - 12, r.right - 8, r.bottom - 1), kLeftText);
        setDirty(false);
    }
private:
    DisplayData d_;
    double focus_ = 5000.0;
    std::string top_, bottom_;
};

// INPUT peak (-60..0 dBFS, cyan) and HAZE REDUCTION (0..12 dB, amber, from the top), under the plate's headings.
class HazeMeters : public CView {
public:
    explicit HazeMeters(const CRect& r) : CView(r) {
        setTooltipText("INPUT: input peak, -60 to 0 dBFS. HAZE REDUCTION: how much the 2-20 kHz level is lowered right now, 0 to 12 dB.");
    }
    void set(double inNorm, double redNorm) {
        in_ = inNorm;
        red_ = redNorm;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = r.top + 8, bottom = r.bottom - 8;
        const CRect a(r.left + 10, top, r.left + 28, bottom);
        const CRect b(r.right - 34, top, r.right - 16, bottom);
        hem::ui::drawLedColumn(ctx, a, in_, 28, true);
        const int segs = 28;
        const double gap = 2.0, h = (b.getHeight() - gap * (segs - 1)) / segs;
        const int lit = static_cast<int>(std::floor(std::clamp(red_, 0.0, 1.0) * segs + 1e-9));
        for (int i = 0; i < segs; ++i) { // from the top (0 dB) down
            const double y0 = b.top + i * (h + gap);
            const CRect seg(b.left, y0, b.right, y0 + h);
            if (i < lit) {
                ctx->setFillColor(CColor(255, 140, 0, 60));
                ctx->drawRect(CRect(seg.left - 1.5, seg.top - 1.5, seg.right + 1.5, seg.bottom + 1.5), kDrawFilled);
                ctx->setFillColor(hem::ui::kAmber);
            } else {
                ctx->setFillColor(CColor(42, 23, 0, 255));
            }
            ctx->drawRect(seg, kDrawFilled);
        }
        ctx->setFont(hem::ui::font(8.0, false));
        for (int k = 0; k <= 4; ++k) {
            const double t = k / 4.0;
            char s1[8], s2[8];
            std::snprintf(s1, sizeof s1, "%d", -60 + 15 * k);
            std::snprintf(s2, sizeof s2, "%.0f", kMaxRedDb * t);
            const double yIn = bottom - (bottom - top) * t, yRd = top + (bottom - top) * t;
            ctx->setFontColor(CColor(0, 240, 255, 200));
            ctx->drawString(s1, CRect(a.right + 3, yIn - 6, a.right + 26, yIn + 6), kLeftText);
            ctx->setFontColor(CColor(255, 140, 0, 220));
            ctx->drawString(s2, CRect(b.left - 22, yRd - 6, b.left - 4, yRd + 6), kRightText);
        }
        setDirty(false);
    }
private:
    double in_ = 0.0, red_ = 0.0;
};

class HazeBudget : public CView {
public:
    explicit HazeBudget(const CRect& r) : CView(r) {
        setTooltipText("CORRECTION BUDGET: the most any 1/3-octave band (2-16.5 kHz) has lost over the last 4 seconds, as a "
                       "share of BUDGET LIMIT. Only active while AUTO CLEAN is lit; at 100 % the cleaning in that band is held back.");
    }
    void set(double used, bool on) {
        used_ = used;
        on_ = on;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const CRect col(r.left + 8, r.top + 6, r.left + 26, r.bottom - 6);
        hem::ui::drawLedColumn(ctx, col, on_ ? used_ : 0.0, 18, true);
        ctx->setFont(hem::ui::font(10.0));
        ctx->setFontColor(on_ ? hem::ui::kCyan : CColor(0, 240, 255, 90));
        char b[32];
        if (on_) std::snprintf(b, sizeof b, "%.0f%%", std::clamp(used_, 0.0, 1.0) * 100.0);
        else std::snprintf(b, sizeof b, "OFF");
        ctx->drawString(b, CRect(col.right + 1, r.top + 18, r.right, r.top + 36), kCenterText);
        ctx->setFont(hem::ui::font(6.5, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString(on_ ? "USED" : "AUTO", CRect(col.right + 1, r.top + 38, r.right, r.top + 48), kCenterText);
        ctx->drawString(on_ ? "4 s" : "CLEAN", CRect(col.right + 1, r.top + 49, r.right, r.top + 59), kCenterText);
        setDirty(false);
    }
private:
    double used_ = 0.0;
    bool on_ = false;
};

// SHIMMER INDEX: share of the cleaned band's energy that the shimmer rule removed over the last second (0.00 .. 1.00).
class HazeShimmer : public CView {
public:
    explicit HazeShimmer(const CRect& r) : CView(r) {
        setTooltipText("SHIMMER INDEX: share of the energy above the HF FOCUS ramp that the shimmer rule removed over the last second "
                       "(0.00 = none, 1.00 = all of it)");
    }
    void set(double v) {
        const int q = static_cast<int>(std::lround(std::clamp(v, 0.0, 1.0) * 100.0));
        if (q == q_) return;
        q_ = q;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setFillColor(CColor(6, 10, 14, 255));
        ctx->drawRect(r, kDrawFilled);
        char b[16];
        std::snprintf(b, sizeof b, "%d.%02d", q_ / 100, q_ % 100);
        ctx->setFont(hem::ui::font(r.getHeight() * 0.62));
        ctx->setFontColor(CColor(0, 240, 255, 40));
        ctx->drawString("8.88", r, kCenterText);
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString(b, r, kCenterText);
        setDirty(false);
    }
private:
    int q_ = -1;
};

// ================================================================================================ panel
HazePanel HazePanel::build(const PanelData& data, IControlListener* listener) {
    HazePanel p;
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("haze_bg.png"));
    constexpr int kFrames = 128;
    struct K { ParamID id; L::Rect r; const char* tip; };
    for (const K& k : {K{kParamThreshold, L::kKnobThreshold, "THRESHOLD: moves the haze-floor estimate -6 to +6 dB (0 dB = app). Higher = more is treated as haze"},
                       K{kParamDepth, L::kKnobDepth, "HAZE DEPTH: how strong the cleaning is. 0 % = nothing changes (default); app Gentle = 51 %, Deep = 100 %"},
                       K{kParamFocus, L::kKnobFocus, "HF FOCUS: 4 to 18 kHz. Cleaning ramps in from FOCUS / 2.5 and is full above FOCUS (5 kHz = app)"},
                       K{kParamTransient, L::kKnobTransient, "TRANSIENT PRESERVE: how much hits, plucks and their decays are protected (0 % = off, 50 % = app)"},
                       K{kParamSmoothing, L::kKnobSmoothing, "SMOOTHING: FAST = raw gains, NATURAL = 3 x 3 smoothing (app), DEEP = 5 x 5"},
                       K{kParamBudget, L::kKnobBudget, "BUDGET LIMIT: most any 1/3-octave band may lose over 4 s while AUTO CLEAN is lit"}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames, static_cast<float>(kDefaults[k.id]));
        c->setArcRadius(k.r.w / 2.0 + 2.0);
        c->setTooltipText(k.tip);
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* mx = new hem::ui::HFader(rectOf(L::kSliderMix), listener, kParamMix, handle, static_cast<float>(kDefaults[kParamMix]));
    mx->setTooltipText("MIX: share of the correction applied. 0 % = nothing changes, 100 % = full cleaning (default)");
    p.root->addView(mx);
    p.controls[kParamMix] = mx;
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamMode, L::kToggleMode, "MODE: up = AUTO (only steady haze is cleaned, app), down = MANUAL (everything near the haze floor)"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: the input, delayed by the plugin latency, bit for bit"},
                       T{kParamListen, L::kToggleListen, "LISTEN (HAZE ONLY): up = hear only the haze and shimmer being removed"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.autoBtn = new hem::ui::LampButton(rectOf(L::kBtnAutoClean), bitmap("btn_autoclean.png"));
    p.autoBtn->setTooltipText("AUTO CLEAN: lit = the BUDGET LIMIT holds the cleaning back in any band that has lost too much");
    p.root->addView(p.autoBtn);
    p.screen = new HazeScreen(rectOf(L::kScreen));
    p.meters = new HazeMeters(rectOf(L::kMeters));
    p.budget = new HazeBudget(rectOf(L::kBudget));
    p.shimmer = new HazeShimmer(rectOf(L::kShimmer));
    for (CView* v : std::initializer_list<CView*>{p.screen, p.meters, p.budget, p.shimmer}) p.root->addView(v);
    p.refresh(data);
    return p;
}

void HazePanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void HazePanel::refresh(const PanelData& data) {
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CControl* c = controls[i];
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(static_cast<ParamID>(i)));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    const bool autoClean = data.param(kParamAutoClean) > 0.5;
    if (autoBtn) autoBtn->setLamp(autoClean ? hem::ui::LampButton::Lamp::On : hem::ui::LampButton::Lamp::Off, false);
    const DisplayData& d = data.display();
    const double redDb = data.param(kOutReductionDb) * kMaxRedDb;
    const bool active = data.param(kParamDepth) > 0.0 && data.param(kParamMix) > 0.0;
    std::string top;
    if (std::chrono::steady_clock::now() < readoutUntil) top = readoutText;
    else {
        char b[128];
        if (data.param(kParamBypass) > 0.5) std::snprintf(b, sizeof b, "BYPASSED");
        else if (!active) std::snprintf(b, sizeof b, "HAZE DEPTH 0 %% OR MIX 0 %%: NOTHING IS CHANGED");
        else std::snprintf(b, sizeof b, "HAZE REDUCTION %.1f dB  SHIMMER INDEX %.2f%s%s", redDb, data.param(kOutShimmer),
                           data.param(kParamMode) > 0.5 ? "" : "   MANUAL", data.param(kParamListen) > 0.5 ? "   HEARING WHAT IS REMOVED" : "");
        top = b;
    }
    std::string bottom;
    {
        char b[160];
        const char* sm = smoothName(smoothFromNorm(data.param(kParamSmoothing)));
        if (d.valid)
            std::snprintf(b, sizeof b, "Latency %.0f samples (%.1f ms).  Smoothing %s.", d.latencySamples,
                          1000.0 * d.latencySamples / std::max(1.0, d.sampleRate), sm);
        else std::snprintf(b, sizeof b, "Smoothing %s.", sm);
        bottom = b;
    }
    if (screen) screen->set(d, focusHzFromNorm(data.param(kParamFocus)), top, bottom);
    if (meters) meters->set(data.param(kOutInputDb), data.param(kOutReductionDb));
    if (budget) budget->set(data.param(kOutBudgetUsed), autoClean);
    if (shimmer) shimmer->set(active ? data.param(kOutShimmer) : 0.0);
}

// ================================================================================================ editor
HazeEditor::HazeEditor(HazeController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API HazeEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = HazePanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        auto fn = [this](CControl* cc) {
            const auto id = static_cast<ParamID>(cc->getTag());
            double v = cc->getValueNormalized();
            if (id == kParamSmoothing) v = std::round(v * 2.0) / 2.0;
            panel_.showReadout(formatValue(id, v));
        };
        if (auto* k = dynamic_cast<hem::ui::FilmKnob*>(c)) k->setReadout(fn);
        if (auto* f = dynamic_cast<hem::ui::HFader*>(c)) f->setReadout(fn);
    }
    panel_.autoBtn->setOnPress([this](bool down) {
        if (!down) return;
        const double v = ctl_->getParamNormalized(kParamAutoClean) > 0.5 ? 0.0 : 1.0;
        ctl_->beginEdit(kParamAutoClean);
        setParam(kParamAutoClean, v);
        ctl_->endEdit(kParamAutoClean);
        panel_.showReadout(formatValue(kParamAutoClean, v));
    });
    frame->enableTooltips(true);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33, true);
    ctl_->requestDisplay();
    return true;
}

void PLUGIN_API HazeEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = HazePanel{};
}

void HazeEditor::onTimer() {
    ctl_->requestDisplay();
    panel_.refresh(*this);
}

void HazeEditor::setParam(ParamID id, double v) {
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void HazeEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    double v = control->getValueNormalized();
    if (id == kParamSmoothing) v = std::round(v * 2.0) / 2.0; // 3 positions
    setParam(id, v);
    if (id == kParamMode || id == kParamBypass || id == kParamListen) panel_.showReadout(formatValue(id, v));
}

void HazeEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void HazeEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double HazeEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const DisplayData& HazeEditor::display() const { return ctl_->display(); }

} // namespace hem::haze
