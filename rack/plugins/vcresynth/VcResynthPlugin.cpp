// HEM VoiceCircuit Vocal Resynthesis Engine - plugin definition: ids, faceplate (Plate Vault "HEM VOICECIRCUIT"),
// help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "VcResynthEngine.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::vcrs {
namespace {

const char* kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

void knob(UiBuilder& b, int p, double cx, double cy, double d, const char* lab, CColor c, bool bip = false, const char* lo = "", const char* hi = "") {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    b.knob(p, cx, cy, d, lab, k, true, lo, hi);
}
// a small knob with its value right under it (FX rows)
void small(UiBuilder& b, int p, double cx, double cy, const char* lab, CColor c, bool bip = false) {
    KnobStyle k;
    k.arc = c;
    k.bipolar = bip;
    b.label(CRect(cx - 42, cy - 36, cx + 42, cy - 18), lab, 11.5, col::label);
    b.knob(p, cx, cy, 28, "", k, false);
    b.valueBox(p, CRect(cx - 38, cy + 17, cx + 38, cy + 35), 10.5);
}

// OSCILLATOR X / Y pad: drag the dot (X = wave, Y = noise)
class XyPad : public RackView {
public:
    XyPad(const CRect& r, UiContext& c, int px, int py, CColor colr) : RackView(r, c), px_(px), py_(py), col_(colr) {}
    CRect pad() const { CRect r = getViewSize(); r.inset(8, 8); return r; }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect r = getViewSize();
        recess(c, r, 8.0);
        const CRect p = pad();
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        for (int q = 1; q < 4; ++q) {
            const double x = p.left + p.getWidth() * q / 4.0, y = p.top + p.getHeight() * q / 4.0;
            c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
            c->drawLine(CPoint(p.left, y), CPoint(p.right, y));
        }
        plainText(c, CRect(p.left + 2, p.bottom - 16, p.left + 60, p.bottom - 2), "SAW", 9.5, col::dim, kLeftText, false);
        plainText(c, CRect(p.getCenter().x - 30, p.bottom - 16, p.getCenter().x + 30, p.bottom - 2), "SQUARE", 9.5, col::dim, kCenterText, false);
        plainText(c, CRect(p.right - 60, p.bottom - 16, p.right - 2, p.bottom - 2), "PULSE", 9.5, col::dim, kRightText, false);
        plainText(c, CRect(p.left + 2, p.top + 2, p.left + 80, p.top + 16), "NOISE", 9.5, col::dim, kLeftText, false);
        const double x = p.left + p.getWidth() * ctx_.norm(px_), y = p.bottom - p.getHeight() * ctx_.norm(py_);
        c->setFrameColor(col::alpha(col_, 90));
        c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
        c->drawLine(CPoint(p.left, y), CPoint(p.right, y));
        c->setFillColor(col::alpha(col_, 70));
        c->drawEllipse(CRect(x - 13, y - 13, x + 13, y + 13), kDrawFilled);
        c->setFillColor(col_);
        c->drawEllipse(CRect(x - 6, y - 6, x + 6, y + 6), kDrawFilled);
        setDirty(false);
    }
    bool tick() override {
        const double k = ctx_.norm(px_) * 1000.0 + ctx_.norm(py_);
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    void moveTo(const CPoint& pt) {
        const CRect p = pad();
        ctx_.performEdit(px_, std::clamp((pt.x - p.left) / p.getWidth(), 0.0, 1.0));
        ctx_.performEdit(py_, std::clamp((p.bottom - pt.y) / p.getHeight(), 0.0, 1.0));
        invalid();
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        ctx_.recordUndo();
        ctx_.beginEdit(px_);
        ctx_.beginEdit(py_);
        drag_ = true;
        moveTo(e.mousePosition);
        e.consumed = true;
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!drag_) return;
        moveTo(e.mousePosition);
        e.consumed = true;
    }
    void finish() {
        if (!drag_) return;
        drag_ = false;
        ctx_.endEdit(px_);
        ctx_.endEdit(py_);
    }
    void onMouseUpEvent(MouseUpEvent& e) override { finish(); e.consumed = true; }
    void onMouseCancelEvent(MouseCancelEvent& e) override { finish(); e.consumed = true; }
private:
    int px_, py_;
    CColor col_;
    double key_ = -1.0;
    bool drag_ = false;
};

// 4-octave keyboard (C2..B5): sounding notes light cyan, the scale's notes are tinted, click = play (MIDI mode)
class Keyboard : public RackView {
public:
    static constexpr int kLo = 36, kN = 48;
    Keyboard(const CRect& r, UiContext& c) : RackView(r, c) {}
    static bool black(int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    int whiteIndex(int n) const { int w = 0; for (int k = kLo; k < n; ++k) w += black(k) ? 0 : 1; return w; }
    CRect keyRect(int n) const {
        const CRect r = getViewSize();
        const double ww = r.getWidth() / 28.0;
        const int wi = whiteIndex(n);
        if (!black(n)) return CRect(r.left + wi * ww, r.top, r.left + (wi + 1) * ww - 1, r.bottom);
        return CRect(r.left + wi * ww - ww * 0.32, r.top, r.left + wi * ww + ww * 0.32, r.top + r.getHeight() * 0.6);
    }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        for (int pass = 0; pass < 2; ++pass)
            for (int n = kLo; n < kLo + kN; ++n) {
                if (black(n) != (pass == 1)) continue;
                const CRect k = keyRect(n);
                const bool on = ctx_.tele(kTKeys + n) > 0.5f;
                const bool allowed = ctx_.tele(kTMap + n % 12) > 0.5f;
                CColor f = black(n) ? CColor(18, 20, 24, 255) : CColor(196, 202, 210, 255);
                if (allowed && !on) f = black(n) ? CColor(20, 60, 70, 255) : CColor(170, 222, 230, 255);
                if (on) f = black(n) ? col::cyan : CColor(0, 210, 230, 255);
                c->setFillColor(f);
                c->drawRect(k, kDrawFilled);
                c->setFrameColor(CColor(11, 13, 16, 255));
                c->setLineWidth(1.0);
                c->drawRect(k, kDrawStroked);
                if (!black(n) && n % 12 == 0) {
                    char s[8];
                    std::snprintf(s, sizeof s, "C%d", n / 12 - 1);
                    plainText(c, CRect(k.left, k.bottom - 16, k.right, k.bottom - 2), s, 9.5, CColor(40, 44, 52, 255), kCenterText, false);
                }
            }
        setDirty(false);
    }
    bool tick() override {
        double k = 0.0;
        for (int n = kLo; n < kLo + kN; ++n) k += ctx_.tele(kTKeys + n) * (n + 1);
        for (int p = 0; p < 12; ++p) k += ctx_.tele(kTMap + p) * (p + 1) * 1000.0;
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    int noteAt(const CPoint& pt) const {
        for (int n = kLo; n < kLo + kN; ++n)
            if (black(n) && keyRect(n).pointInside(pt)) return n;
        for (int n = kLo; n < kLo + kN; ++n)
            if (!black(n) && keyRect(n).pointInside(pt)) return n;
        return -1;
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        down_ = noteAt(e.mousePosition);
        if (down_ >= 0) ctx_.action(1000 + down_);
        e.consumed = true;
    }
    void release() { if (down_ >= 0) ctx_.action(2000 + down_); down_ = -1; }
    void onMouseUpEvent(MouseUpEvent& e) override { release(); e.consumed = true; }
    void onMouseCancelEvent(MouseCancelEvent& e) override { release(); e.consumed = true; }
private:
    double key_ = -1.0;
    int down_ = -1;
};

void engineUi(UiBuilder& b, int e, double x0, double x1, double top, double bot) {
    const CColor c = e == 0 ? col::cyan : col::amber;
    b.panel(CRect(x0, top, x1, bot), e == 0 ? "ENGINE A" : "ENGINE B", c, 15.0);
    b.toggle(eng(e, kEnable), CRect(x1 - 104, top + 6, x1 - 14, top + 30), "ENABLE", 11.5, c);
    b.label(CRect(x0 + 16, top + 34, x0 + 196, top + 50), "OSCILLATOR", 11.0, col::label, kLeftText);
    b.add(new XyPad(CRect(x0 + 16, top + 52, x0 + 196, top + 222), b.ctx, eng(e, kOscX), eng(e, kOscY), c));
    b.label(CRect(x0 + 16, top + 234, x0 + 196, top + 252), "UNISON", 11.0, col::label, kLeftText);
    b.stepper(eng(e, kUnison), CRect(x0 + 16, top + 254, x0 + 196, top + 286), 13.0);
    const double gx = x0 + 262, dx = (x1 - 50 - gx) / 3.0;
    const int row1[4] = {kCharacter, kHarm, kCoarse, kFine}, row2[4] = {kSpread, kFilter, kReso, kEngGain};
    const char* n1[4] = {"CHARACTER", "HARMONICS", "COARSE", "FINE"};
    const char* n2[4] = {"SPREAD", "FILTER", "RESO", "GAIN"};
    const char* lo1[4] = {"0", "0", "-24", "-100"};
    const char* hi1[4] = {"100", "100", "+24", "+100"};
    const char* lo2[4] = {"0", "100", "0", "-24"};
    const char* hi2[4] = {"100", "20k", "100", "+12"};
    for (int k = 0; k < 4; ++k) {
        knob(b, eng(e, row1[k]), gx + k * dx, top + 96, 42, n1[k], c, k >= 2, lo1[k], hi1[k]);
        knob(b, eng(e, row2[k]), gx + k * dx, top + 222, 42, n2[k], c, false, lo2[k], hi2[k]);
    }
}

void buildUi(UiBuilder& b) {
    b.height(1600);
    const double Y1 = b.y1();
    b.title("VOICECIRCUIT", "VOCAL RESYNTHESIS ENGINE", "VOCODER  -  2 SYNTH ENGINES  -  AUTO / MIDI NOTES  -  ARP  -  FX RACK");
    b.toolBar(CRect(262, 246, 1300, 286));
    b.toggle(kBypass, CRect(1318, 248, 1430, 284), "BYPASS", 13.0, col::amber);
    b.readout(CRect(1440, 248, 1558, 284), [](UiContext& u) {
        char s[32];
        std::snprintf(s, sizeof s, "PEAK %.1f", std::max(-99.0, static_cast<double>(u.tele(kTPeakHold))));
        return std::string(s);
    }, 12.0, col::cyan);

    // ================= row 1: VOICE SOURCE | CARRIER SOURCE | NOTE SOURCE | ARPEGGIATOR | ROUTING
    const double r1T = 298, r1B = 512, kc = r1T + 140;
    b.panel(CRect(120, r1T, 392, r1B), "VOICE SOURCE", col::cyan, 14.0);
    b.selector(kVoiceSrc, CRect(136, r1T + 36, 376, r1T + 62), 2, 6.0, 11.5, col::cyan);
    knob(b, kVoiceGate, 196, kc, 44, "GATE", col::cyan, false, "OFF", "0");
    knob(b, kVoiceGain, 316, kc, 44, "GAIN", col::cyan, true, "-24", "+24");

    b.panel(CRect(404, r1T, 676, r1B), "CARRIER SOURCE", col::amber, 14.0);
    b.selector(kCarrierSrc, CRect(420, r1T + 36, 660, r1T + 62), 2, 6.0, 11.5, col::amber);
    knob(b, kCarrierDrive, 480, kc, 44, "DRIVE", col::amber, false, "0", "100");
    knob(b, kCarrierGain, 600, kc, 44, "GAIN", col::amber, true, "-24", "+24");

    b.panel(CRect(688, r1T, 988, r1B), "NOTE SOURCE", col::cyan, 14.0);
    b.selector(kNoteSrc, CRect(704, r1T + 36, 972, r1T + 62), 2, 6.0, 11.5, col::cyan);
    b.label(CRect(704, r1T + 74, 840, r1T + 92), "MIN NOTE", 11.0, col::label, kLeftText);
    b.stepper(kMinNote, CRect(704, r1T + 94, 840, r1T + 126), 13.0);
    b.live(CRect(704, r1T + 136, 840, r1B - 12), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 6.0);
        const bool autoOn = std::lround(u.plain(kNoteSrc)) == kAutoNotes;
        char s[32];
        if (autoOn) {
            const double n = u.tele(kTNote);
            const int ni = static_cast<int>(std::lround(n));
            std::snprintf(s, sizeof s, "%s%d", kNoteNames[((ni % 12) + 12) % 12], ni / 12 - 1);
            plainText(c, CRect(r.left, r.top + 4, r.right, r.top + 34), s, 20.0, u.tele(kTVoiced) > 0.5f ? col::cyan : col::dim, kCenterText, true);
            std::snprintf(s, sizeof s, "%.0f Hz", static_cast<double>(u.tele(kTHz)));
            plainText(c, CRect(r.left, r.top + 36, r.right, r.top + 52), s, 10.5, col::label, kCenterText, false);
        } else {
            plainText(c, CRect(r.left, r.top + 10, r.right, r.top + 40), "MIDI IN", 15.0, col::cyan, kCenterText, false);
        }
    }, [](UiContext& u) { return u.tele(kTNote) * 3.0 + u.tele(kTVoiced) * 7.0 + u.plain(kNoteSrc) * 11.0 + std::round(u.tele(kTHz)); });
    knob(b, kTolerance, 914, kc, 44, "TOLERANCE", col::cyan, false, "0", "100");

    b.panel(CRect(1000, r1T, 1290, r1B), "ARPEGGIATOR", col::amber, 14.0);
    b.toggle(kArpOn, CRect(1016, r1T + 36, 1100, r1T + 62), "ON", 12.0, col::amber);
    b.toggle(kArpSync, CRect(1110, r1T + 36, 1194, r1T + 62), "SYNC", 12.0, col::amber);
    b.label(CRect(1016, r1T + 74, 1140, r1T + 92), "RANGE", 11.0, col::label, kLeftText);
    b.stepper(kArpRange, CRect(1016, r1T + 94, 1144, r1T + 126), 12.0);
    b.label(CRect(1152, r1T + 74, 1276, r1T + 92), "DIRECTION", 11.0, col::label, kLeftText);
    b.stepper(kArpDir, CRect(1152, r1T + 94, 1276, r1T + 126), 12.0);
    {
        KnobStyle k;
        k.arc = col::amber;
        b.knob(kArpRate, 1060, r1T + 168, 40, "RATE", k, false);
    }
    b.readout(CRect(1110, r1T + 150, 1276, r1T + 186), [](UiContext& u) {
        char s[40];
        if (u.plain(kArpSync) > 0.5) std::snprintf(s, sizeof s, "SYNC %s", divisionName(static_cast<int>(u.tele(kTArpDiv))));
        else std::snprintf(s, sizeof s, "%.2f Hz", u.plain(kArpRate));
        return std::string(s);
    }, 12.5, col::amber);

    b.panel(CRect(1302, r1T, 1558, r1B), "ROUTING", col::cyan, 14.0);
    b.toggle(kAToMix, CRect(1318, r1T + 36, 1428, r1T + 62), "A > MIX", 11.5, col::cyan);
    b.toggle(kBToMix, CRect(1436, r1T + 36, 1546, r1T + 62), "B > MIX", 11.5, col::amber);
    b.selector(kRouting, CRect(1318, r1T + 70, 1546, r1T + 96), 2, 6.0, 11.0, col::cyan);
    b.label(CRect(1318, r1T + 106, 1546, r1T + 122), "VOICE SETTINGS", 11.0, col::label, kLeftText);
    b.stepper(kBands, CRect(1318, r1T + 124, 1546, r1T + 156), 12.0);
    b.toggle(kMidiOut, CRect(1318, r1T + 166, 1546, r1T + 194), "MIDI OUT", 11.5, col::cyan);

    // ================= row 2: KEY / SCALE / keyboard / MAPPING EDITOR
    const double r2T = 524, r2B = 666;
    b.panel(CRect(120, r2T, 1558, r2B), "KEY & SCALE", col::amber, 14.0);
    b.label(CRect(136, r2T + 32, 256, r2T + 48), "ROOT", 11.0, col::label, kLeftText);
    b.stepper(kRoot, CRect(136, r2T + 50, 256, r2T + 82), 13.0);
    b.label(CRect(270, r2T + 32, 440, r2T + 48), "SCALE", 11.0, col::label, kLeftText);
    b.stepper(kScale, CRect(270, r2T + 50, 440, r2T + 82), 12.0);
    b.toggle(kLock, CRect(136, r2T + 94, 256, r2T + 124), "LOCK", 12.0, col::amber);
    {
        auto* ed = new Button(CRect(270, r2T + 94, 440, r2T + 124), b.ctx, Button::Mode::Local, -1, 0, "MAPPING EDITOR", 11.0, col::cyan);
        UiContext* c = &b.ctx;
        ed->onPress = [c] {
            // copy the scale's notes into the 12 mapping buttons and switch to CUSTOM, ready to edit
            c->recordUndo();
            for (int k = 0; k < 12; ++k) c->setPlain(kMap0 + k, c->tele(kTMap + k) > 0.5f ? 1.0 : 0.0);
            c->setPlain(kScale, kCustom);
        };
        ed->litWhen = [c] { return std::lround(c->plain(kScale)) == kCustom; };
        b.add(ed);
    }
    b.add(new Keyboard(CRect(456, r2T + 34, 1120, r2B - 12), b.ctx));
    b.label(CRect(1136, r2T + 30, 1546, r2T + 46), "MAPPING (CUSTOM SCALE)", 11.0, col::label, kLeftText);
    for (int k = 0; k < 12; ++k) {
        const double x = 1136 + (k % 6) * 69.0, y = r2T + 50 + (k / 6) * 42.0;
        b.toggle(kMap0 + k, CRect(x, y, x + 63, y + 34), kNoteNames[k], 12.0, col::cyan);
    }

    // ================= row 3: ENGINE A | FORMANT CONTROL | ENGINE B
    const double r3T = 678, r3B = 1004;
    engineUi(b, 0, 120, 690, r3T, r3B);
    engineUi(b, 1, 988, 1558, r3T, r3B);
    b.panel(CRect(702, r3T, 976, r3B), "FORMANT CONTROL", col::cyan, 14.0);
    b.live(CRect(714, r3T + 34, 964, r3T + 120), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 6.0);
        const int n = std::clamp(static_cast<int>(u.tele(kTBandCount)), 1, 32);
        const double w = (r.getWidth() - 12) / n;
        for (int k = 0; k < n; ++k) {
            const double db = std::clamp(static_cast<double>(u.tele(kTEnv0 + k)), -72.0, 0.0);
            const double h = (r.getHeight() - 12) * (db + 72.0) / 72.0;
            c->setFillColor(k > n * 2 / 3 ? col::amber : col::cyan);
            c->drawRect(CRect(r.left + 6 + k * w + 1, r.bottom - 6 - h, r.left + 6 + (k + 1) * w - 1, r.bottom - 6), kDrawFilled);
        }
    }, [](UiContext& u) {
        double k = 0.0;
        for (int i = 0; i < 32; i += 2) k += u.tele(kTEnv0 + i) * (i + 1);
        return k;
    });
    const int fp[6] = {kFocus, kShift, kSpeed, kDynamics, kPan, kFmtGain};
    const char* fn[6] = {"FOCUS", "SHIFT", "SPEED", "DYNAMICS", "PAN", "GAIN"};
    for (int k = 0; k < 6; ++k) {
        KnobStyle ks;
        ks.arc = col::cyan;
        ks.bipolar = fp[k] == kShift || fp[k] == kPan || fp[k] == kFmtGain;
        const double cx = 748 + (k % 3) * 91.0, cy = r3T + 178 + (k / 3) * 96.0;
        b.knob(fp[k], cx, cy, 34, fn[k], ks, false);
        b.valueBox(fp[k], CRect(cx - 42, cy + 20, cx + 42, cy + 40), 10.5);
    }

    // ================= row 4: MIXER | VOCAL UTILITY | FX RACK
    const double r4T = 1016, r4B = Y1 - 74;
    b.panel(CRect(120, r4T, 600, r4B), "MIXER", col::amber, 14.0);
    const int lv[3] = {kMixVoice, kMixSynth, kMixProc}, tn[3] = {kToneVoice, kToneSynth, kToneProc}, mt[3] = {kTVoicePk, kTSynthPk, kTProcPk};
    const char* sn[3] = {"VOICE", "SYNTH", "PROCESSED"};
    MeterStyle ms;
    ms.dbMin = -48;
    ms.dbMax = 0;
    ms.segments = 20;
    for (int k = 0; k < 3; ++k) {
        const double sx = 136 + k * 124.0;
        b.label(CRect(sx, r4T + 34, sx + 116, r4T + 52), sn[k], 12.0, k == 2 ? col::amber : col::cyan, kLeftText, true);
        b.meter(mt[k], CRect(sx + 4, r4T + 60, sx + 20, r4B - 20), ms);
        KnobStyle ks;
        ks.arc = k == 2 ? col::amber : col::cyan;
        b.knob(lv[k], sx + 70, r4T + 110, 40, "LEVEL", ks, false);
        b.valueBox(lv[k], CRect(sx + 32, r4T + 134, sx + 110, r4T + 154), 10.5);
        ks.bipolar = true;
        b.knob(tn[k], sx + 70, r4T + 232, 40, "TONE", ks, false);
        b.valueBox(tn[k], CRect(sx + 32, r4T + 256, sx + 110, r4T + 276), 10.5);
    }
    b.toggle(kLimiter, CRect(504, r4T + 40, 588, r4T + 68), "LIMITER", 11.0, col::amber);
    MeterStyle lm;
    lm.dbMin = 0.0;
    lm.dbMax = 12.0;
    lm.reduction = true;
    b.meter(kTLimGr, CRect(536, r4T + 80, 552, r4B - 60), lm);
    b.readout(CRect(504, r4B - 52, 588, r4B - 24), [](UiContext& u) {
        char s[24];
        std::snprintf(s, sizeof s, "-%.1f", static_cast<double>(u.tele(kTLimGr)));
        return std::string(s);
    }, 11.0, col::amber);

    b.panel(CRect(612, r4T, 940, r4B), "VOCAL UTILITY", col::cyan, 14.0);
    const int up[6] = {kBreath, kClarity, kCorrection, kHarmonics, kMix, kOutput};
    const char* un[6] = {"BREATH", "CLARITY", "CORRECTION", "HARMONY", "MIX", "OUTPUT"};
    for (int k = 0; k < 6; ++k) knob(b, up[k], 670 + (k % 3) * 106.0, r4T + 108 + (k / 3) * 150.0, 44, un[k], k == 5 ? col::amber : col::cyan, k == 5,
                                     k == 5 ? "-24" : "0", k == 5 ? "+24" : "100");

    b.panel(CRect(952, r4T, 1558, r4B), "FX RACK", col::amber, 14.0);
    struct Row { int sel, on; const char* name; int p[4]; const char* lab[4]; };
    const Row rows[4] = {{kSelChorus, kChOn, "1  CHORUS", {kChRate, kChDepth, kChMix, -1}, {"RATE", "DEPTH", "MIX", ""}},
                         {kSelDelay, kDlOn, "2  DELAY", {kDlFilter, kDlTime, kDlFeedback, kDlMix}, {"FILTER", "TIME", "FEEDBACK", "MIX"}},
                         {kSelReverb, kRvOn, "3  REVERB", {kRvDecay, kRvDamp, kRvMix, -1}, {"DECAY", "DAMP", "MIX", ""}},
                         {kSelDrive, kDrOn, "4  DRIVE", {kDrDrive, kDrTone, kDrMix, -1}, {"DRIVE", "TONE", "MIX", ""}}};
    for (int k = 0; k < 4; ++k) {
        const double rt = r4T + 34 + k * 78.0;
        b.select(kFxSel, rows[k].sel, CRect(966, rt + 18, 1086, rt + 46), rows[k].name, 11.5, col::amber);
        b.toggle(rows[k].on, CRect(1092, rt + 18, 1144, rt + 46), "ON", 11.0, col::cyan);
        for (int j = 0; j < 4; ++j) {
            if (rows[k].p[j] < 0) continue;
            small(b, rows[k].p[j], 1192 + j * 88.0, rt + 36, rows[k].lab[j], col::amber, rows[k].p[j] == kDrTone);
        }
        if (rows[k].on == kDlOn) b.toggle(kDlSync, CRect(1486, rt + 18, 1546, rt + 46), "SYNC", 10.5, col::amber);
    }
    b.readout(CRect(1360, r4T + 34 + 4 * 78.0 - 4, 1546, r4T + 34 + 4 * 78.0 + 22), [](UiContext& u) {
        char s[48];
        if (u.plain(kDlSync) > 0.5) std::snprintf(s, sizeof s, "DELAY %s = %.0f ms", divisionName(static_cast<int>(u.tele(kTDlDiv))), u.tele(kTDlSec) * 1000.0);
        else std::snprintf(s, sizeof s, "DELAY %.0f ms", u.plain(kDlTime));
        return std::string(s);
    }, 10.5, col::label);
    b.label(CRect(966, r4T + 34 + 4 * 78.0 - 4, 1350, r4T + 34 + 4 * 78.0 + 22), "5  EMPTY  (free slot)", 11.0, col::dim, kLeftText);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::vcrs

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM VoiceCircuit Resynth";
        i.category = "Fx";
        const uint32_t p[4] = {0x48454D52, 0x56435253, 0x2C6E91D5, 0x00000001}, c[4] = {0x48454D52, 0x56435253, 0x2C6E91D5, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::vcrs::params();
        i.presets = hem::vcrs::presets();
        i.sidechain = true;
        i.midiIn = true;
        i.midiOut = true;
        i.makeEngine = [] { return std::make_unique<hem::vcrs::VcResynthEngine>(); };
        i.buildUi = &hem::vcrs::buildUi;
        i.help = {
            "VOICECIRCUIT RESYNTHESIS  -  a vocoder: your voice shapes a synth (or any sound) into a singing machine.",
            "Put it on the vocal track. It plays straight away: NOTE SOURCE AUTO follows the pitch you sing.",
            "VOICE SOURCE: MIC = this track is the voice, SIDECHAIN = the voice comes in on the side-chain. GATE, GAIN.",
            "CARRIER: INTERNAL = the two synth engines, EXTERNAL = the other input (e.g. a synth track on the side-chain).",
            "NOTE SOURCE: MIDI = play notes from a MIDI track (or click the keyboard), AUTO = your own sung pitch.",
            "      MIN NOTE = lowest note AUTO plays, TOLERANCE = how far you must slide before it changes note.",
            "KEY & SCALE: ROOT + SCALE = the allowed notes, LOCK = MIDI notes snap to them too, MAPPING EDITOR = pick your own.",
            "ARPEGGIATOR: ON, RANGE (octaves), DIRECTION, RATE (SYNC = note values at your song's tempo).",
            "ENGINE A / B: drag the OSCILLATOR dot (left-right = saw / square / pulse, up = noise for crisp words).",
            "      CHARACTER = grit, HARMONICS = brighter overtones, COARSE / FINE = tuning, UNISON + SPREAD = fat and wide,",
            "      FILTER + RESO = tone, GAIN. ROUTING: PARALLEL (A + B) or SERIES (A through B's filter), A / B > MIX.",
            "FORMANT CONTROL: FOCUS = sharper words, SHIFT = throat size, SPEED = how fast it follows, DYNAMICS, PAN, GAIN.",
            "      VOICE SETTINGS = 16 / 24 / 32 bands (more bands = clearer words).",
            "MIXER: VOICE (your dry voice), SYNTH (the raw synth), PROCESSED (the vocoder): LEVEL + TONE each. LIMITER = safety.",
            "VOCAL UTILITY: BREATH (lets your 's' and air through), CLARITY (brighter words), CORRECTION (AUTO: 100 = locked",
            "      on the scale, 0 = follows every slide), HARMONY (adds the 3rd and 5th), MIX, OUTPUT.",
            "FX RACK: CHORUS, DELAY, REVERB, DRIVE - each with ON and its own knobs. MIDI OUT sends the played notes out.",
            "No delay added. Click this page to close it.",
        };
        using namespace hem::vcrs;
        // every control audible on the test signal: engine B on in parallel, the voice and synth in the mix, every
        // FX slot on, harmony + breath + clarity up, a drive on the carrier, both engines' sounds moved off the plain saw
        i.testSetup = {{engB(kEnable), 1.0}, {kMixVoice, 30.0}, {kMixSynth, 20.0}, {kChOn, 1.0}, {kDlOn, 1.0}, {kRvOn, 1.0}, {kDrOn, 1.0},
                       {kHarmonics, 60.0}, {kBreath, 40.0}, {kClarity, 40.0}, {kCarrierDrive, 30.0}, {kDynamics, 30.0},
                       {engA(kUnison), 2.0}, {engB(kUnison), 2.0}, {engA(kSpread), 40.0}, {engB(kSpread), 40.0},
                       {engA(kOscX), 30.0}, {engB(kOscX), 30.0}, {engA(kCharacter), 30.0}, {engB(kCharacter), 30.0},
                       {engA(kHarm), 30.0}, {engB(kHarm), 30.0}, {engA(kOscY), 20.0}, {engB(kOscY), 20.0},
                       {engA(kFilter), 6000.0}, {engB(kFilter), 6000.0}, {engA(kReso), 30.0}, {engB(kReso), 30.0},
                       {kToneVoice, 30.0}, {kToneSynth, 30.0}, {kToneProc, 30.0}, {kDrTone, 30.0}, {kCorrection, 50.0},
                       {kScale, kMajor}, {kOutput, 12.0}}; // MAJOR so CUSTOM (all 12) differs; +12 dB so the LIMITER works
        // need something the generic test signal does not have, proven by test_vcresynth instead:
        //   the side-chain bus (VOICE SOURCE SIDECHAIN / CARRIER EXTERNAL: "sources and the external carrier"),
        //   gaps between phrases (GATE: "voice gate"), held notes / a sung melody (ARP, MIN NOTE, TOLERANCE, ROOT, LOCK,
        //   the 12 MAPPING buttons: "auto notes", "midi notes and lock", "arpeggiator"), MIDI OUT ("midi out"),
        //   DELAY SYNC (the test host has no tempo change to snap to: "fx rack")
        i.testSkip = {kVoiceSrc, kCarrierSrc, kVoiceGate, kArpOn, kArpRange, kArpDir, kArpRate, kArpSync, kMinNote, kTolerance, kRoot, kLock,
                      kMidiOut, kDlSync};
        for (int k = 0; k < 12; ++k) i.testSkip.push_back(kMap0 + k);
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM VoiceCircuit Resynth", 0x48454D52, 0x56435253, 0x2C6E91D5, 0x00000001, 0x48454D52, 0x56435253, 0x2C6E91D5, 0x00000002, "Fx")
