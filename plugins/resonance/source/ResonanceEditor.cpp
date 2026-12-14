// HEM Resonance Guard - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ResonanceEditor.h"

#include "ResonanceLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::res {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }
constexpr double kHopSec48 = 512.0 / 48000.0;

const char* nameOf(ParamID id) {
    switch (id) {
    case kParamThreshold: return "THRESHOLD";
    case kParamSensitivity: return "SENSITIVITY";
    case kParamBand: return "BAND SELECT";
    case kParamSharpness: return "SHARPNESS / Q";
    case kParamRecovery: return "RECOVERY / RELEASE";
    case kParamBudget: return "BUDGET LIMIT";
    case kParamDepth: return "DEPTH";
    case kParamDetection: return "DETECTION";
    case kParamBypass: return "BYPASS";
    case kParamHear: return "HEAR / MONITOR";
    case kParamLock: return "LOCK";
    default: return "";
    }
}
const char* bandName(Band b) {
    switch (b) {
    case Band::All: return "ALL 2 - 12 kHz";
    case Band::Low: return "LOW 2 - 4 kHz";
    case Band::Mid: return "MID 4 - 8 kHz";
    case Band::High: return "HIGH 8 - 12 kHz";
    case Band::Wide: return "WIDE 0.5 - 16 kHz";
    }
    return "";
}
void bandHz(Band b, double& lo, double& hi) {
    lo = 2000.0;
    hi = 12000.0;
    if (b == Band::Low) { lo = 2000.0; hi = 4000.0; }
    if (b == Band::Mid) { lo = 4000.0; hi = 8000.0; }
    if (b == Band::High) { lo = 8000.0; hi = 12000.0; }
    if (b == Band::Wide) { lo = 500.0; hi = 16000.0; }
}
} // namespace

std::string formatValue(ParamID id, double v) {
    char b[112];
    const double c = std::clamp(v, 0.0, 1.0);
    switch (id) {
    case kParamThreshold: std::snprintf(b, sizeof b, "THRESHOLD %.1f dB above the neighbouring peaks", kThrMinDb + c * (kThrMaxDb - kThrMinDb)); return b;
    case kParamSensitivity: std::snprintf(b, sizeof b, "SENSITIVITY %.0f %% (peak %.0f dB over the local median)", c * 100.0, 25.0 - 20.0 * c); return b;
    case kParamBand: return std::string("BAND SELECT ") + bandName(bandFromNorm(c));
    case kParamSharpness: std::snprintf(b, sizeof b, "SHARPNESS %.0f %% (notch spread %.1f bins each side)", c * 100.0, widthFromNorm(c)); return b;
    case kParamRecovery: std::snprintf(b, sizeof b, "RECOVERY %.0f ms", releaseMs(releaseFromNorm(c), kHopSec48)); return b;
    case kParamBudget: std::snprintf(b, sizeof b, "BUDGET LIMIT %.1f dB per band over 4 s", kBudgetMinDb + c * (kBudgetMaxDb - kBudgetMinDb)); return b;
    case kParamDepth: std::snprintf(b, sizeof b, c == 0.0 ? "DEPTH 0 %% (no change)" : "DEPTH %.0f %% (app Gentle 60, Deep 100)", c * 100.0); return b;
    case kParamDetection:
        return c > 0.5 ? "DETECTION SMOOTH: +-12 frames (app), latency 171 ms at 48 kHz"
                       : "DETECTION FAST: +-6 frames, latency 107 ms at 48 kHz";
    case kParamHear: return c > 0.5 ? "HEAR: only the resonances being removed" : "HEAR OFF: processed output";
    case kParamLock: return c > 0.5 ? "LOCK ON: notches held" : "LOCK OFF: notches follow the music";
    default: return std::string(nameOf(id)) + (c > 0.5 ? " ON" : " OFF");
    }
}

// ================================================================================================ display views
class ResScreen : public CView {
public:
    explicit ResScreen(const CRect& r) : CView(r) {
        setTooltipText("Live input spectrum (cyan), the cut applied right now (amber, 0 to -12 dB) and the band being watched.");
    }
    void set(const DisplayData& d, Band band, const std::string& top, const std::string& bottom) {
        d_ = d;
        band_ = band;
        top_ = top;
        bottom_ = bottom;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect sp(r.left + 30, r.top + 18, r.right - 8, r.bottom - 26);
        const auto xOf = [&](double hz) { return sp.left + std::log(std::clamp(hz, 20.0, 20000.0) / 20.0) / std::log(1000.0) * sp.getWidth(); };
        constexpr double kTop = 0.0, kSpan = 96.0; // spectrum 0 .. -96 dBFS
        const auto yOf = [&](double db) { return sp.top + std::clamp((kTop - db) / kSpan, 0.0, 1.0) * sp.getHeight(); };
        ctx->setLineWidth(1.0);
        ctx->setFont(hem::ui::font(7.5, false));
        for (int db = 0; db >= -96; db -= 24) {
            const double y = yOf(db);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(sp.left, y), CPoint(sp.right, y));
            char t[8];
            std::snprintf(t, sizeof t, "%d", db);
            ctx->setFontColor(CColor(0, 240, 255, 110));
            ctx->drawString(t, CRect(r.left + 2, y - 5, sp.left - 3, y + 5), kRightText);
        }
        struct G { double hz; const char* t; };
        for (const G& g : {G{20, "20 Hz"}, G{50, "50"}, G{100, "100"}, G{200, "200"}, G{500, "500"}, G{1000, "1 kHz"}, G{2000, "2k"},
                           G{5000, "5k"}, G{10000, "10k"}, G{20000, "20k"}}) {
            const double x = xOf(g.hz);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
            ctx->setFontColor(CColor(0, 240, 255, 130));
            const double w = 34.0;
            const double lx = g.hz == 20000 ? x - w : g.hz == 20 ? x : x - w / 2;
            ctx->drawString(g.t, CRect(lx, sp.bottom + 2, lx + w, sp.bottom + 12), g.hz == 20000 ? kRightText : g.hz == 20 ? kLeftText : kCenterText);
        }
        double lo = 0, hi = 0;
        bandHz(band_, lo, hi);
        ctx->setFillColor(CColor(0, 240, 255, 16));
        ctx->drawRect(CRect(xOf(lo), sp.top, xOf(hi), sp.bottom), kDrawFilled);
        ctx->setFrameColor(CColor(0, 240, 255, 120));
        ctx->drawLine(CPoint(xOf(lo), sp.top), CPoint(xOf(lo), sp.bottom));
        ctx->drawLine(CPoint(xOf(hi), sp.top), CPoint(xOf(hi), sp.bottom));
        constexpr int B = ResonanceCore::kDisplayBands;
        if (d_.valid) {
            const double bw = sp.getWidth() / B;
            for (int i = 0; i < B; ++i) {
                const double y = yOf(d_.specDb[static_cast<std::size_t>(i)]);
                ctx->setFillColor(CColor(0, 240, 255, 110));
                ctx->drawRect(CRect(sp.left + i * bw, y, sp.left + (i + 1) * bw, sp.bottom), kDrawFilled);
            }
            // applied cut: 0 dB on the top line, -12 dB at the bottom
            CDrawContext::LineList lines;
            const auto gy = [&](float g) { return sp.top + 2.0 + std::clamp(-g / kMaxCutDb, 0.0, 1.0) * (sp.getHeight() - 4.0); };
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
        ctx->drawString(bottom_.c_str(), CRect(r.left + 8, r.bottom - 12, r.right - 8, r.bottom - 1), kLeftText);
        setDirty(false);
    }
private:
    DisplayData d_;
    Band band_ = Band::All;
    std::string top_, bottom_;
};

class ResMeters : public CView {
public:
    explicit ResMeters(const CRect& r) : CView(r) {
        setTooltipText("INPUT: input peak, -60 to 0 dBFS. GR: the deepest notch applied right now, 0 to 12 dB.");
    }
    void set(double inNorm, double grNorm) {
        in_ = inNorm;
        gr_ = grNorm;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = r.top + 8, bottom = r.bottom - 22;
        const CRect a(r.left + 14, top, r.left + 34, bottom);
        const CRect b(r.right - 34, top, r.right - 14, bottom);
        hem::ui::drawLedColumn(ctx, a, in_, 28, true);
        const int segs = 28;
        const double gap = 2.0, h = (b.getHeight() - gap * (segs - 1)) / segs;
        const int lit = static_cast<int>(std::floor(std::clamp(gr_, 0.0, 1.0) * segs + 1e-9));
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
        ctx->setFont(hem::ui::font(7.0, false));
        for (int k = 0; k <= 4; ++k) {
            const double t = k / 4.0;
            char s1[8], s2[8];
            std::snprintf(s1, sizeof s1, "%d", -60 + 15 * k);
            std::snprintf(s2, sizeof s2, "%.0f", kMaxCutDb * t);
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

class ResBudget : public CView {
public:
    explicit ResBudget(const CRect& r) : CView(r) {
        setTooltipText("CORRECTION BUDGET: the most any 1/3-octave band has lost over the last 4 seconds (not counting the "
                       "resonances' own excess), as a share of BUDGET LIMIT. At 100 % the notches in that band are held back.");
    }
    void set(double used) {
        used_ = used;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const CRect col(r.left + 16, r.top + 8, r.left + 38, r.bottom - 8);
        hem::ui::drawLedColumn(ctx, col, used_, 18, true);
        ctx->setFont(hem::ui::font(11.0));
        ctx->setFontColor(hem::ui::kCyan);
        char b[32];
        std::snprintf(b, sizeof b, "%.0f %%", std::clamp(used_, 0.0, 1.0) * 100.0);
        ctx->drawString(b, CRect(col.right + 2, r.top + 20, r.right - 2, r.top + 40), kCenterText);
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString("USED", CRect(col.right + 2, r.top + 42, r.right - 2, r.top + 54), kCenterText);
        ctx->drawString("LAST 4 s", CRect(col.right + 2, r.top + 56, r.right - 2, r.top + 68), kCenterText);
        setDirty(false);
    }
private:
    double used_ = 0.0;
};

// RESONANCE COUNT: notches deeper than 1 dB right now, two cyan digits.
class ResCount : public CView {
public:
    explicit ResCount(const CRect& r) : CView(r) { setTooltipText("RESONANCE COUNT: notches deeper than 1 dB right now"); }
    void set(int n) {
        if (n == n_) return;
        n_ = n;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setFillColor(CColor(6, 10, 14, 255));
        ctx->drawRect(r, kDrawFilled);
        char b[8];
        std::snprintf(b, sizeof b, "%02d", std::clamp(n_, 0, 99));
        ctx->setFont(hem::ui::font(r.getHeight() * 0.72));
        ctx->setFontColor(CColor(0, 240, 255, 40));
        ctx->drawString("88", r, kCenterText);
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString(b, r, kCenterText);
        setDirty(false);
    }
private:
    int n_ = -1;
};

// ================================================================================================ panel
ResonancePanel ResonancePanel::build(const PanelData& data, IControlListener* listener) {
    ResonancePanel p;
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("resonance_bg.png"));
    constexpr int kFrames = 128;
    struct K { ParamID id; L::Rect r; const char* tip; };
    for (const K& k : {K{kParamThreshold, L::kKnobThreshold, "THRESHOLD: how far a peak must stand above every other peak within 1/3 octave to count (3 to 15 dB; app 8)"},
                       K{kParamSensitivity, L::kKnobSensitivity, "SENSITIVITY: how far a peak must stand above the local median (0 % = 25 dB, 50 % = 15 dB app, 100 % = 5 dB)"},
                       K{kParamBand, L::kKnobBand, "BAND SELECT: ALL 2-12 kHz (app), LOW 2-4, MID 4-8, HIGH 8-12, WIDE 0.5-16 kHz"},
                       K{kParamSharpness, L::kKnobSharpness, "SHARPNESS / Q: NARROW = only the ringing bin, middle = half on each neighbour (app), BROAD = 3 bins each side"},
                       K{kParamRecovery, L::kKnobRecovery, "RECOVERY / RELEASE: how fast a notch lets go once the ringing stops (middle = 60 ms, app)"},
                       K{kParamBudget, L::kKnobBudget, "BUDGET LIMIT: most any 1/3-octave band may lose over 4 s, beyond the ringing itself"}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames, static_cast<float>(kDefaults[k.id]));
        c->setArcRadius(k.r.w / 2.0 + 2.0);
        c->setTooltipText(k.tip);
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* dp = new hem::ui::HFader(rectOf(L::kSliderDepth), listener, kParamDepth, handle, static_cast<float>(kDefaults[kParamDepth]));
    dp->setTooltipText("DEPTH: how deep the notches go. 0 % = nothing changes (default); app Gentle = 60 %, Deep = 100 %");
    p.root->addView(dp);
    p.controls[kParamDepth] = dp;
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamDetection, L::kToggleDetection, "DETECTION: up = SMOOTH (+-12 frames, app, 171 ms latency), down = FAST (+-6 frames, 107 ms)"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: the input, delayed by the plugin latency, bit for bit"},
                       T{kParamHear, L::kToggleHear, "HEAR / MONITOR: up = hear only the resonances being removed"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.lockBtn = new hem::ui::LampButton(rectOf(L::kBtnLock), bitmap("btn_lock.png"));
    p.lockBtn->setTooltipText("LOCK: lit = the notches found so far are held and stop moving");
    p.root->addView(p.lockBtn);
    p.screen = new ResScreen(rectOf(L::kScreen));
    p.meters = new ResMeters(rectOf(L::kMeters));
    p.budget = new ResBudget(rectOf(L::kBudget));
    p.count = new ResCount(rectOf(L::kCount));
    for (CView* v : std::initializer_list<CView*>{p.screen, p.meters, p.budget, p.count}) p.root->addView(v);
    p.refresh(data);
    return p;
}

void ResonancePanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void ResonancePanel::refresh(const PanelData& data) {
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
    const double grDb = data.param(kOutGrDb) * kMaxCutDb;
    const int notches = static_cast<int>(std::lround(data.param(kOutCount) * 32.0));
    std::string top;
    if (std::chrono::steady_clock::now() < readoutUntil) top = readoutText;
    else {
        char b[128];
        if (data.param(kParamBypass) > 0.5) std::snprintf(b, sizeof b, "BYPASSED");
        else if (data.param(kParamDepth) <= 0.0) std::snprintf(b, sizeof b, "DEPTH 0 %%: NOTHING IS CHANGED");
        else std::snprintf(b, sizeof b, "%d NOTCH%s  DEEPEST %.1f dB%s%s", notches, notches == 1 ? "" : "ES", grDb, lock ? "   LOCKED" : "",
                           data.param(kParamHear) > 0.5 ? "   HEARING WHAT IS REMOVED" : "");
        top = b;
    }
    std::string bottom;
    {
        char b[160];
        const int hw = halfWindowFromNorm(data.param(kParamDetection));
        if (d.valid)
            std::snprintf(b, sizeof b, "Latency %.0f samples (%.1f ms)%s.  %s.", d.latencySamples, 1000.0 * d.latencySamples / std::max(1.0, d.sampleRate),
                          static_cast<int>(d.halfWindow) != hw ? ", new DETECTION applies when the host restarts the plugin" : "",
                          bandName(bandFromNorm(data.param(kParamBand))));
        else std::snprintf(b, sizeof b, "Detection +-%d frames.  %s.", hw, bandName(bandFromNorm(data.param(kParamBand))));
        bottom = b;
    }
    if (screen) screen->set(d, bandFromNorm(data.param(kParamBand)), top, bottom);
    if (meters) meters->set(data.param(kOutInputDb), data.param(kOutGrDb));
    if (budget) budget->set(data.param(kOutBudgetUsed));
    if (count) count->set(data.param(kParamDepth) > 0.0 ? notches : 0);
}

// ================================================================================================ editor
ResonanceEditor::ResonanceEditor(ResonanceController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API ResonanceEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = ResonancePanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        auto fn = [this](CControl* cc) {
            const auto id = static_cast<ParamID>(cc->getTag());
            double v = cc->getValueNormalized();
            if (id == kParamBand) v = std::round(v * (kBandCount - 1)) / (kBandCount - 1);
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

void PLUGIN_API ResonanceEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = ResonancePanel{};
}

void ResonanceEditor::onTimer() {
    ctl_->requestDisplay();
    panel_.refresh(*this);
}

void ResonanceEditor::setParam(ParamID id, double v) {
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void ResonanceEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    double v = control->getValueNormalized();
    if (id == kParamBand) v = std::round(v * (kBandCount - 1)) / (kBandCount - 1); // 5 positions
    setParam(id, v);
    if (id == kParamDetection || id == kParamBypass || id == kParamHear) panel_.showReadout(formatValue(id, v));
}

void ResonanceEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void ResonanceEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double ResonanceEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const DisplayData& ResonanceEditor::display() const { return ctl_->display(); }

} // namespace hem::res
