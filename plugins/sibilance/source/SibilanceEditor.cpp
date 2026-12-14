// HEM Sibilance Zero - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SibilanceEditor.h"

#include "SibilanceLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::sib {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const char* nameOf(ParamID id) {
    switch (id) {
    case kParamThreshold: return "THRESHOLD";
    case kParamRange: return "RANGE";
    case kParamFrequency: return "FREQUENCY";
    case kParamShape: return "SHAPE";
    case kParamSpeed: return "SPEED / RELEASE";
    case kParamLookahead: return "LOOKAHEAD";
    case kParamVoiceGate: return "VOICE GATE";
    case kParamBypass: return "BYPASS";
    case kParamListen: return "LISTEN";
    case kParamAuto: return "AUTO BUDGET";
    case kParamBudget: return "BUDGET LIMIT";
    case kParamBurstCredit: return "BURST CREDIT";
    default: return "";
    }
}

// Amber gain-reduction column, filling from the top (0 dB) down to 15 dB.
void drawGrColumn(CDrawContext* ctx, const CRect& r, double value, int segments) {
    const double gap = 2.0;
    const double h = (r.getHeight() - gap * (segments - 1)) / segments;
    const int lit = static_cast<int>(std::floor(std::clamp(value, 0.0, 1.0) * segments + 1e-9));
    for (int i = 0; i < segments; ++i) {
        const double y0 = r.top + i * (h + gap);
        const CRect seg(r.left, y0, r.right, y0 + h);
        if (i < lit) {
            ctx->setFillColor(CColor(255, 140, 0, 60));
            ctx->drawRect(CRect(seg.left - 1.5, seg.top - 1.5, seg.right + 1.5, seg.bottom + 1.5), kDrawFilled);
            ctx->setFillColor(hem::ui::kAmber);
        } else {
            ctx->setFillColor(CColor(42, 23, 0, 255));
        }
        ctx->drawRect(seg, kDrawFilled);
    }
}
} // namespace

std::string formatValue(ParamID id, double v) {
    char b[96];
    const double c = std::clamp(v, 0.0, 1.0);
    switch (id) {
    case kParamThreshold: std::snprintf(b, sizeof b, "THRESHOLD %.1f dB above usual", c * kThresholdMaxDb); return b;
    case kParamRange: std::snprintf(b, sizeof b, c == 0.0 ? "RANGE 0 dB (no change)" : "RANGE %.1f dB", c * kRangeMaxDb); return b;
    case kParamFrequency: std::snprintf(b, sizeof b, "FREQUENCY %.2f - 12 kHz", (kFreqMinHz + c * (kFreqMaxHz - kFreqMinHz)) / 1000.0); return b;
    case kParamShape: std::snprintf(b, sizeof b, "SHAPE %.0f %% (%s)", c * 100.0, c < 0.5 ? "narrow" : "shelf"); return b;
    case kParamSpeed: std::snprintf(b, sizeof b, "RELEASE %.0f ms", 1000.0 * 512.0 / 48000.0 / (1.0 - (kReleaseMin + c * (kReleaseMax - kReleaseMin)))); return b;
    case kParamLookahead: {
        const int f = lookaheadFromNorm(c);
        std::snprintf(b, sizeof b, "LOOKAHEAD %.0f ms (latency %.0f ms at 48 kHz)", f * 512.0 / 48.0, (2047.0 + f * 512.0) / 48.0);
        return b;
    }
    case kParamBudget: std::snprintf(b, sizeof b, "BUDGET LIMIT %.1f dB per phrase", kBudgetMinDb + c * (kBudgetMaxDb - kBudgetMinDb)); return b;
    case kParamBurstCredit: std::snprintf(b, sizeof b, "BURST CREDIT %.1f dB", c * kBurstMaxDb); return b;
    case kParamListen: return c > 0.5 ? "LISTEN: only what is removed" : "LISTEN OFF: processed output";
    default: return std::string(nameOf(id)) + (c > 0.5 ? " ON" : " OFF");
    }
}

// ================================================================================================ display views
class SibScreen : public CView {
public:
    explicit SibScreen(const CRect& r) : CView(r) {
        setTooltipText("Live input spectrum (cyan), the cut applied right now (amber, 0 to -15 dB), and the band being watched "
                       "(FREQUENCY to 12 kHz).");
    }
    void set(const DisplayData& d, double freqLoHz, const std::string& top, const std::string& bottom) {
        d_ = d;
        freqLo_ = freqLoHz;
        top_ = top;
        bottom_ = bottom;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect sp(r.left + 8, r.top + 18, r.right - 8, r.bottom - 16);
        const double nyq = d_.valid ? d_.sampleRate / 2.0 : 24000.0;
        const auto xOf = [&](double hz) { return sp.left + std::log(std::max(hz, 20.0) / 20.0) / std::log(nyq / 20.0) * sp.getWidth(); };
        // grid
        ctx->setLineWidth(1.0);
        ctx->setFont(hem::ui::font(7.5, false));
        for (int db = -20; db >= -80; db -= 20) {
            const double y = sp.top + (-db - 10.0) / 80.0 * sp.getHeight();
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(sp.left, y), CPoint(sp.right, y));
        }
        for (double f : {100.0, 1000.0, 4500.0, 10000.0}) {
            const double x = xOf(f);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
            ctx->setFontColor(CColor(0, 240, 255, 110));
            const char* t = f == 100.0 ? "100" : f == 1000.0 ? "1k" : f == 4500.0 ? "4.5k" : "10k";
            ctx->drawString(t, CRect(x + 2, sp.bottom - 10, x + 34, sp.bottom), kLeftText);
        }
        // watched band
        const double bx0 = xOf(freqLo_), bx1 = xOf(12000.0);
        ctx->setFillColor(CColor(0, 240, 255, 18));
        ctx->drawRect(CRect(bx0, sp.top, bx1, sp.bottom), kDrawFilled);
        ctx->setFrameColor(CColor(0, 240, 255, 150));
        ctx->drawLine(CPoint(bx0, sp.top), CPoint(bx0, sp.bottom));
        ctx->drawLine(CPoint(bx1, sp.top), CPoint(bx1, sp.bottom));
        constexpr int B = SibilanceCore::kDisplayBands;
        if (d_.valid) {
            // spectrum (filled)
            const auto yOf = [&](float db) { return sp.top + std::clamp((-10.0 - db) / 80.0, 0.0, 1.0) * sp.getHeight(); };
            const double bw = sp.getWidth() / B;
            for (int i = 0; i < B; ++i) {
                const double y = yOf(d_.specDb[static_cast<std::size_t>(i)]);
                ctx->setFillColor(CColor(0, 240, 255, 120));
                ctx->drawRect(CRect(sp.left + i * bw + 0.3, y, sp.left + (i + 1) * bw - 0.3, sp.bottom), kDrawFilled);
            }
            // applied gain: 0 dB at the top line, -15 dB at the bottom
            CDrawContext::LineList lines;
            const auto gy = [&](float g) { return sp.top + 4.0 + std::clamp(-g / kRangeMaxDb, 0.0, 1.0) * (sp.getHeight() - 8.0); };
            CPoint prev(sp.left + 0.5 * bw, gy(d_.gainDb[0]));
            for (int i = 1; i < B; ++i) {
                const CPoint p(sp.left + (i + 0.5) * bw, gy(d_.gainDb[static_cast<std::size_t>(i)]));
                lines.emplace_back(prev, p);
                prev = p;
            }
            ctx->setLineWidth(1.6);
            ctx->setFrameColor(hem::ui::kAmber);
            ctx->drawLines(lines);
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
        ctx->drawString(bottom_.c_str(), CRect(r.left + 8, r.bottom - 13, r.right - 8, r.bottom - 2), kLeftText);
        setDirty(false);
    }
private:
    DisplayData d_;
    double freqLo_ = kFreqMinHz;
    std::string top_, bottom_;
};

class SibMeters : public CView {
public:
    explicit SibMeters(const CRect& r) : CView(r) {
        setTooltipText("INPUT: input peak, -60 to 0 dBFS. GR REDUCTION: the largest cut applied right now, 0 to 15 dB.");
    }
    void set(double inNorm, double grNorm) {
        in_ = inNorm;
        gr_ = grNorm;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = r.top + 6, bottom = r.bottom - 8;
        const CRect a(r.left + 14, top, r.left + 34, bottom);
        const CRect b(r.right - 34, top, r.right - 14, bottom);
        hem::ui::drawLedColumn(ctx, a, in_, 24, true);
        drawGrColumn(ctx, b, gr_, 24);
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setFontColor(CColor(196, 201, 208, 180));
        for (int k = 0; k <= 4; ++k) {
            const double t = k / 4.0;
            char s1[8], s2[8];
            std::snprintf(s1, sizeof s1, "%d", -60 + 15 * k);      // input scale (bottom -60 .. top 0)
            std::snprintf(s2, sizeof s2, "%.0f", 15.0 * t);           // GR scale (top 0 .. bottom 15)
            const double yIn = bottom - (bottom - top) * t, yGr = top + (bottom - top) * t;
            ctx->setFontColor(CColor(0, 240, 255, 170));
            ctx->drawString(s1, CRect(a.right + 1, yIn - 5, a.right + 24, yIn + 5), kLeftText);
            ctx->setFontColor(CColor(255, 140, 0, 190));
            ctx->drawString(s2, CRect(b.left - 24, yGr - 5, b.left - 2, yGr + 5), kRightText);
        }
        setDirty(false);
    }
private:
    double in_ = 0.0, gr_ = 0.0;
};

class SibBudget : public CView {
public:
    explicit SibBudget(const CRect& r) : CView(r) {
        setTooltipText("CORRECTION BUDGET: the most any 1/3-octave band from 4 to 16.5 kHz has lost over the last 4 seconds, as a "
                       "share of BUDGET LIMIT. With AUTO on the cut is held back before it passes 100 %.");
    }
    void set(double used, bool on) {
        used_ = used;
        on_ = on;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const CRect col(r.left + 22, r.top + 6, r.left + 46, r.bottom - 8);
        hem::ui::drawLedColumn(ctx, col, used_, 16, true);
        ctx->setFont(hem::ui::font(11.0));
        ctx->setFontColor(on_ ? hem::ui::kCyan : CColor(120, 124, 130, 255));
        char b[32];
        std::snprintf(b, sizeof b, "%.0f %%", std::clamp(used_, 0.0, 1.0) * 100.0);
        ctx->drawString(b, CRect(col.right + 4, r.top + 20, r.right - 4, r.top + 40), kCenterText);
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString(on_ ? "USED" : "AUTO OFF", CRect(col.right + 4, r.top + 42, r.right - 4, r.top + 54), kCenterText);
        ctx->drawString("LAST 4 s", CRect(col.right + 4, r.top + 56, r.right - 4, r.top + 68), kCenterText);
        setDirty(false);
    }
private:
    double used_ = 0.0;
    bool on_ = true;
};

// ================================================================================================ panel
SibilancePanel SibilancePanel::build(const PanelData& data, IControlListener* listener) {
    SibilancePanel p;
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("sibilance_bg.png"));
    constexpr int kFrames = 128;
    struct K { ParamID id; L::Rect r; const char* tip; };
    for (const K& k : {K{kParamThreshold, L::kKnobThreshold, "THRESHOLD: how far the 4.5-12 kHz band must rise above its usual level before it counts (dB)"},
                       K{kParamRange, L::kKnobRange, "RANGE: the largest cut. 0 = nothing changes (default)"},
                       K{kParamFrequency, L::kKnobFrequency, "FREQUENCY: lower edge of the band that is watched and cut (4.5 to 8 kHz; top 12 kHz)"},
                       K{kParamShape, L::kKnobShape, "SHAPE: NARROW cuts only what stands above each frequency's usual level; SHELF cuts the whole band"},
                       K{kParamSpeed, L::kKnobSpeed, "SPEED / RELEASE: how fast the cut lets go after an S"},
                       K{kParamBudget, L::kKnobBudget, "BUDGET LIMIT: most any top-end band may lose over 4 s (the last 30 s get a quarter of it)"}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames,
                                        static_cast<float>(kDefaults[k.id]));
        c->setArcRadius(k.r.w / 2.0 + 2.0);
        c->setTooltipText(k.tip);
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* la = new hem::ui::HFader(rectOf(L::kSliderLookahead), listener, kParamLookahead, handle,
                                   static_cast<float>(kDefaults[kParamLookahead]), 5);
    la->setTooltipText("LOOKAHEAD: 11 to 64 ms. More look-ahead judges each S better; the plugin latency grows with it");
    p.root->addView(la);
    p.controls[kParamLookahead] = la;
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamVoiceGate, L::kToggleVoiceGate, "VOICE GATE: up = only cut where a voice is singing nearby (hi-hats alone are left alone)"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: the input, delayed by the plugin latency, bit for bit"},
                       T{kParamListen, L::kToggleListen, "LISTEN / MONITOR: up = hear only what is being removed"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.autoBtn = new hem::ui::LampButton(rectOf(L::kBtnAuto), bitmap("btn_auto.png"));
    p.autoBtn->setTooltipText("AUTO: Correction Budget self-limit. Lit = on: the cut is held back so no top-end band loses more than BUDGET LIMIT");
    p.root->addView(p.autoBtn);
    p.screen = new SibScreen(rectOf(L::kScreen));
    p.meters = new SibMeters(rectOf(L::kMeters));
    p.budget = new SibBudget(rectOf(L::kBudget));
    for (CView* v : std::initializer_list<CView*>{p.screen, p.meters, p.budget}) p.root->addView(v);
    p.refresh(data);
    return p;
}

void SibilancePanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void SibilancePanel::refresh(const PanelData& data) {
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CControl* c = controls[i];
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(static_cast<ParamID>(i)));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    const bool autoOn = data.param(kParamAuto) > 0.5;
    if (autoBtn) autoBtn->setLamp(autoOn ? hem::ui::LampButton::Lamp::On : hem::ui::LampButton::Lamp::Off, false);
    const DisplayData& d = data.display();
    const double grDb = data.param(kOutGrDb) * kRangeMaxDb;
    const double freq = kFreqMinHz + std::clamp(data.param(kParamFrequency), 0.0, 1.0) * (kFreqMaxHz - kFreqMinHz);
    std::string top;
    if (std::chrono::steady_clock::now() < readoutUntil) top = readoutText;
    else {
        char b[128];
        if (data.param(kParamBypass) > 0.5) std::snprintf(b, sizeof b, "BYPASSED");
        else if (data.param(kParamRange) <= 0.0) std::snprintf(b, sizeof b, "RANGE 0 dB: NOTHING IS CHANGED");
        else std::snprintf(b, sizeof b, "CUT NOW %.1f dB%s", grDb, data.param(kParamListen) > 0.5 ? "   LISTENING TO WHAT IS REMOVED" : "");
        top = b;
    }
    std::string bottom;
    {
        char b[160];
        const int la = lookaheadFromNorm(data.param(kParamLookahead));
        if (d.valid) {
            std::snprintf(b, sizeof b, "Latency %.0f samples (%.1f ms)%s.  Look-ahead in use %d frame(s).",
                          d.latencySamples, 1000.0 * d.latencySamples / std::max(1.0, d.sampleRate),
                          static_cast<int>(d.lookahead) != la ? ", new LOOKAHEAD applies when the host restarts the plugin" : "",
                          static_cast<int>(d.lookahead));
        } else {
            std::snprintf(b, sizeof b, "Look-ahead %d frame(s).", la);
        }
        bottom = b;
    }
    if (screen) screen->set(d, freq, top, bottom);
    if (meters) meters->set(data.param(kOutInputDb), data.param(kOutGrDb));
    if (budget) budget->set(data.param(kOutBudgetUsed), autoOn);
}

// ================================================================================================ editor
SibilanceEditor::SibilanceEditor(SibilanceController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API SibilanceEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = SibilancePanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        auto fn = [this](CControl* cc) { panel_.showReadout(formatValue(static_cast<ParamID>(cc->getTag()), cc->getValueNormalized())); };
        if (auto* k = dynamic_cast<hem::ui::FilmKnob*>(c)) k->setReadout(fn);
        if (auto* f = dynamic_cast<hem::ui::HFader*>(c)) f->setReadout(fn);
    }
    panel_.autoBtn->setOnPress([this](bool down) {
        if (!down) return;
        const double v = ctl_->getParamNormalized(kParamAuto) > 0.5 ? 0.0 : 1.0;
        ctl_->beginEdit(kParamAuto);
        setParam(kParamAuto, v);
        ctl_->endEdit(kParamAuto);
        panel_.showReadout(formatValue(kParamAuto, v));
    });
    frame->enableTooltips(true);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33, true);
    ctl_->requestDisplay();
    return true;
}

void PLUGIN_API SibilanceEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = SibilancePanel{};
}

void SibilanceEditor::onTimer() {
    ++tick_;
    ctl_->requestDisplay();
    panel_.refresh(*this);
}

void SibilanceEditor::setParam(ParamID id, double v) {
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void SibilanceEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    const double v = control->getValueNormalized();
    setParam(id, v);
    if (id == kParamVoiceGate || id == kParamBypass || id == kParamListen || id == kParamLookahead) panel_.showReadout(formatValue(id, v));
}

void SibilanceEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void SibilanceEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double SibilanceEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const DisplayData& SibilanceEditor::display() const { return ctl_->display(); }

} // namespace hem::sib
