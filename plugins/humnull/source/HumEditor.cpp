// HEM Hum Null - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HumEditor.h"

#include "HumLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::hum {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const char* nameOf(ParamID id) {
    switch (id) {
    case kParamBase: return "BASE FREQ";
    case kParamDepth: return "HUM DEPTH";
    case kParamHarmonics: return "HARMONICS";
    case kParamWhine: return "WHINE FILTER";
    case kParamBandwidth: return "BANDWIDTH";
    case kParamDecay: return "DECAY / SMOOTH";
    case kParamAdapt: return "DYNAMIC ADAPTATION";
    case kParamMode: return "MODE";
    case kParamBypass: return "BYPASS";
    case kParamListen: return "LISTEN";
    case kParamNullLock: return "NULL LOCK";
    default: return "";
    }
}
} // namespace

double snapValue(ParamID id, double v) {
    v = std::clamp(v, 0.0, 1.0);
    if (id == kParamBase) return std::round(v * 2.0) / 2.0;
    if (id == kParamHarmonics) return std::round(v * (kMaxHarm - 1)) / (kMaxHarm - 1);
    return v;
}

std::string formatValue(ParamID id, double v) {
    char b[96];
    const double c = std::clamp(v, 0.0, 1.0);
    switch (id) {
    case kParamBase: {
        const Base base = baseFromNorm(c);
        return base == Base::Hz50 ? "BASE FREQ 50 Hz" : base == Base::Hz60 ? "BASE FREQ 60 Hz" : "BASE FREQ AUTO (finds 50 or 60 Hz)";
    }
    case kParamDepth: std::snprintf(b, sizeof b, c == 0.0 ? "HUM DEPTH 0 %% (no change)" : "HUM DEPTH %.0f %%", c * 100.0); return b;
    case kParamHarmonics: std::snprintf(b, sizeof b, "HARMONICS 1 to %d", harmonicsFromNorm(c)); return b;
    case kParamWhine: {
        const double hz = whineHzFromNorm(c);
        if (hz <= 0.0) return "WHINE FILTER OFF";
        std::snprintf(b, sizeof b, "WHINE FILTER %.0f Hz", hz);
        return b;
    }
    case kParamBandwidth: std::snprintf(b, sizeof b, "BANDWIDTH +-%.2f Hz tracking range", bandHzFromNorm(c)); return b;
    case kParamDecay: std::snprintf(b, sizeof b, "DECAY / SMOOTH %.2f s", decaySecFromNorm(c)); return b;
    case kParamAdapt: std::snprintf(b, sizeof b, "DYNAMIC ADAPTATION %.0f %%%s", c * 100.0, c == 0.0 ? " (frequency held)" : ""); return b;
    case kParamMode: return c > 0.5 ? "MODE TRACKING: follows mains drift" : "MODE FIXED: exactly 50 / 60 Hz";
    case kParamListen: return c > 0.5 ? "LISTEN: only the hum being removed" : "LISTEN OFF: processed output";
    case kParamNullLock: return c > 0.5 ? "NULL LOCK ON: hum model frozen" : "NULL LOCK OFF: model keeps learning";
    default: return std::string(nameOf(id)) + (c > 0.5 ? " ON" : " OFF");
    }
}

// ================================================================================================ display views
class HumScreen : public CView {
public:
    explicit HumScreen(const CRect& r) : CView(r) {
        setTooltipText("Live spectrum, 20 Hz to 20 kHz: input (dim cyan), output (bright cyan). Amber marks are the hum lines "
                       "being removed (filled = locked), the amber dashed line is the whine tone.");
    }
    void set(const DisplayData& d, int harmonics, bool whineOn, const std::string& top, const std::string& bottom) {
        d_ = d;
        harmonics_ = harmonics;
        whineOn_ = whineOn;
        top_ = top;
        bottom_ = bottom;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect sp(r.left + 8, r.top + 18, r.right - 8, r.bottom - 16);
        const auto xOf = [&](double hz) {
            return sp.left + std::log(std::clamp(hz, kDisplayLoHz, kDisplayHiHz) / kDisplayLoHz) / std::log(kDisplayHiHz / kDisplayLoHz) * sp.getWidth();
        };
        constexpr double kTop = -10.0, kSpan = 100.0; // -10 .. -110 dBFS
        const auto yOf = [&](double db) { return sp.top + std::clamp((kTop - db) / kSpan, 0.0, 1.0) * sp.getHeight(); };
        ctx->setLineWidth(1.0);
        ctx->setFont(hem::ui::font(7.5, false));
        for (int db = -30; db >= -110; db -= 20) {
            const double y = yOf(db);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(sp.left, y), CPoint(sp.right, y));
            char t[8];
            std::snprintf(t, sizeof t, "%d", db);
            ctx->setFontColor(CColor(0, 240, 255, 90));
            ctx->drawString(t, CRect(sp.left + 2, y - 10, sp.left + 30, y), kLeftText);
        }
        struct G { double hz; const char* t; };
        for (const G& g : {G{50, "50"}, G{100, "100"}, G{200, "200"}, G{500, "500"}, G{1000, "1k"}, G{2000, "2k"}, G{5000, "5k"},
                           G{10000, "10k"}}) {
            const double x = xOf(g.hz);
            ctx->setFrameColor(CColor(0, 240, 255, 26));
            ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
            ctx->setFontColor(CColor(0, 240, 255, 110));
            ctx->drawString(g.t, CRect(x + 2, sp.bottom - 10, x + 30, sp.bottom), kLeftText);
        }
        if (d_.valid) {
            const double bw = sp.getWidth() / kDisplayBands;
            for (int i = 0; i < kDisplayBands; ++i) {
                const double y = yOf(d_.inDb[static_cast<std::size_t>(i)]);
                ctx->setFillColor(CColor(0, 240, 255, 55));
                ctx->drawRect(CRect(sp.left + i * bw, y, sp.left + (i + 1) * bw, sp.bottom), kDrawFilled);
            }
            CDrawContext::LineList lines;
            CPoint prev(sp.left + 0.5 * bw, yOf(d_.outDb[0]));
            for (int i = 1; i < kDisplayBands; ++i) {
                const CPoint p(sp.left + (i + 0.5) * bw, yOf(d_.outDb[static_cast<std::size_t>(i)]));
                lines.emplace_back(prev, p);
                prev = p;
            }
            ctx->setLineWidth(1.4);
            ctx->setFrameColor(hem::ui::kCyan);
            ctx->drawLines(lines);
            // hum lines: amber marker at each harmonic in use; filled = steady and being removed
            if (d_.f0 > 0.0) {
                for (int h = 1; h <= harmonics_; ++h) {
                    const double f = h * d_.f0;
                    if (f > kDisplayHiHz || f > 0.45 * d_.sampleRate) break;
                    const double x = xOf(f);
                    const bool on = d_.harmOn[static_cast<std::size_t>(h - 1)];
                    CGraphicsPath* path = ctx->createGraphicsPath();
                    if (path) {
                        path->beginSubpath(CPoint(x - 4, sp.top + 2));
                        path->addLine(CPoint(x + 4, sp.top + 2));
                        path->addLine(CPoint(x, sp.top + 9));
                        path->closeSubpath();
                        if (on) {
                            ctx->setFillColor(hem::ui::kAmber);
                            ctx->drawGraphicsPath(path, CDrawContext::kPathFilled);
                        } else {
                            ctx->setFrameColor(CColor(255, 140, 0, 120));
                            ctx->setLineWidth(1.0);
                            ctx->drawGraphicsPath(path, CDrawContext::kPathStroked);
                        }
                        path->forget();
                    }
                    ctx->setFrameColor(on ? CColor(255, 140, 0, 150) : CColor(255, 140, 0, 40));
                    ctx->setLineWidth(1.0);
                    ctx->drawLine(CPoint(x, sp.top + 10), CPoint(x, sp.bottom));
                }
            }
            if (whineOn_ && d_.whineHz > 0.0) {
                const double x = xOf(d_.whineHz);
                ctx->setFrameColor(hem::ui::kAmber);
                ctx->setLineWidth(1.2);
                ctx->setLineStyle(CLineStyle(CLineStyle::kLineCapButt, CLineStyle::kLineJoinMiter, 0, {3.0, 3.0}));
                ctx->drawLine(CPoint(x, sp.top), CPoint(x, sp.bottom));
                ctx->setLineStyle(kLineSolid);
            }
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
    int harmonics_ = 8;
    bool whineOn_ = false;
    std::string top_, bottom_;
};

// INPUT: input peak (-60..0 dBFS). REDUCTION: level of what is being removed relative to the input (-60..0 dB).
class HumMeters : public CView {
public:
    explicit HumMeters(const CRect& r) : CView(r) {
        setTooltipText("INPUT: input peak, -60 to 0 dBFS. REDUCTION: how loud the removed hum is compared with the input, -60 to 0 dB.");
    }
    void set(double inNorm, double remNorm) {
        in_ = inNorm;
        rem_ = remNorm;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = r.top + 6, bottom = r.bottom - 8;
        const CRect a(r.left + 14, top, r.left + 34, bottom);
        const CRect b(r.right - 34, top, r.right - 14, bottom);
        hem::ui::drawLedColumn(ctx, a, in_, 24, true);
        // amber column from the bottom
        const int segs = 24;
        const double gap = 2.0, h = (b.getHeight() - gap * (segs - 1)) / segs;
        const int lit = static_cast<int>(std::floor(std::clamp(rem_, 0.0, 1.0) * segs + 1e-9));
        for (int i = 0; i < segs; ++i) {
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
        ctx->setFont(hem::ui::font(7.0, false));
        for (int k = 0; k <= 4; ++k) {
            const double t = k / 4.0;
            char s1[8];
            std::snprintf(s1, sizeof s1, "%d", -60 + 15 * k);
            const double y = bottom - (bottom - top) * t;
            ctx->setFontColor(CColor(0, 240, 255, 170));
            ctx->drawString(s1, CRect(a.right + 1, y - 5, a.right + 24, y + 5), kLeftText);
            ctx->setFontColor(CColor(255, 140, 0, 190));
            ctx->drawString(s1, CRect(b.left - 24, y - 5, b.left - 2, y + 5), kRightText);
        }
        setDirty(false);
    }
private:
    double in_ = 0.0, rem_ = 0.0;
};

// CORRECTION BUDGET box: the fundamental in use, one lamp per hum line (lit = steady and being removed), and how loud
// the removed part is compared with the input.
class HumLines : public CView {
public:
    explicit HumLines(const CRect& r) : CView(r) {
        setTooltipText("Fundamental in use, the 16 hum lines (lit = steady and being removed; dark = left alone because it is "
                       "not steady; grey = above HARMONICS), and the removed level re the input.");
    }
    void set(const DisplayData& d, int harmonics, bool autoBase, double removedDb, bool active) {
        d_ = d;
        harmonics_ = harmonics;
        auto_ = autoBase;
        removedDb_ = removedDb;
        active_ = active;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        char b[48];
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString("FUNDAMENTAL", CRect(r.left, r.top + 4, r.right, r.top + 14), kCenterText);
        ctx->setFont(hem::ui::font(12.0));
        if (d_.valid && d_.f0 > 0.0) {
            std::snprintf(b, sizeof b, "%.2f Hz", d_.f0);
            ctx->setFontColor(hem::ui::kCyan);
        } else {
            std::snprintf(b, sizeof b, "%s", auto_ ? "SEARCHING" : "--");
            ctx->setFontColor(CColor(120, 124, 130, 255));
        }
        ctx->drawString(b, CRect(r.left, r.top + 15, r.right, r.top + 33), kCenterText);
        // 4 x 4 lamps
        const double cell = 22.0, gx = r.left + (r.getWidth() - 4 * cell) / 2.0, gy = r.top + 40;
        ctx->setFont(hem::ui::font(7.0));
        for (int h = 1; h <= kMaxHarm; ++h) {
            const int col = (h - 1) % 4, row = (h - 1) / 4;
            const CRect c(gx + col * cell + 3, gy + row * cell + 3, gx + (col + 1) * cell - 3, gy + (row + 1) * cell - 3);
            const bool inUse = h <= harmonics_;
            const bool on = inUse && d_.valid && d_.harmOn[static_cast<std::size_t>(h - 1)];
            if (on) {
                ctx->setFillColor(CColor(0, 240, 255, 60));
                ctx->drawEllipse(CRect(c.left - 2, c.top - 2, c.right + 2, c.bottom + 2), kDrawFilled);
                ctx->setFillColor(hem::ui::kCyan);
            } else {
                ctx->setFillColor(inUse ? CColor(10, 40, 46, 255) : CColor(30, 32, 36, 255));
            }
            ctx->drawEllipse(c, kDrawFilled);
            std::snprintf(b, sizeof b, "%d", h);
            ctx->setFontColor(on ? hem::ui::kObsidian : inUse ? CColor(0, 240, 255, 120) : CColor(90, 94, 100, 255));
            ctx->drawString(b, c, kCenterText);
        }
        const double ty = gy + 4 * cell + 4;
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString("REMOVED", CRect(r.left, ty, r.right, ty + 10), kCenterText);
        ctx->setFont(hem::ui::font(10.0));
        if (active_ && removedDb_ > -59.5) {
            std::snprintf(b, sizeof b, "%.1f dB", removedDb_);
            ctx->setFontColor(hem::ui::kAmber);
        } else {
            std::snprintf(b, sizeof b, "%s", active_ ? "< -60 dB" : "NOTHING");
            ctx->setFontColor(CColor(120, 124, 130, 255));
        }
        ctx->drawString(b, CRect(r.left, ty + 10, r.right, ty + 24), kCenterText);
        setDirty(false);
    }
private:
    DisplayData d_;
    int harmonics_ = 8;
    bool auto_ = true, active_ = false;
    double removedDb_ = -120.0;
};

// WHINE LEVEL lamp: lit amber while the whine tone is locked, brightness follows its level.
class HumLamp : public CView {
public:
    explicit HumLamp(const CRect& r) : CView(r) { setTooltipText("WHINE LEVEL: lit while WHINE FILTER has locked onto a steady tone"); }
    void set(double level01) {
        if (std::abs(level01 - level_) < 1e-3) return;
        level_ = level01;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const auto a = static_cast<uint8_t>(std::lround(40 + 215 * std::clamp(level_, 0.0, 1.0)));
        ctx->setFillColor(level_ > 0.0 ? CColor(255, 140, 0, a) : CColor(52, 36, 18, 255));
        ctx->drawEllipse(CRect(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2), kDrawFilled);
        setDirty(false);
    }
private:
    double level_ = 0.0;
};

// ================================================================================================ panel
HumPanel HumPanel::build(const PanelData& data, IControlListener* listener) {
    HumPanel p;
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("humnull_bg.png"));
    constexpr int kFrames = 128;
    struct K { ParamID id; L::Rect r; const char* tip; };
    for (const K& k : {K{kParamBase, L::kKnobBase, "BASE FREQ: 50 Hz, 60 Hz, or AUTO (finds whichever mains family is steadily present)"},
                       K{kParamDepth, L::kKnobDepth, "HUM DEPTH: how much of the modelled hum is subtracted. 0 = nothing changes (default). Starts after 10 s of unbroken, level hum; a tone that rests or moves in level is left alone"},
                       K{kParamHarmonics, L::kKnobHarmonics, "HARMONICS: how many hum lines (fundamental and its multiples) are modelled, 1 to 16"},
                       K{kParamWhine, L::kKnobWhine, "WHINE FILTER: OFF, or the frequency of one steady whine tone (1 to 20 kHz; old TVs and monitors near 15.7 kHz)"},
                       K{kParamBandwidth, L::kKnobBandwidth, "BANDWIDTH: how far the fundamental may drift and still be followed (+-0.05 to +-1 Hz)"},
                       K{kParamDecay, L::kKnobDecay, "DECAY / SMOOTH: averaging time of the hum model. Long = steadier and cleaner, short = follows changes faster"}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames, static_cast<float>(kDefaults[k.id]));
        c->setArcRadius(k.r.w / 2.0 + 2.0);
        c->setTooltipText(k.tip);
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* ad = new hem::ui::HFader(rectOf(L::kSliderAdapt), listener, kParamAdapt, handle, static_cast<float>(kDefaults[kParamAdapt]));
    ad->setTooltipText("DYNAMIC ADAPTATION: how fast the frequency lock follows mains drift. 0 % = frequency held");
    p.root->addView(ad);
    p.controls[kParamAdapt] = ad;
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamMode, L::kToggleMode, "MODE: up = TRACKING (follows mains drift), down = FIXED (exactly 50 / 60 Hz)"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: the input, bit for bit"},
                       T{kParamListen, L::kToggleListen, "LISTEN (HUM ONLY): up = hear only what is being removed"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.lockBtn = new hem::ui::LampButton(rectOf(L::kBtnLock), bitmap("btn_lock.png"));
    p.lockBtn->setTooltipText("NULL LOCK: lit = the hum model is frozen and keeps being subtracted (use it over loud passages)");
    p.root->addView(p.lockBtn);
    p.screen = new HumScreen(rectOf(L::kScreen));
    p.meters = new HumMeters(rectOf(L::kMeters));
    p.lines = new HumLines(rectOf(L::kBudget));
    p.whineLamp = new HumLamp(rectOf(L::kWhineLamp));
    for (CView* v : std::initializer_list<CView*>{p.screen, p.meters, p.lines, p.whineLamp}) p.root->addView(v);
    p.refresh(data);
    return p;
}

void HumPanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void HumPanel::refresh(const PanelData& data) {
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CControl* c = controls[i];
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(static_cast<ParamID>(i)));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    const bool lock = data.param(kParamNullLock) > 0.5;
    if (lockBtn) lockBtn->setLamp(lock ? hem::ui::LampButton::Lamp::On : hem::ui::LampButton::Lamp::Off, false);
    const DisplayData& d = data.display();
    const bool bypass = data.param(kParamBypass) > 0.5;
    const bool active = !bypass && data.param(kParamDepth) > 0.0;
    const int harmonics = harmonicsFromNorm(data.param(kParamHarmonics));
    const double whineHz = whineHzFromNorm(data.param(kParamWhine));
    const double removedDb = data.param(kOutRemovedDb) * 60.0 - 60.0;
    std::string top;
    if (std::chrono::steady_clock::now() < readoutUntil) top = readoutText;
    else {
        char b[128];
        if (bypass) std::snprintf(b, sizeof b, "BYPASSED");
        else if (!active) std::snprintf(b, sizeof b, "HUM DEPTH 0 %%: NOTHING IS CHANGED");
        else if (d.valid && d.f0 > 0.0 && d.lowTone == 2)
            std::snprintf(b, sizeof b, "THE %.0f Hz TONE MOVES LIKE A BASS NOTE: LEFT ALONE", d.f0);
        else if (d.valid && d.f0 > 0.0 && d.lowTone == 0)
            std::snprintf(b, sizeof b, "%.0f Hz TONE: NOT SURE IT IS HUM, LEFT ALONE%s", d.f0, lock ? "   MODEL FROZEN" : "");
        else if (d.valid && d.f0 > 0.0)
            std::snprintf(b, sizeof b, "LOCKED %d OF %d LINES ON %.2f Hz%s%s", d.locked, harmonics, d.f0, lock ? "   MODEL FROZEN" : "",
                          data.param(kParamListen) > 0.5 ? "   LISTENING TO THE HUM" : "");
        else std::snprintf(b, sizeof b, "LISTENING FOR A STEADY 50 / 60 Hz FAMILY");
        top = b;
    }
    std::string bottom;
    {
        char b[160];
        if (whineHz > 0.0)
            std::snprintf(b, sizeof b, "Latency 0 samples.  Whine filter %.0f Hz%s.", whineHz,
                          d.valid && d.whineDb > -119.0 ? (" locked at " + std::to_string(static_cast<int>(std::lround(d.whineDb))) + " dB RMS").c_str() : ", not locked");
        else if (active && d.valid && d.lowTone == 1)
            std::snprintf(b, sizeof b, "Takes out a tone held level for 10 s. A bass held that long looks the same: check LISTEN.");
        else std::snprintf(b, sizeof b, "Latency 0 samples.  Whine filter off.");
        bottom = b;
    }
    if (screen) screen->set(d, harmonics, whineHz > 0.0, top, bottom);
    if (meters) meters->set(data.param(kOutInputDb), active ? data.param(kOutRemovedDb) : 0.0);
    if (lines) lines->set(d, harmonics, baseFromNorm(data.param(kParamBase)) == Base::Auto, removedDb, active);
    if (whineLamp) {
        const double wdb = data.param(kOutWhineDb) * 90.0 - 90.0;
        whineLamp->set(whineHz > 0.0 && active && wdb > -89.0 ? std::clamp((wdb + 90.0) / 60.0, 0.15, 1.0) : 0.0);
    }
}

// ================================================================================================ editor
HumEditor::HumEditor(HumController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API HumEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = HumPanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        auto fn = [this](CControl* cc) {
            const auto id = static_cast<ParamID>(cc->getTag());
            panel_.showReadout(formatValue(id, snapValue(id, cc->getValueNormalized())));
        };
        if (auto* k = dynamic_cast<hem::ui::FilmKnob*>(c)) k->setReadout(fn);
        if (auto* f = dynamic_cast<hem::ui::HFader*>(c)) f->setReadout(fn);
    }
    panel_.lockBtn->setOnPress([this](bool down) {
        if (!down) return;
        const double v = ctl_->getParamNormalized(kParamNullLock) > 0.5 ? 0.0 : 1.0;
        ctl_->beginEdit(kParamNullLock);
        setParam(kParamNullLock, v);
        ctl_->endEdit(kParamNullLock);
        panel_.showReadout(formatValue(kParamNullLock, v));
    });
    frame->enableTooltips(true);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33, true);
    ctl_->requestDisplay();
    return true;
}

void PLUGIN_API HumEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = HumPanel{};
}

void HumEditor::onTimer() {
    ctl_->requestDisplay();
    panel_.refresh(*this);
}

void HumEditor::setParam(ParamID id, double v) {
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void HumEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    const double v = snapValue(id, control->getValueNormalized());
    setParam(id, v);
    if (id == kParamMode || id == kParamBypass || id == kParamListen) panel_.showReadout(formatValue(id, v));
}

void HumEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void HumEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double HumEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const DisplayData& HumEditor::display() const { return ctl_->display(); }

} // namespace hem::hum
