// HEM Declip Live - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DeclipEditor.h"

#include "DeclipLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::declip {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const char* nameOf(ParamID id) {
    switch (id) {
    case kParamThreshold: return "CLIP THRESHOLD";
    case kParamCurve: return "REPAIR CURVE";
    case kParamPunch: return "PUNCH / TRANSIENT";
    case kParamHf: return "HF RESTORE";
    case kParamTrim: return "OUTPUT TRIM";
    case kParamBudget: return "BUDGET LIMIT";
    case kParamMix: return "DRY / WET MIX";
    case kParamAuto: return "AUTO THRESH";
    case kParamBypass: return "BYPASS";
    case kParamDelta: return "DELTA LISTEN";
    case kParamLock: return "PEAK LOCK";
    default: return "";
    }
}
const char* curveName(int c) { return c <= 0 ? "SOFT (97 % of the level counts)" : c == 1 ? "LINEAR (99 %)" : "HARD (100 %, app)"; }
} // namespace

std::string formatValue(ParamID id, double v) {
    char b[112];
    const double c = std::clamp(v, 0.0, 1.0);
    switch (id) {
    case kParamThreshold: std::snprintf(b, sizeof b, "CLIP THRESHOLD %.1f dBFS (used with AUTO THRESH off)", kThrMinDb + c * (kThrMaxDb - kThrMinDb)); return b;
    case kParamCurve: return std::string("REPAIR CURVE ") + curveName(curveFromNorm(c));
    case kParamPunch: std::snprintf(b, sizeof b, "PUNCH / TRANSIENT %.0f %%: restored peaks up to %.2fx the clip level%s", c * 100.0, 1.0 + 3.0 * c, c >= 1.0 ? " (app)" : ""); return b;
    case kParamHf: std::snprintf(b, sizeof b, "HF RESTORE %.1f: AR model order %d%s", hfFromNorm(c), orderFromNorm(c), orderFromNorm(c) == 32 ? " (app)" : ""); return b;
    case kParamTrim: std::snprintf(b, sizeof b, "OUTPUT TRIM %+.1f dB", kTrimMinDb + c * (kTrimMaxDb - kTrimMinDb)); return b;
    case kParamBudget: std::snprintf(b, sizeof b, "BUDGET LIMIT %.1f dB: most the repairs may raise the level over 4 s", kBudgetMinDb + c * (kBudgetMaxDb - kBudgetMinDb)); return b;
    case kParamMix: std::snprintf(b, sizeof b, c == 0.0 ? "DRY / WET 0 %% (no change)" : "DRY / WET %.0f %% (100 %% = app)", c * 100.0); return b;
    case kParamAuto: return c > 0.5 ? "AUTO THRESH: clip level = 99.9 % of the running peak (app)" : "AUTO THRESH OFF: CLIP THRESHOLD sets the level";
    case kParamDelta: return c > 0.5 ? "DELTA LISTEN: only what the repair changes" : "DELTA LISTEN OFF: processed output";
    case kParamLock: return c > 0.5 ? "PEAK LOCK ON: clip level held" : "PEAK LOCK OFF: clip level follows the music";
    default: return std::string(nameOf(id)) + (c > 0.5 ? " ON" : " OFF");
    }
}

// ================================================================================================ display views
// Scope: the latest repaired run as it came in (grey) and as it goes out (cyan), with the clip level (amber).
class DeclipScreen : public CView {
public:
    explicit DeclipScreen(const CRect& r) : CView(r) {
        setTooltipText("The latest repaired clip, 10 ms: grey = input (flat-topped), cyan = output (rebuilt peak), amber = the clip level. "
                       "Only the flat-topped samples change.");
    }
    void set(const DisplayData& d, const std::string& top, const std::string& bottom) {
        d_ = d;
        top_ = top;
        bottom_ = bottom;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect sp(r.left + 34, r.top + 18, r.right - 12, r.bottom - 26);
        constexpr int N = DeclipCore::kScopeLen;
        double ymax = 1.0;
        if (d_.scopeValid) {
            ymax = std::abs(d_.level);
            for (int i = 0; i < N; ++i)
                ymax = std::max({ymax, std::abs(static_cast<double>(d_.scopeIn[static_cast<std::size_t>(i)])),
                                 std::abs(static_cast<double>(d_.scopeOut[static_cast<std::size_t>(i)]))});
            ymax *= 1.12;
        }
        const auto yOf = [&](double v) { return sp.top + (0.5 - 0.5 * std::clamp(v / ymax, -1.0, 1.0)) * sp.getHeight(); };
        const auto xOf = [&](int i) { return sp.left + (i + 0.5) * sp.getWidth() / N; };
        ctx->setLineWidth(1.0);
        ctx->setFont(hem::ui::font(7.5, false));
        for (int k = -2; k <= 2; ++k) {
            const double v = ymax / 1.12 * k / 2.0;
            const double y = yOf(v);
            ctx->setFrameColor(CColor(0, 240, 255, k == 0 ? 50 : 24));
            ctx->drawLine(CPoint(sp.left, y), CPoint(sp.right, y));
            char t[16];
            std::snprintf(t, sizeof t, "%+.2f", v);
            ctx->setFontColor(CColor(0, 240, 255, 110));
            ctx->drawString(t, CRect(r.left + 1, y - 5, sp.left - 3, y + 5), kRightText);
        }
        const double msPer = 1000.0 / std::max(1.0, d_.sampleRate);
        for (int k = 0; k <= 10; ++k) {
            const double x = sp.left + sp.getWidth() * k / 10.0;
            ctx->setFrameColor(CColor(0, 240, 255, 20));
            ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
            if (k % 2 == 0) {
                char t[16];
                std::snprintf(t, sizeof t, "%.0f ms", N * msPer * k / 10.0 - N * msPer / 2.0);
                ctx->setFontColor(CColor(0, 240, 255, 110));
                ctx->drawString(t, CRect(x - 22, sp.bottom + 2, x + 22, sp.bottom + 12), kCenterText);
            }
        }
        if (d_.scopeValid) {
            // clip level (and the detection threshold when REPAIR CURVE is not HARD)
            ctx->setLineWidth(1.0);
            ctx->setLineStyle(CLineStyle(CLineStyle::kLineCapButt, CLineStyle::kLineJoinMiter, 0, {4.0, 3.0}));
            ctx->setFrameColor(CColor(255, 140, 0, 200));
            ctx->drawLine(CPoint(sp.left, yOf(d_.level)), CPoint(sp.right, yOf(d_.level)));
            if (std::abs(d_.threshold - d_.level) > 1e-6) {
                ctx->setFrameColor(CColor(255, 140, 0, 90));
                ctx->drawLine(CPoint(sp.left, yOf(d_.threshold)), CPoint(sp.right, yOf(d_.threshold)));
            }
            ctx->setLineStyle(kLineSolid);
            const auto line = [&](const std::array<float, N>& v, const CColor& col, double width) {
                CDrawContext::LineList lines;
                CPoint prev(xOf(0), yOf(v[0]));
                for (int i = 1; i < N; ++i) {
                    const CPoint p(xOf(i), yOf(v[static_cast<std::size_t>(i)]));
                    lines.emplace_back(prev, p);
                    prev = p;
                }
                ctx->setLineWidth(width);
                ctx->setFrameColor(col);
                ctx->drawLines(lines);
            };
            line(d_.scopeOut, hem::ui::kCyan, 1.8);
            line(d_.scopeIn, CColor(200, 205, 212, 200), 1.2);
            // the samples that were rebuilt
            ctx->setFillColor(hem::ui::kAmber);
            for (int i = 0; i < N; ++i)
                if (d_.scopeOut[static_cast<std::size_t>(i)] != d_.scopeIn[static_cast<std::size_t>(i)]) {
                    const double x = xOf(i), y = yOf(d_.scopeOut[static_cast<std::size_t>(i)]);
                    ctx->drawEllipse(CRect(x - 1.6, y - 1.6, x + 1.6, y + 1.6), kDrawFilled);
                }
        } else {
            ctx->setFont(hem::ui::font(9.0));
            ctx->setFontColor(CColor(0, 240, 255, 170));
            ctx->drawString("NO CLIP REPAIRED YET", sp, kCenterText);
        }
        ctx->setFont(hem::ui::font(8.5));
        ctx->setFontColor(hem::ui::kAmber);
        ctx->drawString(top_.c_str(), CRect(r.left + 8, r.top + 3, r.right - 8, r.top + 15), kLeftText);
        ctx->setFont(hem::ui::font(7.5, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString(bottom_.c_str(), CRect(r.left + 8, r.bottom - 11, r.right - 8, r.bottom - 1), kLeftText);
        setDirty(false);
    }
private:
    DisplayData d_;
    std::string top_, bottom_;
};

// Two LED columns with a dB scale between them.
void drawAmberColumn(CDrawContext* ctx, const CRect& b, double value, int segs) {
    const double gap = 2.0, h = (b.getHeight() - gap * (segs - 1)) / segs;
    const int lit = static_cast<int>(std::floor(std::clamp(value, 0.0, 1.0) * segs + 1e-9));
    for (int i = 0; i < segs; ++i) { // from the bottom up
        const double y1 = b.bottom - i * (h + gap);
        const CRect seg(b.left, y1 - h, b.right, y1);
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

class DeclipMetersIn : public CView {
public:
    explicit DeclipMetersIn(const CRect& r) : CView(r) {
        setTooltipText("INPUT: input peak, -48 to +6 dBFS. DECLIP REPAIR: how far the tallest rebuilt peak rises above the clip level, 0 to 12 dB.");
    }
    void set(double inNorm, double repNorm) {
        in_ = inNorm;
        rep_ = repNorm;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = r.top + 8, bottom = r.bottom - 8;
        const CRect a(r.left + 16, top, r.left + 38, bottom);
        const CRect b(r.right - 38, top, r.right - 16, bottom);
        hem::ui::drawLedColumn(ctx, a, in_, 27, true);
        drawAmberColumn(ctx, b, rep_, 24);
        ctx->setFont(hem::ui::font(8.0, false));
        for (int db : {6, 0, -12, -24, -36, -48}) {
            const double y = bottom - (bottom - top) * (db - kMeterFloorDb) / kMeterSpanDb;
            char t[8];
            std::snprintf(t, sizeof t, "%+d", db);
            ctx->setFontColor(CColor(0, 240, 255, 200));
            ctx->drawString(db == 0 ? "0" : t, CRect(a.right + 3, y - 6, a.right + 30, y + 6), kLeftText);
        }
        for (int k = 0; k <= 4; ++k) {
            const double y = bottom - (bottom - top) * k / 4.0;
            char t[8];
            std::snprintf(t, sizeof t, "%d", 3 * k);
            ctx->setFontColor(CColor(255, 140, 0, 220));
            ctx->drawString(t, CRect(b.left - 24, y - 6, b.left - 4, y + 6), kRightText);
        }
        setDirty(false);
    }
private:
    double in_ = 0.0, rep_ = 0.0;
};

class DeclipMetersOut : public CView {
public:
    explicit DeclipMetersOut(const CRect& r) : CView(r) {
        setTooltipText("OUTPUT PEAK: -48 to +6 dBFS (rebuilt peaks can pass 0 dBFS: use OUTPUT TRIM or a 32-bit float render). "
                       "CORRECTION BUDGET: how much the repairs raised the level over the last 4 s, as a share of BUDGET LIMIT.");
    }
    void set(double outNorm, double used) {
        out_ = outNorm;
        used_ = used;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = r.top + 8, bottom = r.bottom - 8;
        const CRect a(r.left + 16, top, r.left + 38, bottom);
        const CRect b(r.right - 38, top, r.right - 16, bottom);
        hem::ui::drawLedColumn(ctx, a, out_, 20, true);
        hem::ui::drawLedColumn(ctx, b, used_, 20, true);
        ctx->setFont(hem::ui::font(8.0, false));
        for (int db : {6, 0, -12, -24, -36, -48}) {
            const double y = bottom - (bottom - top) * (db - kMeterFloorDb) / kMeterSpanDb;
            char t[8];
            std::snprintf(t, sizeof t, "%+d", db);
            ctx->setFontColor(CColor(0, 240, 255, 200));
            ctx->drawString(db == 0 ? "0" : t, CRect(a.right + 3, y - 6, a.right + 30, y + 6), kLeftText);
        }
        for (int k = 0; k <= 2; ++k) {
            const double y = bottom - (bottom - top) * k / 2.0;
            char t[8];
            std::snprintf(t, sizeof t, "%d%%", 50 * k);
            ctx->setFontColor(CColor(0, 240, 255, 200));
            ctx->drawString(t, CRect(b.left - 30, y - 6, b.left - 4, y + 6), kRightText);
        }
        setDirty(false);
    }
private:
    double out_ = 0.0, used_ = 0.0;
};

// LATENCY: the latency the plugin reports, in ms at the current sample rate.
class DeclipLatency : public CView {
public:
    explicit DeclipLatency(const CRect& r) : CView(r) { setTooltipText("LATENCY reported to the host (2 ms run limit + 512 context samples + 1)"); }
    void set(double ms, bool valid) {
        if (ms == ms_ && valid == valid_) return;
        ms_ = ms;
        valid_ = valid;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setFillColor(CColor(6, 10, 14, 255));
        ctx->drawRect(r, kDrawFilled);
        const CRect num(r.left + 4, r.top, r.right - 40, r.bottom);
        ctx->setFont(hem::ui::font(r.getHeight() * 0.6));
        ctx->setFontColor(CColor(0, 240, 255, 40));
        ctx->drawString("88.8", num, kRightText);
        ctx->setFontColor(hem::ui::kCyan);
        char b[16];
        if (valid_) std::snprintf(b, sizeof b, "%.1f", ms_);
        else std::snprintf(b, sizeof b, "--.-");
        ctx->drawString(b, num, kRightText);
        ctx->setFont(hem::ui::font(r.getHeight() * 0.36, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString("ms", CRect(r.right - 36, r.top, r.right - 6, r.bottom), kCenterText);
        setDirty(false);
    }
private:
    double ms_ = -1.0;
    bool valid_ = false;
};

// ================================================================================================ panel
DeclipPanel DeclipPanel::build(const PanelData& data, IControlListener* listener) {
    DeclipPanel p;
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("declip_bg.png"));
    constexpr int kFrames = 128;
    struct K { ParamID id; L::Rect r; const char* tip; };
    for (const K& k : {K{kParamThreshold, L::kKnobThreshold, "CLIP THRESHOLD: the clip level, -12 to 0 dBFS, when AUTO THRESH is off"},
                       K{kParamCurve, L::kKnobCurve, "REPAIR CURVE: HARD = only flat tops at the level (app), LINEAR = within 1 %, SOFT = within 3 % (rounded tops)"},
                       K{kParamPunch, L::kKnobPunch, "PUNCH / TRANSIENT: how tall a rebuilt peak may get, 1x (0 %) to 4x (100 %, app) the clip level"},
                       K{kParamHf, L::kKnobHf, "HF RESTORE: detail of the model that rebuilds the peak (AR order 8 to 48; 6 = 32, app)"},
                       K{kParamTrim, L::kKnobTrim, "OUTPUT TRIM: -12 to +12 dB on the output (rebuilt peaks can pass 0 dBFS)"},
                       K{kParamBudget, L::kKnobBudget, "BUDGET LIMIT: most the repairs may raise the level over 4 s, 0.5 to 3 dB"}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames, static_cast<float>(kDefaults[k.id]));
        c->setArcRadius(k.r.w / 2.0 + 2.0);
        c->setTooltipText(k.tip);
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* mx = new hem::ui::HFader(rectOf(L::kSliderMix), listener, kParamMix, handle, static_cast<float>(kDefaults[kParamMix]));
    mx->setTooltipText("DRY / WET MIX: share of the repair. 0 % = nothing changes (default), 100 % = the app's declip");
    p.root->addView(mx);
    p.controls[kParamMix] = mx;
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamAuto, L::kToggleAuto, "AUTO THRESH: up = clip level from the running peak (app), down = CLIP THRESHOLD knob"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: the input, delayed by the plugin latency, bit for bit"},
                       T{kParamDelta, L::kToggleDelta, "DELTA LISTEN: up = hear only what the repair changes"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.lockBtn = new hem::ui::LampButton(rectOf(L::kBtnLock), bitmap("btn_lock.png"));
    p.lockBtn->setTooltipText("PEAK LOCK: lit = the clip level found so far is held");
    p.root->addView(p.lockBtn);
    p.screen = new DeclipScreen(rectOf(L::kScreen));
    p.metersIn = new DeclipMetersIn(rectOf(L::kMetersIn));
    p.metersOut = new DeclipMetersOut(rectOf(L::kMetersOut));
    p.latency = new DeclipLatency(rectOf(L::kLatency));
    for (CView* v : std::initializer_list<CView*>{p.screen, p.metersIn, p.metersOut, p.latency}) p.root->addView(v);
    p.refresh(data);
    return p;
}

void DeclipPanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void DeclipPanel::refresh(const PanelData& data) {
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CControl* c = controls[i];
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(static_cast<ParamID>(i)));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    const bool lock = data.param(kParamLock) > 0.5;
    if (lockBtn) lockBtn->setLamp(lock ? hem::ui::LampButton::Lamp::On : hem::ui::LampButton::Lamp::Off, false);
    const DisplayData& d = data.display();
    const bool active = data.param(kParamMix) > 0.0;
    std::string top;
    if (std::chrono::steady_clock::now() < readoutUntil) top = readoutText;
    else {
        char b[160];
        if (data.param(kParamBypass) > 0.5) std::snprintf(b, sizeof b, "BYPASSED");
        else if (!active) std::snprintf(b, sizeof b, "DRY / WET 0 %%: NOTHING IS CHANGED");
        else if (!d.valid || d.clipLevelDb <= -119.0)
            std::snprintf(b, sizeof b, "%s", data.param(kParamAuto) > 0.5 ? "AUTO THRESH: NO CLIPPING AT FULL SCALE FOUND" : "WAITING FOR AUDIO");
        else std::snprintf(b, sizeof b, "CLIP LEVEL %.2f dBFS   %.0f CLIPS REPAIRED / s   PEAKS +%.1f dB%s%s", d.clipLevelDb, d.runsPerSec,
                           data.param(kOutRepairDb) * kMaxRepairDb, lock ? "   LOCKED" : "",
                           data.param(kParamDelta) > 0.5 ? "   HEARING THE CHANGE ONLY" : "");
        top = b;
    }
    std::string bottom;
    {
        char b[160];
        const Settings s = [&] {
            double p[kNumParams];
            for (int i = 0; i < kNumParams; ++i) p[i] = data.param(static_cast<ParamID>(i));
            return settingsFromNorm(p);
        }();
        std::snprintf(b, sizeof b, "%s.  Curve %s.  AR order %d.  Peaks up to %.2fx the level.", s.autoThresh ? "AUTO THRESH" : "Manual threshold",
                      s.curve == 0 ? "SOFT" : s.curve == 1 ? "LINEAR" : "HARD", s.arOrder, 1.0 + 3.0 * s.punch);
        bottom = b;
    }
    if (screen) screen->set(d, top, bottom);
    if (metersIn) metersIn->set(data.param(kOutInputDb), data.param(kOutRepairDb));
    if (metersOut) metersOut->set(data.param(kOutOutputDb), data.param(kOutBudgetUsed));
    if (latency) latency->set(d.valid ? 1000.0 * d.latencySamples / std::max(1.0, d.sampleRate) : 0.0, d.valid);
}

// ================================================================================================ editor
DeclipEditor::DeclipEditor(DeclipController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API DeclipEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = DeclipPanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        auto fn = [this](CControl* cc) {
            const auto id = static_cast<ParamID>(cc->getTag());
            double v = cc->getValueNormalized();
            if (id == kParamCurve) v = std::round(v * 2.0) / 2.0;
            panel_.showReadout(formatValue(id, v));
        };
        if (auto* k = dynamic_cast<hem::ui::FilmKnob*>(c)) k->setReadout(fn);
        if (auto* f = dynamic_cast<hem::ui::HFader*>(c)) f->setReadout(fn);
    }
    panel_.lockBtn->setOnPress([this](bool down) {
        if (!down) return;
        const double v = ctl_->getParamNormalized(kParamLock) > 0.5 ? 0.0 : 1.0;
        ctl_->beginEdit(kParamLock);
        setParam(kParamLock, v);
        ctl_->endEdit(kParamLock);
        panel_.showReadout(formatValue(kParamLock, v));
    });
    frame->enableTooltips(true);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33, true);
    ctl_->requestDisplay();
    return true;
}

void PLUGIN_API DeclipEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = DeclipPanel{};
}

void DeclipEditor::onTimer() {
    ctl_->requestDisplay();
    panel_.refresh(*this);
}

void DeclipEditor::setParam(ParamID id, double v) {
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void DeclipEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    double v = control->getValueNormalized();
    if (id == kParamCurve) v = std::round(v * 2.0) / 2.0; // 3 positions
    setParam(id, v);
    if (id == kParamAuto || id == kParamBypass || id == kParamDelta) panel_.showReadout(formatValue(id, v));
}

void DeclipEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void DeclipEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double DeclipEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const DisplayData& DeclipEditor::display() const { return ctl_->display(); }

} // namespace hem::declip
