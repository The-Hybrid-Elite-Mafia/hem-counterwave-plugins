// HEM DepthMatrix - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DepthMatrixEditor.h"

#include "DepthMatrixLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::dmatrix {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const CColor kCyanText{40, 240, 255, 255};
const CColor kAmberText{255, 176, 40, 255};
const CColor kHallOrange{255, 112, 40, 255};
const CColor kHugeBlue{30, 200, 255, 255};
constexpr const char* kDelayTitles[kDelays] = {"DUAL ECHO", "TRIGGER ECHO", "SLAPBACK", "ENSEMBLE"};

std::string fmt(const char* f, double v) {
    char b[48];
    std::snprintf(b, sizeof b, f, v);
    return b;
}
std::string dbText(double db) {
    const double r = std::round(db * 10.0) / 10.0;
    if (std::abs(r) < 0.05) return "0.0 dB";
    return std::abs(r) >= 10.0 ? fmt("%+.0f dB", r) : fmt("%+.1f dB", r);
}
std::string msText(double ms) { return ms < 1000.0 ? fmt("%.0f ms", ms) : fmt("%.2f s", ms / 1000.0); }
std::string hzText(double hz) { return hz < 1000.0 ? fmt("%.0f Hz", hz) : fmt("%.1f kHz", hz / 1000.0); }
std::string rtText(double s) { return s < 10.0 ? fmt("%.1f s", s) : fmt("%.0f s", s); }
} // namespace

std::string readoutText(ParamID id, double v) {
    if (id < static_cast<ParamID>(kParamTrigEnable)) {
        const int d = static_cast<int>(id) / kDelayStride, k = static_cast<int>(id) % kDelayStride;
        switch (k) {
        case kDTime1:
        case kDTime2: {
            double ms = timeMsFromNorm(v);
            if (d == kEnsemble) ms = std::clamp(ms, 5.0, 40.0); // the ensemble's voices sit 5-40 ms behind
            return msText(ms);
        }
        case kDDiv1:
        case kDDiv2: return kDivisionNames[static_cast<std::size_t>(listIndex(v, kNumDivisions))];
        case kDSync: return v > 0.5 ? "SYNC" : "FREE";
        case kDFeedback:
        case kDModDepth: return fmt("%.0f %%", cl01(v) * 100.0);
        case kDOffset: {
            const double ms = linMap(v, -50.0, 50.0);
            return std::abs(ms) < 0.5 ? "0 ms" : fmt("%+.0f ms", ms);
        }
        case kDModRate: return fmt(modRateFromNorm(v) < 1.0 ? "%.2f Hz" : "%.1f Hz", modRateFromNorm(v));
        default: return "";
        }
    }
    if (id >= static_cast<ParamID>(kParamReverb0) && id < static_cast<ParamID>(kParamMatrix0)) {
        switch ((static_cast<int>(id) - kParamReverb0) % kReverbStride) {
        case kRPredelay: return fmt("%.0f ms", linMap(v, 0.0, kMaxPredelayMs));
        case kRRt:
        case kRRtLow:
        case kRRtHigh: return rtText(rtFromNorm(v));
        case kRSize: return fmt("%.0f %%", linMap(v, kSizeMin, kSizeMax) * 100.0);
        default: return "";
        }
    }
    if (id >= static_cast<ParamID>(kParamMatrix0) && id < static_cast<ParamID>(kParamStrip0)) return v <= 0.0005 ? "OFF" : dbText(sendDbFromNorm(v));
    if (id >= static_cast<ParamID>(kParamStrip0) && id < static_cast<ParamID>(kParamInput)) {
        switch ((static_cast<int>(id) - kParamStrip0) % kStripStride) {
        case kSFader: return v <= 0.0 ? "-inf dB" : dbText(faderDbFromNorm(v));
        case kSHp: return hzText(hpFromNorm(v));
        case kSLp: return hzText(lpFromNorm(v));
        default: return v > 0.5 ? "ON" : "OFF";
        }
    }
    switch (id) {
    case kParamEnsWidth:
    case kParamWet: return fmt("%.0f %%", cl01(v) * 100.0);
    case kParamInput:
    case kParamOutput: return dbText(gainDbFromNorm(v));
    case kParamVso: return listIndex(v, 3) == 0 ? "7.5 IPS" : listIndex(v, 3) == 1 ? "15 IPS" : "30 IPS";
    default: return v > 0.5 ? "ON" : "OFF";
    }
}

// ================================================================================================ display views
class Readout : public CView {
public:
    Readout(const CRect& r, double size, const CColor& col, CHoriTxtAlign align = kCenterText) : CView(r), size_(size), col_(col), align_(align) {
        setMouseEnabled(false);
    }
    void set(const std::string& t, bool dim = false) {
        if (t != text_ || dim != dim_) {
            text_ = t;
            dim_ = dim;
            invalid();
        }
    }
    void setColour(const CColor& c) {
        if (c != col_) {
            col_ = c;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        CColor c = col_;
        if (dim_) c.alpha = 90;
        hem::ui::drawGlowText(ctx, getViewSize(), text_.c_str(), size_, c, align_);
        setDirty(false);
    }
private:
    double size_;
    CColor col_;
    CHoriTxtAlign align_;
    std::string text_;
    bool dim_ = false;
};

// INPUT / OUTPUT LED bar: green, yellow from -12 dBFS, orange from -3, red over 0, on the printed marks.
class LedMeter : public CView {
public:
    LedMeter(const CRect& r, const double* markY) : CView(r), markY_(markY) {
        setMouseEnabled(false);
        setTooltipText("Peak level in dBFS (marks 0, -6, -12, -24, -48)");
    }
    double rowOf(double db) const {
        const CRect r = getViewSize();
        if (db >= 0.0) return std::max(r.top + 1.0, markY_[0] - (markY_[0] - r.top) * std::min(1.0, db / 3.0));
        for (int i = 1; i < 5; ++i)
            if (db >= L::kMeterMarkDb[i]) {
                const double t = (db - L::kMeterMarkDb[i]) / (L::kMeterMarkDb[i - 1] - L::kMeterMarkDb[i]);
                return markY_[i] + t * (markY_[i - 1] - markY_[i]);
            }
        const double t = std::clamp((db + 60.0) / 12.0, 0.0, 1.0); // -48 .. -60 down to the bottom of the bar
        return r.bottom - 1.0 - t * (r.bottom - 1.0 - markY_[4]);
    }
    void set(double db) {
        if (std::abs(db - db_) > 0.1) {
            db_ = db;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        const double top = rowOf(db_);
        for (double y = r.bottom - 2.0; y > top; y -= 2.25) {
            const double segDb = dbAt(y);
            CColor c(70, 225, 90, 255);
            if (segDb > 0.0) c = CColor(255, 60, 45, 255);
            else if (segDb > -3.0) c = CColor(255, 140, 0, 255);
            else if (segDb > -12.0) c = CColor(246, 214, 46, 255);
            ctx->setFillColor(CColor(c.red, c.green, c.blue, 50));
            ctx->drawRect(CRect(r.left - 0.5, y - 2.0, r.right + 0.5, y + 0.5), kDrawFilled);
            ctx->setFillColor(c);
            ctx->drawRect(CRect(r.left + 1.5, y - 1.5, r.right - 1.5, y), kDrawFilled);
        }
        setDirty(false);
    }
private:
    double dbAt(double y) const {
        double lo = -60.0, hi = 3.0;
        for (int i = 0; i < 30; ++i) {
            const double mid = 0.5 * (lo + hi);
            if (rowOf(mid) > y) lo = mid;
            else hi = mid;
        }
        return 0.5 * (lo + hi);
    }
    const double* markY_;
    double db_ = -80.0;
};

class TriggerLamp : public CView {
public:
    explicit TriggerLamp(const CRect& r) : CView(r) {
        setMouseEnabled(false);
        setTooltipText("Lit while the TRIGGER ECHO's input is open (a hit in AUTO, or MANUAL held)");
    }
    void set(bool on) {
        if (on != on_) {
            on_ = on;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        if (on_) {
            CRect g = r;
            g.extend(3.0, 3.0);
            ctx->setFillColor(CColor(0, 230, 255, 70));
            ctx->drawEllipse(g, kDrawFilled);
        }
        ctx->setFillColor(on_ ? CColor(60, 245, 255, 255) : CColor(20, 50, 58, 255));
        ctx->drawEllipse(r, kDrawFilled);
        setDirty(false);
    }
private:
    bool on_ = false;
};

// MANUAL: hold for a dub throw. Pressing switches TRIGGER to MANUAL and opens the echo's input until release.
class HoldButton : public CControl {
public:
    HoldButton(const CRect& r, IControlListener* l, int32_t controlTag, CBitmap* frames2, std::function<void(bool)> onHold)
        : CControl(r, l, controlTag), bmp_(frames2), onHold_(std::move(onHold)) {
        setWantsFocus(false);
    }
    void setLit(bool lit) {
        if (lit != lit_) {
            lit_ = lit;
            invalid();
        }
    }
    void draw(CDrawContext* ctx) override {
        if (bmp_) {
            const CCoord fh = bmp_->getHeight() / 2.0;
            bmp_->draw(ctx, getViewSize(), CPoint(0, (lit_ || held_) ? fh : 0.0), 1.0f);
        }
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        held_ = true;
        if (onHold_) onHold_(true);
        invalid();
        e.consumed = true;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        release();
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        release();
        e.consumed = true;
    }
    CLASS_METHODS(HoldButton, CControl)
private:
    void release() {
        if (!held_) return;
        held_ = false;
        if (onHold_) onHold_(false);
        invalid();
    }
    SharedPointer<CBitmap> bmp_;
    std::function<void(bool)> onHold_;
    bool lit_ = false, held_ = false;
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
        // a lit underline under the active letter (the plate prints "A/B")
        const CRect r = getViewSize();
        const double cx = r.getCenter().x, y = r.bottom - 5.0;
        const CRect line = slot_ == 0 ? CRect(cx - 11.0, y, cx - 3.0, y + 2.0) : CRect(cx + 3.0, y, cx + 11.0, y + 2.0);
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
            {"SIGNAL FLOW", "Input > the four delays (mixer strips 1-4) > ROUTING MATRIX: each delay feeds the four reverbs and/or the OUTPUT."},
            {"", "The reverbs come back on strips 5-8. WET / DRY mixes them with your dry signal, then OUTPUT."},
            {"DELAY EDITOR", "The tabs pick which delay the knobs show. TIME 1 = left echo, TIME 2 = right echo (1 ms - 2 s)."},
            {"", "SYNC: the times follow the song tempo in notes (the box under it = TIME 1's note; TIME 2's knob picks its own)."},
            {"", "FEEDBACK = repeats (tape-toned, never runs away). OFFSET pulls left/right apart. MOD = tape wow and flutter."},
            {"DUAL ECHO", "Stereo ping-style echo, separate left and right times."},
            {"TRIGGER ECHO", "Echoes only the hits (AUTO) or only while you hold MANUAL (dub throws). ENABLE off = echoes everything."},
            {"SLAPBACK", "One tape slap at TIME 1 (OFFSET spreads it left / right). VSO: 7.5 IPS darker, 15 IPS classic, 30 IPS bright."},
            {"ENSEMBLE", "Six moving voices 5-40 ms behind (TIME 1): thickens and widens. NARROW..WIDE spreads them."},
            {"REVERB EDITOR", "PLATE, ROOM, HALL, HUGE. RT = decay time (to -60 dB). RT LOW = below 250 Hz, RT HIGH = above 4 kHz."},
            {"", "PREDELAY = gap before the reverb. SIZE = room size (50-200 %; bigger = longer, sparser echoes)."},
            {"ROUTING MATRIX", "Send level from each delay (rows) to each reverb and to the OUTPUT (columns). Fully left = OFF."},
            {"MIXER STRIPS", "Fader (+12 to -48 dB, bottom = silent), HP / LP filters, EN (off = that engine is switched off, no CPU),"},
            {"", "SOLO (hear only the soloed strips), MUTE. Strips 1-4 carry the delays, 5-8 the reverbs."},
            {"INPUT / OUTPUT", "-24 to +24 dB with peak meters. WET / DRY 0 % = your signal untouched (bit for bit)."},
            {"LOCK MIX", "Closed padlock: presets and A/B keep your WET / DRY setting."},
            {"MASTER BYPASS", "Lit = processing. Dark = the untouched input."},
            {"PRESETS", "Arrows step through factory presets, then yours. SAVE stores a new User preset. A/B compares two settings."},
            {"", "UNDO / REDO up to 64 steps. Knobs: drag, double-click = default, Shift = fine, mouse wheel."},
        };
        ctx->setFont(hem::ui::font(14.0));
        ctx->setFontColor(hem::ui::kCyan);
        ctx->drawString("HEM DEPTHMATRIX  -  HOW IT WORKS", CRect(r.left + 26.0, r.top + 16.0, r.right - 20.0, r.top + 34.0), kLeftText, true);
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
namespace {
struct KnobKind {
    double cap, dots;
};
KnobKind kindOf(const char* g) {
    const std::string k(g);
    if (k == "time") return {L::kCap_time, L::kDots_time};
    if (k == "dly") return {L::kCap_dly, L::kDots_dly};
    if (k == "ens") return {L::kCap_ens, L::kDots_ens};
    if (k == "rev") return {L::kCap_rev, L::kDots_rev};
    if (k == "mx") return {L::kCap_mx, L::kDots_mx};
    if (k == "st") return {L::kCap_st, L::kDots_st};
    if (k == "io") return {L::kCap_io, L::kDots_io};
    return {L::kCap_wd, L::kDots_wd};
}
} // namespace

DepthMatrixPanel DepthMatrixPanel::build(const PanelData& data, IControlListener* listener, const PanelActions& act) {
    DepthMatrixPanel p;
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("depthmatrix_bg.png"));
    const auto defaults = defaultParams();
    const auto track = [&p](CControl* c, ParamID id) { p.controls.emplace_back(c, id); };
    // a knob whose chrome cap is printed on the plate: live glowing arc in the well + pointer over the cap
    const auto knob = [&](const L::Pt& c, const char* kind, ParamID id, const CColor& col, float arcFrom, const char* tip) {
        const KnobKind k = kindOf(kind);
        const double r = k.dots + 2.0;
        auto* kn = new hem::ui::FilmKnob(CRect(c.x - r, c.y - r, c.x + r, c.y + r), listener, static_cast<int32_t>(id), nullptr, 1,
                                         static_cast<float>(defaults[id]));
        kn->setArcRadius(0.5 * (k.cap + k.dots) + 0.3);
        kn->setArcStyle(col, std::max(1.6, (k.dots - k.cap) * 0.34));
        kn->setArcFrom(arcFrom);
        kn->setPointer(k.cap * 0.3, k.cap + 1.5, std::max(1.6, k.cap * 0.13), col);
        kn->setTooltipText(tip);
        p.root->addView(kn);
        track(kn, id);
        return kn;
    };
    const auto readout = [&](const L::Rect& r, double size, const CColor& col, CHoriTxtAlign a = kCenterText) {
        auto* v = new Readout(rectOf(r), size, col, a);
        p.root->addView(v);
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

    // ---- DELAY EDITOR: tabs, then one knob set per delay
    const L::Rect dTabs[kDelays] = {L::kDelayTab0, L::kDelayTab1, L::kDelayTab2, L::kDelayTab3};
    const char* dTabRes[kDelays] = {"tab_delay0.png", "tab_delay1.png", "tab_delay2.png", "tab_delay3.png"};
    for (int d = 0; d < kDelays; ++d)
        button(dTabs[d], dTabRes[d], kParamDelayTab, SB::Mode::Exact, static_cast<float>(listNorm(d, kDelays)), "Show this delay's settings");
    p.delayTitle = readout(L::kReadDelayTitle, 15.0, kCyanText, kLeftText);
    for (int d = 0; d < kDelays; ++d) {
        DelaySet& s = p.delay[static_cast<std::size_t>(d)];
        s.time1 = knob(L::kCTime1, "time", delayId(d, kDTime1), hem::ui::kCyan, 0.0f, "TIME 1: the left echo, 1 ms to 2 s");
        s.div1 = knob(L::kCTime1, "time", delayId(d, kDDiv1), hem::ui::kCyan, 0.0f, "TIME 1 (SYNC): the left echo as a note value of the song tempo");
        s.time2 = knob(L::kCTime2, "time", delayId(d, kDTime2), hem::ui::kCyan, 0.0f, "TIME 2: the right echo, 1 ms to 2 s");
        s.div2 = knob(L::kCTime2, "time", delayId(d, kDDiv2), hem::ui::kCyan, 0.0f, "TIME 2 (SYNC): the right echo as a note value of the song tempo");
        s.feedback = knob(L::kCFeedback, "dly", delayId(d, kDFeedback), hem::ui::kCyan, 0.0f, "FEEDBACK: how many repeats (tape-toned, never runs away)");
        s.offset = knob(L::kCOffset, "dly", delayId(d, kDOffset), hem::ui::kCyan, 0.5f, "OFFSET: pulls the left and right echoes apart (-50 to +50 ms)");
        s.depth = knob(L::kCModDepth, "dly", delayId(d, kDModDepth), hem::ui::kCyan, 0.0f, "MOD DEPTH: tape wow and flutter amount");
        s.rate = knob(L::kCModRate, "dly", delayId(d, kDModRate), hem::ui::kCyan, 0.0f, "MOD RATE: wow speed, 0.1 to 10 Hz");
        s.sync = button(L::kBtnSync, "btn_sync.png", delayId(d, kDSync), SB::Mode::Toggle, 1.0f, "SYNC: lit = the times follow the song tempo in notes");
        auto* menu = new COptionMenu(rectOf(L::kHotDiv), listener, static_cast<int32_t>(delayId(d, kDDiv1)));
        for (int i = 0; i < kNumDivisions; ++i) menu->addEntry(kDivisionNames[static_cast<std::size_t>(i)]);
        menu->setStyle(CParamDisplay::kNoDrawStyle);
        menu->setTooltipText("TIME 1's note value when SYNC is on (click for the list)");
        p.root->addView(menu);
        track(menu, delayId(d, kDDiv1));
        s.menu = menu;
    }
    const std::array<L::Rect, 6> dReads{L::kReadTime1, L::kReadTime2, L::kReadFeedback, L::kReadOffset, L::kReadModDepth, L::kReadModRate};
    for (std::size_t i = 0; i < dReads.size(); ++i) p.delayRead[i] = readout(dReads[i], 12.5, kCyanText);
    p.divRead = readout(L::kReadDiv, 12.5, kCyanText);
    // TRIGGER ECHO, SLAPBACK, ENSEMBLE panels
    button(L::kBtnTrigOn, "btn_on.png", kParamTrigEnable, SB::Mode::Toggle, 1.0f, "ENABLE: lit = the trigger decides what gets echoed; off = it echoes everything");
    button(L::kBtnTrigAuto, "btn_auto.png", kParamTrigAuto, SB::Mode::Select, 1.0f, "AUTO: only the hits (drums, plucks) get echoed");
    auto* manual = new HoldButton(rectOf(L::kBtnTrigManual), listener, static_cast<int32_t>(kParamTrigManual), bitmap("btn_manual.png"), act.manual);
    manual->setTooltipText("MANUAL: hold it down to throw what you are playing into the echo (dub throw); release to close");
    p.root->addView(manual);
    p.controls.emplace_back(manual, kParamTrigAuto); // lit while MANUAL mode (handled in refresh)
    p.trigLamp = new TriggerLamp(CRect(157.0, 355.5, 163.0, 361.5));
    p.root->addView(p.trigLamp);
    button(L::kBtnVso0, "btn_75ips.png", kParamVso, SB::Mode::Exact, 0.0f, "VSO 7.5 IPS: slow tape, darker and wobblier slap");
    button(L::kBtnVso1, "btn_15ips.png", kParamVso, SB::Mode::Exact, 0.5f, "VSO 15 IPS: the classic slapback tone");
    button(L::kBtnVso2, "btn_30ips.png", kParamVso, SB::Mode::Exact, 1.0f, "VSO 30 IPS: fast tape, bright and steady");
    knob(L::kCEnsWidth, "ens", kParamEnsWidth, hem::ui::kAmber, 0.0f, "ENSEMBLE width: NARROW (mono) to WIDE");
    p.ensRead = readout(L::kReadEnsWidth, 12.0, kCyanText);

    // ---- REVERB EDITOR
    const L::Rect rTabs[kReverbs] = {L::kReverbTab0, L::kReverbTab1, L::kReverbTab2, L::kReverbTab3};
    const char* rTabRes[kReverbs] = {"tab_reverb0.png", "tab_reverb1.png", "tab_reverb2.png", "tab_reverb3.png"};
    for (int r = 0; r < kReverbs; ++r)
        button(rTabs[r], rTabRes[r], kParamReverbTab, SB::Mode::Exact, static_cast<float>(listNorm(r, kReverbs)), "Show this reverb's settings");
    const L::Pt rC[kReverbStride] = {L::kCPredelay, L::kCRt, L::kCRtLow, L::kCRtHigh, L::kCSize};
    const char* rTips[kReverbStride] = {"PREDELAY: gap before the reverb starts, 0-500 ms", "RT: decay time (to -60 dB) in the middle band, 0.1-20 s",
                                        "RT LOW: decay time below 250 Hz", "RT HIGH: decay time above 4 kHz", "SIZE: room size, 50-200 %"};
    for (int r = 0; r < kReverbs; ++r)
        for (int k = 0; k < kReverbStride; ++k)
            p.reverb[static_cast<std::size_t>(r)][static_cast<std::size_t>(k)] =
                knob(rC[k], "rev", reverbId(r, static_cast<ReverbParam>(k)), k == kRRtHigh ? hem::ui::kAmber : hem::ui::kCyan, 0.0f, rTips[k]);
    const L::Rect rReads[kReverbStride] = {L::kReadPredelay, L::kReadRt, L::kReadRtLow, L::kReadRtHigh, L::kReadSize};
    for (int k = 0; k < kReverbStride; ++k) p.reverbRead[static_cast<std::size_t>(k)] = readout(rReads[k], 12.5, kCyanText);

    // ---- ROUTING MATRIX
    const L::Pt mC[kDelays][kSends] = {{L::kCMx00, L::kCMx01, L::kCMx02, L::kCMx03, L::kCMx04},
                                       {L::kCMx10, L::kCMx11, L::kCMx12, L::kCMx13, L::kCMx14},
                                       {L::kCMx20, L::kCMx21, L::kCMx22, L::kCMx23, L::kCMx24},
                                       {L::kCMx30, L::kCMx31, L::kCMx32, L::kCMx33, L::kCMx34}};
    const L::Rect mR[kDelays][kSends] = {{L::kReadMx00, L::kReadMx01, L::kReadMx02, L::kReadMx03, L::kReadMx04},
                                         {L::kReadMx10, L::kReadMx11, L::kReadMx12, L::kReadMx13, L::kReadMx14},
                                         {L::kReadMx20, L::kReadMx21, L::kReadMx22, L::kReadMx23, L::kReadMx24},
                                         {L::kReadMx30, L::kReadMx31, L::kReadMx32, L::kReadMx33, L::kReadMx34}};
    const CColor colCols[kSends] = {hem::ui::kCyan, hem::ui::kAmber, kHallOrange, kHugeBlue, hem::ui::kCyan};
    for (int d = 0; d < kDelays; ++d)
        for (int c = 0; c < kSends; ++c) {
            knob(mC[d][c], "mx", matrixId(d, c), colCols[c], 0.0f, "Send level from this delay (row) to this reverb / the OUTPUT (column). Fully left = OFF.");
            p.matrixRead[static_cast<std::size_t>(d)][static_cast<std::size_t>(c)] = readout(mR[d][c], 11.5, c == 1 ? kAmberText : kCyanText);
        }

    // ---- MIXER STRIPS
    auto cap = bitmap("fader_cap.png");
    const L::Rect faders[kStrips] = {L::kFader0, L::kFader1, L::kFader2, L::kFader3, L::kFader4, L::kFader5, L::kFader6, L::kFader7};
    const L::Pt hpC[kStrips] = {L::kCHp0, L::kCHp1, L::kCHp2, L::kCHp3, L::kCHp4, L::kCHp5, L::kCHp6, L::kCHp7};
    const L::Pt lpC[kStrips] = {L::kCLp0, L::kCLp1, L::kCLp2, L::kCLp3, L::kCLp4, L::kCLp5, L::kCLp6, L::kCLp7};
    const L::Rect hpR[kStrips] = {L::kReadHp0, L::kReadHp1, L::kReadHp2, L::kReadHp3, L::kReadHp4, L::kReadHp5, L::kReadHp6, L::kReadHp7};
    const L::Rect lpR[kStrips] = {L::kReadLp0, L::kReadLp1, L::kReadLp2, L::kReadLp3, L::kReadLp4, L::kReadLp5, L::kReadLp6, L::kReadLp7};
    const L::Rect enB[kStrips] = {L::kBtnEn0, L::kBtnEn1, L::kBtnEn2, L::kBtnEn3, L::kBtnEn4, L::kBtnEn5, L::kBtnEn6, L::kBtnEn7};
    const L::Rect soB[kStrips] = {L::kBtnSolo0, L::kBtnSolo1, L::kBtnSolo2, L::kBtnSolo3, L::kBtnSolo4, L::kBtnSolo5, L::kBtnSolo6, L::kBtnSolo7};
    const L::Rect muB[kStrips] = {L::kBtnMute0, L::kBtnMute1, L::kBtnMute2, L::kBtnMute3, L::kBtnMute4, L::kBtnMute5, L::kBtnMute6, L::kBtnMute7};
    // fader law: normalized = position; +12 at kFaderYTop (1.0), -48 at kFaderYMark48 (kFaderMarkBottom)
    const double span = (L::kFaderYMark48 - L::kFaderYTop) / (1.0 - kFaderMarkBottom);
    for (int s = 0; s < kStrips; ++s) {
        auto* f = new hem::ui::VFader(rectOf(faders[s]), listener, static_cast<int32_t>(stripId(s, kSFader)), cap,
                                      static_cast<float>(defaults[stripId(s, kSFader)]), hem::ui::kCyan);
        f->setScale(L::kFaderYTop, L::kFaderYTop + 0.5 * span, L::kFaderYTop + span);
        f->setSlot(L::kSlotX[s], L::kSlotBottom, 7.0);
        f->setCapOffsetY(1.5);
        f->setTooltipText("Strip level: +12 to -48 dB, bottom = silent. Double-click = 0 dB, Shift = fine.");
        p.root->addView(f);
        track(f, stripId(s, kSFader));
        knob(hpC[s], "st", stripId(s, kSHp), hem::ui::kCyan, 0.0f, "HP: high-pass filter on this strip, 20 Hz - 1 kHz");
        knob(lpC[s], "st", stripId(s, kSLp), hem::ui::kCyan, 0.0f, "LP: low-pass filter on this strip, 1 - 20 kHz");
        p.hpRead[static_cast<std::size_t>(s)] = readout(hpR[s], 12.0, kCyanText);
        p.lpRead[static_cast<std::size_t>(s)] = readout(lpR[s], 12.0, kCyanText);
        button(enB[s], "btn_en.png", stripId(s, kSEn), SB::Mode::Toggle, 1.0f, "EN: lit = this engine runs; off = switched off (no sound, no CPU)");
        button(soB[s], "btn_solo.png", stripId(s, kSSolo), SB::Mode::Toggle, 1.0f, "SOLO: hear only the soloed strips");
        button(muB[s], "btn_mute.png", stripId(s, kSMute), SB::Mode::Toggle, 1.0f, "MUTE: silences this strip (and a delay's sends to the reverbs)");
    }

    // ---- INPUT / OUTPUT / WET / LOCK / MASTER
    knob(L::kCInput, "io", kParamInput, hem::ui::kCyan, 0.5f, "INPUT: -24 to +24 dB into the delays");
    knob(L::kCOutput, "io", kParamOutput, hem::ui::kCyan, 0.5f, "OUTPUT: -24 to +24 dB after everything");
    knob(L::kCWet, "wd", kParamWet, hem::ui::kCyan, 0.0f, "WET / DRY: 0 % = your signal untouched, 100 % = only the effects");
    p.ioRead[0] = readout(L::kReadInput, 12.5, kCyanText);
    p.ioRead[1] = readout(L::kReadOutput, 12.5, kCyanText);
    p.ioRead[2] = readout(L::kReadWet, 12.0, kCyanText);
    button(L::kBtnLock, "btn_lock.png", kParamLockMix, SB::Mode::Toggle, 1.0f, "LOCK MIX: closed = presets and A/B keep your WET / DRY");
    button(L::kBtnMaster, "btn_master.png", kParamBypass, SB::Mode::Toggle, 1.0f, "MASTER BYPASS: lit = processing, dark = bypassed (the untouched input)", true);
    p.meters[0] = new LedMeter(rectOf(L::kMeter00), L::kMeterMarkY0);
    p.meters[1] = new LedMeter(rectOf(L::kMeter01), L::kMeterMarkY0);
    p.meters[2] = new LedMeter(rectOf(L::kMeter10), L::kMeterMarkY1);
    p.meters[3] = new LedMeter(rectOf(L::kMeter11), L::kMeterMarkY1);
    for (auto* m : p.meters) p.root->addView(m);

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
    p.help = new HelpOverlay(CRect(20, 70, L::kEditorW - 20, 580));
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

void DepthMatrixPanel::showHelp(bool on) {
    if (help) help->setVisible(on);
}

void DepthMatrixPanel::flash(const std::string& text) {
    flashText = text;
    flashUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1400);
}

void DepthMatrixPanel::refresh(const PanelData& data, double dt) {
    for (auto& [c, id] : controls) {
        if (auto* hold = dynamic_cast<HoldButton*>(c)) {
            hold->setLit(data.param(kParamTrigAuto) < 0.5);
            continue;
        }
        if (!c || c->isEditing()) continue;
        if (auto* menu = dynamic_cast<COptionMenu*>(c)) {
            const auto idx = static_cast<float>(listIndex(data.param(id), kNumDivisions));
            if (std::abs(menu->getValue() - idx) > 0.01f) menu->setValue(idx);
            continue;
        }
        const auto v = static_cast<float>(data.param(id));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    // tabs: show the selected delay's and reverb's knob sets
    const int dTab = listIndex(data.param(kParamDelayTab), kDelays), rTab = listIndex(data.param(kParamReverbTab), kReverbs);
    const auto show = [](CView* v, bool visible, bool enabled = true) {
        if (!v) return;
        if (v->isVisible() != visible) {
            v->setVisible(visible);
            if (v->getParentView()) v->getParentView()->invalidRect(v->getViewSize());
        }
        const float alpha = enabled ? 1.0f : 0.28f;
        if (v->getAlphaValue() != alpha) {
            v->setAlphaValue(alpha);
            v->invalid();
        }
        v->setMouseEnabled(enabled);
    };
    for (int d = 0; d < kDelays; ++d) {
        const DelaySet& s = delay[static_cast<std::size_t>(d)];
        const bool on = d == dTab;
        const bool sync = data.param(delayId(d, kDSync)) > 0.5 && d != kEnsemble;
        const bool stereo = d == kDualEcho || d == kTriggerEcho; // SLAPBACK and ENSEMBLE use TIME 1 only
        show(s.time1, on && !sync);
        show(s.div1, on && sync);
        show(s.time2, on && !sync, stereo);
        show(s.div2, on && sync, stereo);
        show(s.feedback, on);
        show(s.offset, on, d != kEnsemble); // SLAPBACK: OFFSET spreads the slap left / right
        show(s.depth, on);
        show(s.rate, on);
        show(s.sync, on, d != kEnsemble);
        show(s.menu, on && sync);
    }
    for (int r = 0; r < kReverbs; ++r)
        for (auto* k : reverb[static_cast<std::size_t>(r)]) show(k, r == rTab);
    // readouts
    const bool sync = data.param(delayId(dTab, kDSync)) > 0.5 && dTab != kEnsemble;
    const bool stereo = dTab == kDualEcho || dTab == kTriggerEcho;
    delayTitle->set(kDelayTitles[dTab]);
    delayRead[0]->set(readoutText(delayId(dTab, sync ? kDDiv1 : kDTime1), data.param(delayId(dTab, sync ? kDDiv1 : kDTime1))));
    delayRead[1]->set(stereo ? readoutText(delayId(dTab, sync ? kDDiv2 : kDTime2), data.param(delayId(dTab, sync ? kDDiv2 : kDTime2))) : "--", !stereo);
    delayRead[2]->set(readoutText(delayId(dTab, kDFeedback), data.param(delayId(dTab, kDFeedback))));
    delayRead[3]->set(dTab != kEnsemble ? readoutText(delayId(dTab, kDOffset), data.param(delayId(dTab, kDOffset))) : "--", dTab == kEnsemble);
    delayRead[4]->set(readoutText(delayId(dTab, kDModDepth), data.param(delayId(dTab, kDModDepth))));
    delayRead[5]->set(readoutText(delayId(dTab, kDModRate), data.param(delayId(dTab, kDModRate))));
    divRead->set(dTab == kEnsemble ? "--" : readoutText(delayId(dTab, kDDiv1), data.param(delayId(dTab, kDDiv1))), !sync);
    for (int k = 0; k < kReverbStride; ++k)
        reverbRead[static_cast<std::size_t>(k)]->set(readoutText(reverbId(rTab, static_cast<ReverbParam>(k)), data.param(reverbId(rTab, static_cast<ReverbParam>(k)))));
    ensRead->set(readoutText(kParamEnsWidth, data.param(kParamEnsWidth)));
    for (int d = 0; d < kDelays; ++d)
        for (int c = 0; c < kSends; ++c) {
            const double v = data.param(matrixId(d, c));
            matrixRead[static_cast<std::size_t>(d)][static_cast<std::size_t>(c)]->set(readoutText(matrixId(d, c), v), v <= 0.0005);
        }
    for (int s = 0; s < kStrips; ++s) {
        const bool en = data.param(stripId(s, kSEn)) > 0.5;
        hpRead[static_cast<std::size_t>(s)]->set(readoutText(stripId(s, kSHp), data.param(stripId(s, kSHp))), !en);
        lpRead[static_cast<std::size_t>(s)]->set(readoutText(stripId(s, kSLp), data.param(stripId(s, kSLp))), !en);
    }
    ioRead[0]->set(readoutText(kParamInput, data.param(kParamInput)));
    ioRead[1]->set(readoutText(kParamOutput, data.param(kParamOutput)));
    ioRead[2]->set(readoutText(kParamWet, data.param(kParamWet)));
    // meters: fast rise, 20 dB per second fall
    const ParamID mIds[4] = {kOutInPeakL, kOutInPeakR, kOutOutPeakL, kOutOutPeakR};
    for (int i = 0; i < 4; ++i) {
        const double target = meterDb(data.param(mIds[i]));
        double& m = meterLevel[static_cast<std::size_t>(i)];
        if (dt <= 0.0 || target >= m) m = target;
        else m = std::max(target, m - 20.0 * dt);
        meters[static_cast<std::size_t>(i)]->set(m);
    }
    trigLamp->set(data.param(kOutTrigger) > 0.5);
    preset->set(std::chrono::steady_clock::now() < flashUntil ? flashText : data.presetLabel());
    abLabel->set(data.abSlot());
}

// ================================================================================================ editor
DepthMatrixEditor::DepthMatrixEditor(DepthMatrixController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API DepthMatrixEditor::open(void* parent, const PlatformType& platformType) {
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
    a.manual = [this](bool down) {
        if (down) {
            if (ctl_->getParamNormalized(kParamTrigAuto) > 0.5) ctl_->edit(kParamTrigAuto, 0.0);
            ctl_->beginEdit(kParamTrigManual);
            ctl_->setParamNormalized(kParamTrigManual, 1.0);
            ctl_->performEdit(kParamTrigManual, 1.0);
        } else {
            ctl_->setParamNormalized(kParamTrigManual, 0.0);
            ctl_->performEdit(kParamTrigManual, 0.0);
            ctl_->endEdit(kParamTrigManual);
        }
    };
    panel_ = DepthMatrixPanel::build(*this, this, a);
    frame->addView(panel_.root);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33);
    return true;
}

void PLUGIN_API DepthMatrixEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = DepthMatrixPanel{};
}

void DepthMatrixEditor::onTimer() {
    if (!panel_.root) return;
    const auto now = std::chrono::steady_clock::now();
    const double dt = lastTick_.time_since_epoch().count() == 0 ? 0.033 : std::chrono::duration<double>(now - lastTick_).count();
    lastTick_ = now;
    panel_.refresh(*this, std::clamp(dt, 0.001, 0.2));
}

void DepthMatrixEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id >= static_cast<ParamID>(kNumParams) || id == kParamTrigManual) return; // MANUAL is driven by its hold action
    const double v = control->getValueNormalized();
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void DepthMatrixEditor::controlBeginEdit(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id == kParamTrigManual) return;
    if (id < static_cast<ParamID>(kSnapshotParams)) ctl_->recordUndo();
    ctl_->beginEdit(id);
}

void DepthMatrixEditor::controlEndEdit(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    if (id == kParamTrigManual) return;
    ctl_->endEdit(id);
}

double DepthMatrixEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }

std::string DepthMatrixEditor::presetLabel() const {
    const int i = ctl_->currentPreset();
    return ctl_->presetName(i) + (ctl_->presetModified() ? " *" : "");
}

int DepthMatrixEditor::abSlot() const { return ctl_->activeSlot(); }

} // namespace hem::dmatrix
