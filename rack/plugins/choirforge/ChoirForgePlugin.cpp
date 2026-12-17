// HEM ChoirForge - plugin definition: ids, faceplate (Plate Vault "HEM CHOIRFORGE"), help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChoirForgeEngine.h"
#include "RackFactory.h"
#include "RackUi.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::choirforge {
namespace {

CColor voiceCol(int v) { return v % 2 ? col::amber : col::cyan; }

std::vector<double> plains(UiContext& u) {
    std::vector<double> v(u.info().params.size());
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = u.plain(static_cast<int>(i));
    return v;
}

// the voice map: across = PAN (L .. R), up / down = PITCH (+24 .. -24); the lead's level scrolls behind.
// Drag a node to move that voice's pan + pitch, click it to select the voice.
class VoiceMap : public RackView {
public:
    VoiceMap(const CRect& r, UiContext& c) : RackView(r, c) {}
    CRect plot() const { const CRect r = getViewSize(); return CRect(r.left + 70, r.top + 14, r.right - 16, r.bottom - 14); }
    double xOf(double pan) const { const CRect p = plot(); return p.left + (pan + 100.0) / 200.0 * p.getWidth(); }
    double yOf(double st) const { const CRect p = plot(); return p.top + (24.0 - st) / 48.0 * p.getHeight(); }
    void draw(CDrawContext* c) override {
        const CRect r = getViewSize(), p = plot();
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        // lead level history
        c->setFillColor(CColor(0, 240, 255, 40));
        const double bw = p.getWidth() / kHistPoints;
        for (int k = 0; k < kHistPoints; ++k) {
            const double t = std::clamp((ctx_.tele(kTHist + k) + 60.0) / 60.0, 0.0, 1.0) * p.getHeight() * 0.45;
            const double cy = (p.top + p.bottom) / 2;
            c->drawRect(CRect(p.left + k * bw, cy - t, p.left + (k + 1) * bw - 1, cy + t), kDrawFilled);
        }
        c->setLineWidth(1.0);
        for (int st = -24; st <= 24; st += 6) {
            c->setFrameColor(st == 0 ? CColor(0, 200, 230, 90) : CColor(40, 70, 90, 110));
            c->drawLine(CPoint(p.left, yOf(st)), CPoint(p.right, yOf(st)));
            char b[16];
            std::snprintf(b, sizeof b, st > 0 ? "+%d st" : "%d st", st);
            plainText(c, CRect(r.left + 4, yOf(st) - 9, p.left - 6, yOf(st) + 9), b, 11.5, col::label, kRightText, false);
        }
        for (int pan : {-100, -50, 0, 50, 100}) {
            c->setFrameColor(CColor(40, 70, 90, 110));
            c->drawLine(CPoint(xOf(pan), p.top), CPoint(xOf(pan), p.bottom));
        }
        plainText(c, CRect(p.left + 4, p.top + 2, p.left + 40, p.top + 18), "L", 12.0, col::label, kLeftText, false);
        plainText(c, CRect(xOf(0) - 20, p.top + 2, xOf(0) + 20, p.top + 18), "C", 12.0, col::label, kCenterText, false);
        plainText(c, CRect(p.right - 40, p.top + 2, p.right - 4, p.top + 18), "R", 12.0, col::label, kRightText, false);
        const int sel = static_cast<int>(std::lround(ctx_.plain(kVoiceSel)));
        for (int v = 0; v < kVoices; ++v) {
            const double pan = ctx_.plain(vp(v, kPan)), st = ctx_.plain(vp(v, kPitch));
            const CPoint ce(xOf(pan) + (v - 3.5) * 2.0, yOf(st));
            const bool live = ctx_.tele(kTVoiceDb0 + v) > -90.0f;
            const CColor cc = ctx_.plain(vp(v, kOn)) > 0.5 ? voiceCol(v) : CColor(90, 96, 108, 255);
            const double lvl = std::clamp((ctx_.tele(kTVoiceDb0 + v) + 60.0) / 60.0, 0.0, 1.0);
            if (live) {
                c->setFrameColor(col::alpha(cc, 160));
                c->setLineWidth(2.0);
                c->drawLine(CPoint(ce.x, ce.y - 6 - lvl * 60), CPoint(ce.x, ce.y + 6 + lvl * 60));
            }
            const CRect d(ce.x - 12, ce.y - 12, ce.x + 12, ce.y + 12);
            c->setFillColor(col::alpha(cc, v == sel ? 120 : 50));
            c->drawEllipse(CRect(d).extend(6, 6), kDrawFilled);
            c->setFillColor(CColor(14, 18, 24, 255));
            c->drawEllipse(d, kDrawFilled);
            c->setFrameColor(cc);
            c->setLineWidth(2.0);
            c->drawEllipse(d, kDrawStroked);
            plainText(c, d, std::to_string(v + 1), 13.0, cc);
        }
        setDirty(false);
    }
    bool tick() override {
        double k = 0.0;
        for (int v = 0; v < kVoices; ++v)
            k += (ctx_.plain(vp(v, kPan)) * 7.0 + ctx_.plain(vp(v, kPitch)) * 131.0 + ctx_.plain(vp(v, kOn)) + std::round(ctx_.tele(kTVoiceDb0 + v))) *
                 (v + 1);
        k += ctx_.plain(kVoiceSel) * 9999.0;
        for (int i = 0; i < kHistPoints; i += 8) k += std::round(ctx_.tele(kTHist + i)) * (i + 1);
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    int hit(const CPoint& m) const {
        int best = -1;
        double bd = 20.0 * 20.0;
        for (int v = 0; v < kVoices; ++v) {
            const double dx = m.x - (xOf(ctx_.plain(vp(v, kPan))) + (v - 3.5) * 2.0), dy = m.y - yOf(ctx_.plain(vp(v, kPitch)));
            if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = v; }
        }
        return best;
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        drag_ = hit(e.mousePosition);
        if (drag_ < 0) return;
        ctx_.setPlain(kVoiceSel, drag_);
        ctx_.beginEdit(vp(drag_, kPan));
        ctx_.beginEdit(vp(drag_, kPitch));
        e.consumed = true;
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (drag_ < 0) return;
        const CRect p = plot();
        const double pan = std::clamp((e.mousePosition.x - p.left) / p.getWidth() * 200.0 - 100.0, -100.0, 100.0);
        const double st = std::clamp(std::round(24.0 - (e.mousePosition.y - p.top) / p.getHeight() * 48.0), -24.0, 24.0);
        const Param& pp = ctx_.info().params[static_cast<std::size_t>(vp(drag_, kPan))];
        const Param& ps = ctx_.info().params[static_cast<std::size_t>(vp(drag_, kPitch))];
        ctx_.performEdit(vp(drag_, kPan), pp.toNorm(std::round(pan)));
        ctx_.performEdit(vp(drag_, kPitch), ps.toNorm(st));
        invalid();
        e.consumed = true;
    }
    void endDrag() {
        if (drag_ < 0) return;
        ctx_.endEdit(vp(drag_, kPan));
        ctx_.endEdit(vp(drag_, kPitch));
        drag_ = -1;
    }
    void onMouseUpEvent(MouseUpEvent& e) override { endDrag(); e.consumed = true; }
    void onMouseCancelEvent(MouseCancelEvent& e) override { endDrag(); e.consumed = true; }
private:
    double key_ = -1.0;
    int drag_ = -1;
};

// C2 .. C5 keyboard: held keys light cyan, notes of the key's scale are tinted; click = hold a note (MIDI NOTES /
// TO NOTES), click again to let it go
class Keyboard : public RackView {
public:
    static constexpr int kLo = 36, kN = 37;
    Keyboard(const CRect& r, UiContext& c) : RackView(r, c) {}
    static bool black(int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    int whiteIndex(int n) const { int w = 0; for (int k = kLo; k < n; ++k) w += black(k) ? 0 : 1; return w; }
    CRect keyRect(int n) const {
        const CRect r = getViewSize();
        const double ww = r.getWidth() / 22.0;
        const int wi = whiteIndex(n);
        if (!black(n)) return CRect(r.left + wi * ww, r.top, r.left + (wi + 1) * ww - 1, r.bottom);
        return CRect(r.left + wi * ww - ww * 0.32, r.top, r.left + wi * ww + ww * 0.32, r.top + r.getHeight() * 0.6);
    }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const unsigned m = scaleMask(plains(ctx_));
        const int key = static_cast<int>(std::lround(ctx_.plain(kKey)));
        for (int pass = 0; pass < 2; ++pass)
            for (int n = kLo; n < kLo + kN; ++n) {
                if (black(n) != (pass == 1)) continue;
                const CRect k = keyRect(n);
                const bool on = ctx_.tele(kTKeys + n) > 0.5f;
                const bool inScale = m & (1u << (((n - key) % 12 + 12) % 12));
                CColor f = black(n) ? CColor(18, 20, 24, 255) : CColor(196, 202, 210, 255);
                if (inScale && !on) f = black(n) ? CColor(20, 60, 70, 255) : CColor(170, 222, 230, 255);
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
        double k = ctx_.plain(kKey) * 1e6 + ctx_.plain(kScale) * 1e7;
        for (int n = kLo; n < kLo + kN; ++n) k += ctx_.tele(kTKeys + n) * (n + 1);
        for (int i = 0; i < 12; ++i) k += ctx_.plain(kScaleNote0 + i) * (i + 1) * 1000.0;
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
        const int n = noteAt(e.mousePosition);
        if (n >= 0) ctx_.action((ctx_.tele(kTKeys + n) > 0.5f ? 2000 : 1000) + n); // latch: click on, click off
        e.consumed = true;
    }
private:
    double key_ = -1.0;
};

Button* press(UiBuilder& b, const CRect& r, const std::string& text, std::function<void()> fn, double size = 12.0, CColor c = col::cyan) {
    auto* bt = new Button(r, b.ctx, Button::Mode::Local, -1, 0, text, size, c);
    bt->onPress = std::move(fn);
    b.add(bt);
    return bt;
}

void voicePage(UiBuilder& b, int v, double T, double B) {
    const CColor c = voiceCol(v);
    KnobStyle k;
    k.arc = c;
    KnobStyle kb = k;
    kb.bipolar = true;
    const double cy = T + 108, d = 72;
    b.knob(vp(v, kPitch), 300, cy, d, "PITCH", kb, true, "-24", "+24");
    b.knob(vp(v, kFine), 410, cy, d, "FINE", kb, true, "-100", "+100");
    b.knob(vp(v, kFormant), 520, cy, d, "FORMANT", kb, true, "-12", "+12");
    b.knob(vp(v, kDelay), 650, cy, d, "DELAY", k, true, "0", "500 ms");
    b.toggle(vp(v, kDelaySync), CRect(612, B - 40, 688, B - 12), "SYNC", 11.0, col::amber);
    b.knob(vp(v, kFeedback), 760, cy, d, "FEEDBACK", k, true, "0", "90 %");
    b.knob(vp(v, kFilter), 890, cy, d, "FILTER", k, true, "20", "20k");
    b.selector(vp(v, kFilterType), CRect(842, B - 40, 938, B - 12), 3, 3.0, 10.5, c);
    b.knob(vp(v, kPan), 1020, cy, d, "PAN", kb, true, "L", "R");
    b.knob(vp(v, kLevel), 1130, cy, d, "LEVEL", k, true, "-24", "+6");
    b.label(CRect(1200, T + 22, 1330, T + 40), "FIXED NOTE", 12.0, col::label);
    b.stepper(vp(v, kFixed), CRect(1206, T + 90, 1324, T + 124), 13.0);
    b.label(CRect(1200, T + 130, 1330, T + 180), "OFF = follow the\nharmony mapping", 10.5, col::dim);
}

void buildUi(UiBuilder& b) {
    b.height(1580);
    const double Y1 = b.y1();
    b.title("HEM CHOIRFORGE", "EIGHT-VOICE HARMONY ENGINE", "ONE VOICE IN  -  A WHOLE CHOIR OUT");
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= voice map + voice list
    const double T = 298, B = 610;
    b.add(new VoiceMap(CRect(120, T, 1330, B), b.ctx));
    b.panel(CRect(1340, T, 1558, B), "", col::cyan, 12.0);
    b.label(CRect(1420, T + 6, 1470, T + 22), "ON", 11.0, col::label);
    b.label(CRect(1490, T + 6, 1540, T + 22), "SOLO", 11.0, col::label);
    for (int v = 0; v < kVoices; ++v) {
        const double y = T + 26 + v * 35.5;
        b.select(kVoiceSel, v, CRect(1350, y, 1408, y + 30), std::to_string(v + 1), 14.0, voiceCol(v));
        b.toggle(vp(v, kOn), CRect(1420, y + 2, 1470, y + 28), "", 10.0, voiceCol(v));
        b.toggle(vp(v, kSolo), CRect(1490, y + 2, 1540, y + 28), "S", 11.0, col::amber);
    }

    // ================= selected voice
    const double T2 = 620, B2 = 840;
    b.panel(CRect(120, T2, 1340, B2), "", col::cyan, 12.0);
    b.readout(CRect(134, T2 + 16, 244, T2 + 52), [](UiContext& u) { return "VOICE " + std::to_string(std::lround(u.plain(kVoiceSel)) + 1); },
              16.0, col::cyan, true);
    b.stepper(kVoiceSel, CRect(134, T2 + 64, 244, T2 + 98), 13.0);
    b.readout(CRect(134, T2 + 110, 244, B2 - 14), [](UiContext& u) {
        const int v = static_cast<int>(std::lround(u.plain(kVoiceSel)));
        const float n = u.tele(kTVoiceNote0 + v);
        if (n < 0.0f) return std::string("silent");
        static const char* nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const int m = static_cast<int>(std::lround(n));
        return std::string("sings ") + nm[(m % 12 + 12) % 12] + std::to_string(m / 12 - 1);
    }, 12.0, col::amber, false);
    for (int v = 0; v < kVoices; ++v) {
        b.beginPage(kVoiceSel, v);
        voicePage(b, v, T2, B2);
        b.endPage();
    }
    b.panel(CRect(1350, T2, 1558, B2), "LEAD PITCH", col::cyan, 13.0);
    b.readout(CRect(1364, T2 + 50, 1544, T2 + 100), [](UiContext& u) {
        const double hz = u.tele(kTHz);
        if (hz <= 0.0) return std::string("--");
        static const char* nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const int m = static_cast<int>(std::lround(69.0 + 12.0 * std::log2(hz / 440.0)));
        char s[48];
        std::snprintf(s, sizeof s, "%.0f Hz  %s%d", hz, nm[(m % 12 + 12) % 12], m / 12 - 1);
        return std::string(s);
    }, 15.0, col::cyan, true);
    b.label(CRect(1360, T2 + 112, 1548, T2 + 130), "HELD NOTE", 11.0, col::label);
    b.readout(CRect(1390, T2 + 134, 1520, T2 + 170), [](UiContext& u) {
        const int m = static_cast<int>(u.tele(kTHeld));
        if (m < 0) return std::string("--");
        static const char* nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        return std::string(nm[m % 12]) + std::to_string(m / 12 - 1);
    }, 15.0, col::amber, true);

    // ================= tabs
    const double T3 = 850, B3 = 1110;
    b.selector(kTab, CRect(120, T3, 1340, T3 + 34), 4, 8.0, 14.0, col::cyan);
    b.toggle(kBypass, CRect(1350, T3, 1558, T3 + 34), "MASTER BYPASS", 13.0, col::cyan);
    const double P0 = T3 + 42;
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc;
    kcb.bipolar = true;
    // GLOBAL
    b.beginPage(kTab, kTabGlobal);
    b.panel(CRect(120, P0, 1558, B3), "", col::cyan, 12.0);
    {
        const char* nm[3] = {"KEY", "SCALE", "CHORD"};
        const int pr[3] = {kKey, kScale, kChord};
        for (int i = 0; i < 3; ++i) {
            const double x = 136 + i * 150;
            b.label(CRect(x, P0 + 40, x + 140, P0 + 58), nm[i], 12.0, col::label);
            b.stepper(pr[i], CRect(x, P0 + 64, x + 140, P0 + 100), 12.5);
        }
        b.label(CRect(586, P0 + 40, 666, P0 + 58), "LOCK", 12.0, col::label);
        b.toggle(kLock, CRect(592, P0 + 64, 660, P0 + 100), "LOCK", 12.0, col::amber);
        UiContext* c = &b.ctx;
        press(b, CRect(136, P0 + 116, 380, P0 + 156), "GENERATE NOTES", [c] {
            static unsigned variant = 0;
            for (const auto& [i, x] : generateNotes(plains(*c), variant++)) c->setPlain(i, x);
        }, 13.0, col::amber);
        b.label(CRect(396, P0 + 110, 740, P0 + 200),
                "LOCK keeps every voice inside KEY / SCALE.\nGENERATE NOTES fills the voices with a CHORD\n(AUTO = from the scale); press again for another\nvoicing. Raise the HARMONY faders to hear them.",
                11.0, col::dim, kLeftText);
    }
    {
        const double cy = P0 + 120;
        const int kp[7] = {kTimeTol, kCentsTol, kGlide, kFormantComp, kGlobalPitch, kGlobalFormant, kSpread};
        const char* kn[7] = {"TIME TOL", "CENTS TOL", "GLIDE", "FORMANT COMP", "GLOBAL PITCH", "GLOBAL FORMANT", "SPREAD"};
        const char* lo[7] = {"0", "0", "0", "0", "-12", "-12", "0"};
        const char* hi[7] = {"200", "50", "500", "100", "+12", "+12", "100"};
        for (int k = 0; k < 7; ++k) {
            KnobStyle st = k % 2 ? ka : kc;
            st.bipolar = k == 4 || k == 5;
            b.knob(kp[k], 790 + k * 120, cy, 62, kn[k], st, true, lo[k], hi[k]);
        }
        b.toggle(kGlideSync, CRect(1000, P0 + 182, 1060, P0 + 208), "SYNC", 10.5, col::amber);
    }
    b.endPage();
    // MAPPING
    b.beginPage(kTab, kTabMapping);
    b.panel(CRect(120, P0, 1558, B3), "", col::cyan, 12.0);
    b.label(CRect(136, P0 + 26, 600, P0 + 44), "MAPPING MODE  -  what each voice's PITCH means", 12.0, col::label, kLeftText);
    b.selector(kMapMode, CRect(136, P0 + 50, 640, P0 + 90), 3, 8.0, 13.0, col::cyan);
    b.label(CRect(136, P0 + 100, 660, P0 + 200),
            "SEMITONES: half-steps above / below the lead (LOCK snaps to the scale).\n"
            "SCALE STEPS: steps of the scale (2 = a third, 4 = a fifth, -2 = a third below).\n"
            "MIDI NOTES: hold keys (or play MIDI): voice 1 sings the lowest key, voice 2 the next ...",
            11.0, col::dim, kLeftText);
    b.label(CRect(700, P0 + 26, 1540, P0 + 44), "SCALE EDIT  -  the notes of the CUSTOM scale (SCALE = CUSTOM)", 12.0, col::label, kLeftText);
    {
        static const char* pc[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        for (int k = 0; k < 12; ++k) {
            const double x = 700 + k * 70;
            b.toggle(kScaleNote0 + k, CRect(x, P0 + 54, x + 62, P0 + 100), pc[k], 13.0, k % 2 ? col::amber : col::cyan);
        }
        UiContext* c = &b.ctx;
        press(b, CRect(700, P0 + 120, 900, P0 + 156), "SET SCALE = CUSTOM", [c] { c->setPlain(kScale, kCustom); }, 11.5);
    }
    b.endPage();
    // MODULATION: the whole matrix, every source's DEPTH and ASSIGN TO side by side (the same controls as bottom right)
    b.beginPage(kTab, kTabModulation);
    b.panel(CRect(120, P0, 1558, B3), "", col::cyan, 12.0);
    {
        static const char* src[kModSources] = {"LFO1", "LFO2", "LFO3", "LFO4", "ENV1", "ENV2", "LOUD", "TRACK", "SPREAD"};
        for (int k = 0; k < kModSources; ++k) {
            const double x = 134 + k * 157;
            b.label(CRect(x, P0 + 12, x + 148, P0 + 30), src[k], 12.0, k % 2 ? col::amber : col::cyan);
            b.knob(kModDepth0 + k, x + 74, P0 + 86, 52, "", kcb, true, "", "");
            b.stepper(kModTarget0 + k, CRect(x + 2, B3 - 50, x + 146, B3 - 16), 9.5);
        }
    }
    b.endPage();
    // MIXER
    b.beginPage(kTab, kTabMixer);
    b.panel(CRect(120, P0, 1558, B3), "", col::cyan, 12.0);
    for (int v = 0; v < kVoices; ++v) {
        const double x = 210 + v * 172;
        KnobStyle k;
        k.arc = voiceCol(v);
        KnobStyle kb = k;
        kb.bipolar = true;
        b.label(CRect(x - 80, P0 + 14, x + 80, P0 + 32), "VOICE " + std::to_string(v + 1), 12.0, voiceCol(v));
        b.knob(vp(v, kPan), x - 38, P0 + 110, 56, "PAN", kb, true, "", "");
        b.knob(vp(v, kLevel), x + 38, P0 + 110, 56, "LEVEL", k, true, "", "");
    }
    b.endPage();

    // ================= bottom: SOURCE | HARMONY | OUTPUT | SNAPSHOT + keyboard | MODULATION
    const double T4 = 1120, B4 = Y1 - 74;
    FaderStyle fs;
    fs.glow = col::cyan;
    b.panel(CRect(120, T4, 330, B4), "SOURCE", col::cyan, 14.0);
    b.label(CRect(130, T4 + 32, 210, T4 + 48), "INPUT", 11.0, col::label);
    b.fader(kSourceIn, CRect(150, T4 + 52, 180, B4 - 44), fs);
    {
        MeterStyle m;
        m.dbMin = -48.0;
        m.dbMax = 6.0;
        m.segments = 18;
        b.meter(kTIn, CRect(186, T4 + 60, 198, B4 - 52), m);
    }
    b.valueBox(kSourceIn, CRect(130, B4 - 38, 210, B4 - 12), 11.0, col::cyan);
    b.label(CRect(218, T4 + 32, 322, T4 + 48), "CORRECTION", 11.0, col::label);
    b.selector(kCorrection, CRect(222, T4 + 52, 318, T4 + 200), 1, 5.0, 11.5, col::cyan);
    b.panel(CRect(340, T4, 660, B4), "HARMONY", col::cyan, 14.0);
    for (int v = 0; v < kVoices; ++v) {
        const double x = 356 + v * 37.5;
        b.label(CRect(x, T4 + 30, x + 30, T4 + 46), std::to_string(v + 1), 11.0, voiceCol(v));
        FaderStyle f;
        f.glow = voiceCol(v);
        f.slot = kTVoiceDb0 + v;
        f.teleMin = -60.0;
        f.teleMax = 0.0;
        b.fader(vp(v, kHarmony), CRect(x + 2, T4 + 50, x + 28, B4 - 14), f);
    }
    b.panel(CRect(670, T4, 790, B4), "OUTPUT", col::cyan, 14.0);
    b.fader(kOutput, CRect(684, T4 + 40, 714, B4 - 44), fs);
    {
        MeterStyle m;
        m.dbMin = -48.0;
        m.dbMax = 6.0;
        m.segments = 18;
        b.meter(kTOutL, CRect(726, T4 + 48, 740, B4 - 52), m);
        b.meter(kTOutR, CRect(746, T4 + 48, 760, B4 - 52), m);
    }
    b.valueBox(kOutput, CRect(680, B4 - 38, 780, B4 - 12), 11.0, col::cyan);
    b.panel(CRect(800, T4, 1250, B4), "", col::cyan, 12.0);
    b.label(CRect(810, T4 + 12, 890, T4 + 30), "SNAPSHOT", 11.0, col::label);
    b.stepper(kSnapshot, CRect(890, T4 + 8, 990, T4 + 36), 12.0);
    {
        UiContext* c = &b.ctx;
        press(b, CRect(998, T4 + 8, 1052, T4 + 36), "ADD", [c] { for (const auto& [i, x] : snapshotAdd(plains(*c))) c->setPlain(i, x); }, 11.0);
        press(b, CRect(1058, T4 + 8, 1118, T4 + 36), "DELETE", [c] { for (const auto& [i, x] : snapshotDelete(plains(*c))) c->setPlain(i, x); },
              11.0, CColor(255, 90, 90, 255));
        press(b, CRect(1126, T4 + 8, 1242, T4 + 36), "MAPPING EDIT", [c] { c->setPlain(kTab, kTabMapping); }, 10.5);
        b.readout(CRect(810, T4 + 40, 1240, T4 + 60), [](UiContext& u) {
            const int s = static_cast<int>(std::lround(u.plain(kSnapshot)));
            int used = 0;
            for (int k = 0; k < kSnaps; ++k) used += u.plain(kSnapUsed + k) > 0.5 ? 1 : 0;
            return std::string(u.plain(kSnapUsed + s) > 0.5 ? "this snapshot holds a voicing" : "empty slot: ADD stores the voices here") + "  (" +
                   std::to_string(used) + " of 8 used)";
        }, 10.5, col::dim, false);
        press(b, CRect(1126, T4 + 64, 1242, T4 + 88), "SCALE EDIT", [c] { c->setPlain(kTab, kTabMapping); }, 10.5);
    }
    b.add(new Keyboard(CRect(812, T4 + 94, 1238, B4 - 12), b.ctx));
    b.panel(CRect(1260, T4, 1558, B4), "MODULATION", col::cyan, 14.0);
    b.selector(kModSel, CRect(1272, T4 + 34, 1546, T4 + 86), 5, 3.0, 10.0, col::cyan);
    for (int s = 0; s < kModSources; ++s) {
        b.beginPage(kModSel, s);
        b.knob(kModDepth0 + s, 1318, T4 + 128, 44, "DEPTH", kcb, true, "", "");
        b.label(CRect(1370, T4 + 96, 1550, T4 + 112), "ASSIGN TO", 11.0, col::label);
        b.stepper(kModTarget0 + s, CRect(1372, T4 + 118, 1548, T4 + 148), 10.0);
        b.endPage();
    }
    for (int l = 0; l < 4; ++l) {
        b.beginPage(kModSel, l);
        b.knob(kLfoRate0 + l, 1318, T4 + 232, 40, "RATE", kc, true, "", "");
        b.label(CRect(1370, T4 + 190, 1550, T4 + 206), "SHAPE", 11.0, col::label);
        b.stepper(kLfoShape0 + l, CRect(1372, T4 + 212, 1548, T4 + 242), 10.0);
        b.endPage();
    }
    for (int e2 = 0; e2 < 2; ++e2) {
        b.beginPage(kModSel, kEnv1 + e2);
        b.knob(kEnvAttack0 + e2, 1330, T4 + 232, 40, "ATTACK", kc, true, "", "");
        b.knob(kEnvRelease0 + e2, 1470, T4 + 232, 40, "RELEASE", ka, true, "", "");
        b.endPage();
    }
    for (int s = kLoud; s <= kSpreadSrc; ++s) {
        b.beginPage(kModSel, s);
        static const char* about[3] = {"the lead's loudness", "the lead's pitch: higher = more", "a different amount for every voice"};
        b.label(CRect(1272, T4 + 190, 1546, T4 + 230), about[s - kLoud], 11.0, col::dim);
        b.endPage();
    }

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::choirforge

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ChoirForge";
        i.category = "Fx|Pitch Shift";
        const uint32_t p[4] = {0x48454D52, 0x43484F49, 0x1D9B4C77, 0x00000001}, c[4] = {0x48454D52, 0x43484F49, 0x1D9B4C77, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::choirforge::params();
        i.presets = hem::choirforge::presets();
        i.midiIn = true;
        i.makeEngine = [] { return std::make_unique<hem::choirforge::ChoirForgeEngine>(); };
        i.buildUi = &hem::choirforge::buildUi;
        i.help = {
            "CHOIRFORGE  -  turns one sung line into up to eight harmony voices.",
            "Starts with only your voice: the eight HARMONY faders (bottom) are down. Raise a fader to hear that voice.",
            "1. Set KEY and SCALE (GLOBAL page) to the song. Press GENERATE NOTES for a ready chord, or set each voice:",
            "   pick a voice (1-8 or the < > arrows), turn PITCH (or drag its dot on the screen: up = higher, sideways = pan).",
            "2. MAPPING page: SEMITONES (half-steps), SCALE STEPS (2 = a third in key) or MIDI NOTES (play the keyboard).",
            "FIXED NOTE makes a voice sing one exact note. FORMANT changes the voice's size (deeper / smaller throat),",
            "FORMANT COMP keeps voices natural when pitched far. DELAY + FEEDBACK make echoes, FILTER darkens or thins.",
            "TIME / CENTS TOLERANCE: how long / how far you must move before the harmony changes note. GLIDE slides between notes.",
            "CORRECTION tunes your own lead (SOFT, STRONG, or TO NOTES = to the keys you hold).",
            "MODULATION: pick a source (LFO, ENV, LOUD, TRACK, SPREAD), set DEPTH and ASSIGN TO (what it moves).",
            "SNAPSHOT: ADD stores the current voicing; choose a snapshot (or automate it) to switch chords in the song.",
        };
        using namespace hem::choirforge;
        // every voice audible and different; modulation sources each assigned somewhere; custom scale + lock active
        for (int v = 0; v < kVoices; ++v) {
            const double pitches[kVoices] = {3, 7, -5, 12, -12, 4, 9, -8};
            i.testSetup.push_back({vp(v, kHarmony), -12.0});
            i.testSetup.push_back({vp(v, kPitch), pitches[v]});
            i.testSetup.push_back({vp(v, kDelay), 20.0 + 10.0 * v});
            i.testSetup.push_back({vp(v, kFeedback), 30.0});
            i.testSetup.push_back({vp(v, kFilter), 8000.0});
            i.testSetup.push_back({vp(v, kPan), v % 2 ? 40.0 : -40.0});
        }
        i.testSetup.push_back({kFormantComp, 50.0});
        i.testSetup.push_back({kGlide, 30.0});
        i.testSetup.push_back({kSpread, 30.0});
        const int targets[kModSources] = {kTAllPitch, kTAllPan, kTAllFilter, kTAllLevel, kTAllFormant, kTAllDelay, kTAllLevel, kTAllPitch, kTAllPan};
        for (int s = 0; s < kModSources; ++s) {
            i.testSetup.push_back({kModTarget0 + s, static_cast<double>(targets[s])});
            i.testSetup.push_back({kModDepth0 + s, 40.0});
        }
        // these only act on particular input notes, MIDI keys, tempo or stored snapshots - proved in the engine tests:
        // KEY / SCALE / LOCK / CUSTOM SCALE (choirforge_scale_lock_and_steps), tolerances (choirforge_held_note),
        // CORRECTION (choirforge_correction), SNAPSHOT (choirforge_snapshots), sync switches (choirforge_sync)
        i.testSkip = {kKey, kScale, kLock, kTimeTol, kCentsTol, kCorrection, kSnapshot, kGlideSync};
        for (int v = 0; v < kVoices; ++v) i.testSkip.push_back(vp(v, kDelaySync));
        for (int k = 0; k < 12; ++k) i.testSkip.push_back(kScaleNote0 + k);
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ChoirForge", 0x48454D52, 0x43484F49, 0x1D9B4C77, 0x00000001, 0x48454D52, 0x43484F49, 0x1D9B4C77, 0x00000002, "Fx|Pitch Shift")
