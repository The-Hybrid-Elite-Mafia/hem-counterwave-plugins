// HEM ThroatShift - plugin definition: ids, faceplate (Plate Vault "HEM THROATSHIFT - PITCH & FORMANT EFFECTS"),
// help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "ThroatShiftEngine.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::throat {
namespace {

// ---------------------------------------------------------------------------------------------- shape editor
// Shows a modulator's shape over one cycle with the play position. With DRAW on, dragging paints the 32 points
// (the first stroke on a stock shape copies that shape into the points and switches SHAPE to DRAWN).
struct ModUi {
    bool drawOn[2] = {false, false};
    bool expanded = false;
};

double modPlain(UiContext& u, int m, int off) { return u.plain((m == 0 ? kM1Rate : kM2Rate) + off); }
int ptsBase(int m) { return m == 0 ? kM1Pts : kM2Pts; }
bool isSeq(UiContext& u, int m) { return std::lround(u.plain(m == 0 ? kM1Mode : kM2Mode)) == kSeq; }
int stepsOf(UiContext& u, int m) { return m == 0 ? 16 : static_cast<int>(std::lround(u.plain(kM2Steps))); }

// the shape as drawn (no PHASE / WARP), and the shape as played (with them)
double shapeRaw(UiContext& u, int m, double p) {
    std::array<double, kPoints> pts{};
    for (int k = 0; k < kPoints; ++k) pts[static_cast<std::size_t>(k)] = u.plain(ptsBase(m) + k);
    return shapeAt(static_cast<int>(std::lround(modPlain(u, m, 6))), isSeq(u, m), stepsOf(u, m), 0.0, 0.0, pts.data(), p);
}
double shapePlayed(UiContext& u, int m, double p) {
    std::array<double, kPoints> pts{};
    for (int k = 0; k < kPoints; ++k) pts[static_cast<std::size_t>(k)] = u.plain(ptsBase(m) + k);
    return shapeAt(static_cast<int>(std::lround(modPlain(u, m, 6))), isSeq(u, m), stepsOf(u, m), modPlain(u, m, 2), modPlain(u, m, 3),
                   pts.data(), p);
}

// copy the current stock shape into the points and select DRAWN
void captureShape(UiContext& u, int m) {
    const int shape = static_cast<int>(std::lround(modPlain(u, m, 6)));
    if (shape == kDrawn) return;
    for (int k = 0; k < kPoints; ++k) u.setPlain(ptsBase(m) + k, stockShape(shape, (k + 0.5) / kPoints));
    u.setPlain((m == 0 ? kM1Rate : kM2Rate) + 6, kDrawn);
}

class ShapeView : public RackView {
public:
    ShapeView(const CRect& r, UiContext& c, int m, std::shared_ptr<ModUi> st) : RackView(r, c), m_(m), st_(std::move(st)) {}
    CRect plot() const { CRect r = getViewSize(); r.inset(10, 10); return r; }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect r = getViewSize();
        recess(c, r, 8.0, st_->drawOn[m_], col::amber);
        const CRect p = plot();
        const double mid = (p.top + p.bottom) * 0.5, h = p.getHeight() * 0.5;
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        c->drawLine(CPoint(p.left, mid), CPoint(p.right, mid));
        for (int q = 1; q < 4; ++q) {
            const double x = p.left + p.getWidth() * q / 4.0;
            c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
        }
        const auto curve = [&](bool played, const CColor& colr, double w) {
            auto path = owned(c->createGraphicsPath());
            if (!path) return;
            for (int i = 0; i <= 256; ++i) {
                const double t = i / 256.0;
                const double v = played ? shapePlayed(ctx_, m_, std::min(t, 0.9999)) : shapeRaw(ctx_, m_, std::min(t, 0.9999));
                const CPoint pt(p.left + p.getWidth() * t, mid - std::clamp(v, -1.0, 1.0) * h);
                if (i == 0) path->beginSubpath(pt);
                else path->addLine(pt);
            }
            c->setFrameColor(colr);
            c->setLineWidth(w);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        };
        curve(true, col::alpha(col::amber, 110), 1.5); // as played (PHASE / WARP)
        curve(false, col::cyan, 2.5);                  // as drawn
        if (static_cast<int>(std::lround(modPlain(ctx_, m_, 6))) == kDrawn) {
            c->setFillColor(col::cyan);
            for (int k = 0; k < kPoints; ++k) {
                const double x = p.left + p.getWidth() * (k + 0.5) / kPoints, y = mid - ctx_.plain(ptsBase(m_) + k) * h;
                c->drawEllipse(CRect(x - 2.5, y - 2.5, x + 2.5, y + 2.5), kDrawFilled);
            }
        }
        // play position
        const double ph = ctx_.tele(m_ == 0 ? kTM1Phase : kTM2Phase);
        const double x = p.left + p.getWidth() * std::clamp(ph, 0.0, 1.0);
        c->setFrameColor(col::alpha(col::amber, 200));
        c->setLineWidth(2.0);
        c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
        plainText(c, CRect(r.left + 12, r.top + 4, r.right - 12, r.top + 20), st_->drawOn[m_] ? "DRAW: DRAG TO PAINT THE SHAPE" : ctx_.text((m_ == 0 ? kM1Rate : kM2Rate) + 6),
                  11.0, st_->drawOn[m_] ? col::amber : col::dim, kRightText, false);
        setDirty(false);
    }
    bool tick() override {
        double k = ctx_.tele(m_ == 0 ? kTM1Phase : kTM2Phase) * 1000.0 + (st_->drawOn[m_] ? 7.0 : 0.0);
        for (int i = 0; i < 7; ++i) k += ctx_.norm((m_ == 0 ? kM1Rate : kM2Rate) + i) * (i + 3) * 13.0;
        k += ctx_.norm(m_ == 0 ? kM1Mode : kM2Mode) * 17.0 + ctx_.norm(kM2Steps) * 19.0;
        for (int i = 0; i < kPoints; ++i) k += ctx_.norm(ptsBase(m_) + i) * (i + 1) * 0.37;
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    void paintAt(const CPoint& pt) {
        const CRect p = plot();
        const int k = std::clamp(static_cast<int>((pt.x - p.left) / p.getWidth() * kPoints), 0, kPoints - 1);
        const double v = std::clamp((((p.top + p.bottom) * 0.5) - pt.y) / (p.getHeight() * 0.5), -1.0, 1.0);
        const int from = last_ < 0 ? k : last_;
        const double v0 = last_ < 0 ? v : lastV_;
        const int lo = std::min(from, k), hi = std::max(from, k);
        for (int i = lo; i <= hi; ++i) {
            const double t = hi == lo ? 1.0 : static_cast<double>(i - from) / (k - from);
            ctx_.setPlain(ptsBase(m_) + i, v0 + (v - v0) * std::clamp(t, 0.0, 1.0));
        }
        last_ = k;
        lastV_ = v;
        invalid();
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft() || !st_->drawOn[m_]) return;
        ctx_.recordUndo();
        captureShape(ctx_, m_);
        drag_ = true;
        last_ = -1;
        paintAt(e.mousePosition);
        e.consumed = true;
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!drag_) return;
        paintAt(e.mousePosition);
        e.consumed = true;
    }
    void onMouseUpEvent(MouseUpEvent& e) override { drag_ = false; e.consumed = true; }
    void onMouseCancelEvent(MouseCancelEvent& e) override { drag_ = false; e.consumed = true; }

private:
    int m_;
    std::shared_ptr<ModUi> st_;
    double key_ = -1.0, lastV_ = 0.0;
    int last_ = -1;
    bool drag_ = false;
};

// EXPAND: a large view of both shape editors over the modulator row; COLLAPSE returns
class ExpandCover : public RackView {
public:
    ExpandCover(const CRect& r, UiContext& c, std::shared_ptr<ModUi> st) : RackView(r, c), st_(std::move(st)) { setVisible(false); }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect r = getViewSize();
        c->setFillColor(CColor(11, 13, 16, 248));
        c->drawRect(r, kDrawFilled);
        c->setFrameColor(col::amber);
        c->setLineWidth(1.5);
        c->drawRect(r, kDrawStroked);
        setDirty(false);
    }
    bool tick() override {
        if (isVisible() != st_->expanded) {
            setVisible(st_->expanded);
            for (auto* v : kids) v->setVisible(st_->expanded);
            return true;
        }
        return false;
    }
    std::vector<CView*> kids;

private:
    std::shared_ptr<ModUi> st_;
};

void smallKnob(UiBuilder& b, int p, double cx, double cy, double d, const char* lab, CColor arc, bool bipolar = false, double boxW = 64.0) {
    KnobStyle k;
    k.arc = arc;
    k.bipolar = bipolar;
    k.tickCount = 9;
    b.knob(p, cx, cy, d, lab, k, false);
    b.valueBox(p, CRect(cx - boxW / 2, cy + d / 2 + 10, cx + boxW / 2, cy + d / 2 + 32), 12.0);
}

Button* local(UiBuilder& b, const CRect& r, const char* text, CColor c, double size = 12.0) {
    auto* bt = new Button(r, b.ctx, Button::Mode::Local, -1, 0, text, size, c);
    b.add(bt);
    return bt;
}

// M1 / M2 panel
void modPanel(UiBuilder& b, int m, double x0, double x1, double T, double B, const std::shared_ptr<ModUi>& st) {
    const int base = m == 0 ? kM1Rate : kM2Rate;
    const int mode = m == 0 ? kM1Mode : kM2Mode;
    b.panel(CRect(x0, T, x1, B), m == 0 ? "M1  -  MODULATOR 1" : "M2  -  MODULATOR 2", col::cyan, 15.0);
    b.selector(mode, CRect(x0 + 18, T + 38, x0 + 158, T + 68), 2, 4.0, 13.0, col::cyan);
    b.toggle(base + 1, CRect(x0 + 166, T + 38, x0 + 236, T + 68), "SYNC", 13.0, col::amber);
    b.stepper(base + 6, CRect(x0 + 244, T + 38, x1 - 18, T + 68), 13.0);
    b.add(new ShapeView(CRect(x0 + 18, T + 76, x1 - 18, T + 196), b.ctx, m, st));
    // DRAW / ERASE / BROWSE / SAVE / DELETE
    UiContext* c = &b.ctx;
    const double bw = (x1 - x0 - 36 - 4 * 6) / 5.0;
    const auto r = [&](int i) { return CRect(x0 + 18 + i * (bw + 6), T + 204, x0 + 18 + i * (bw + 6) + bw, T + 232); };
    auto* draw = local(b, r(0), "DRAW", col::amber);
    draw->onPress = [st, m] { st->drawOn[m] = !st->drawOn[m]; };
    draw->litWhen = [st, m] { return st->drawOn[m]; };
    auto* erase = local(b, r(1), "ERASE", col::cyan);
    erase->onPress = [c, m, base] {
        c->recordUndo();
        for (int k = 0; k < kPoints; ++k) c->setPlain(ptsBase(m) + k, 0.0);
        c->setPlain(base + 6, kDrawn);
    };
    auto* browse = local(b, r(2), "BROWSE", col::cyan);
    browse->onPress = [c, base] {
        c->recordUndo();
        const int s = static_cast<int>(std::lround(c->plain(base + 6)));
        c->setPlain(base + 6, (s + 1) % kNumShapes);
    };
    auto* save = local(b, r(3), "SAVE", col::cyan);
    save->onPress = [c, m] { c->recordUndo(); captureShape(*c, m); };
    auto* del = local(b, r(4), "DELETE", col::amber);
    del->onPress = [c, m, base] {
        c->recordUndo();
        for (int k = 0; k < kPoints; ++k) c->setPlain(ptsBase(m) + k, 0.0);
        c->setPlain(base + 6, kSine);
    };
    // knobs
    const double cy = T + 300, d = 42;
    std::vector<std::pair<int, const char*>> ks;
    if (m == 1) ks.push_back({kM2Steps, "STEPS"});
    ks.insert(ks.end(), {{base, "RATE"}, {base + 2, "PHASE"}, {base + 3, "WARP"}, {base + 4, "SMOOTH"}, {base + 5, "LEVEL"}});
    const double span = x1 - x0 - 40;
    for (std::size_t i = 0; i < ks.size(); ++i) {
        const double cx = x0 + 20 + span * (i + 0.5) / static_cast<double>(ks.size());
        smallKnob(b, ks[i].first, cx, cy, d, ks[i].second, i == ks.size() - 1 ? col::amber : col::cyan, false, std::min(66.0, span / ks.size() - 4));
    }
    // live value bar
    b.live(CRect(x0 + 18, B - 34, x1 - 18, B - 14), [m](CDrawContext* dc, const CRect& rr, UiContext& u) {
        recess(dc, rr, 5.0);
        const double v = std::clamp(static_cast<double>(u.tele(kTM1 + m)), -1.0, 1.0);
        const double midX = (rr.left + rr.right) * 0.5, half = rr.getWidth() * 0.5 - 4;
        dc->setFillColor(col::cyan);
        dc->drawRect(CRect(std::min(midX, midX + v * half), rr.top + 5, std::max(midX, midX + v * half), rr.bottom - 5), kDrawFilled);
    }, [m](UiContext& u) { return static_cast<double>(u.tele(kTM1 + m)); });
}

// AM / PT history screen
void history(UiBuilder& b, const CRect& r, int slot, bool bipolar, CColor colr) {
    b.live(r, [slot, bipolar, colr](CDrawContext* c, const CRect& rr, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, rr, 8.0);
        CRect p = rr;
        p.inset(10, 10);
        const double base = bipolar ? (p.top + p.bottom) * 0.5 : p.bottom;
        const double h = bipolar ? p.getHeight() * 0.5 : p.getHeight();
        c->setFrameColor(CColor(42, 48, 60, 255));
        c->setLineWidth(1.0);
        c->drawLine(CPoint(p.left, base), CPoint(p.right, base));
        auto path = owned(c->createGraphicsPath());
        if (!path) return;
        for (int k = 0; k < kHistN; ++k) {
            const double x = p.left + p.getWidth() * k / (static_cast<double>(kHistN) - 1.0);
            const CPoint pt(x, base - std::clamp(static_cast<double>(u.tele(slot + k)), -1.0, 1.0) * h);
            if (k == 0) path->beginSubpath(pt);
            else path->addLine(pt);
        }
        c->setFrameColor(colr);
        c->setLineWidth(2.0);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }, [slot](UiContext& u) {
        double k = 0.0;
        for (int i = 0; i < kHistN; i += 3) k += u.tele(slot + i) * (i + 1);
        return k;
    });
}

void buildUi(UiBuilder& b) {
    b.height(1300);
    const double Y1 = b.y1();
    b.title("HEM THROATSHIFT", "PITCH & FORMANT EFFECTS", "FLATTEN  -  PITCH  -  FORMANT  -  4 MODULATORS  -  DRAWN SHAPES");
    auto st = std::make_shared<ModUi>();
    b.toolBar(CRect(262, 246, 1416, 286));

    // ================= row A: FLATTEN | PITCH | CENTER | FORMANT | MIX
    const double aT = 298, aB = 640;
    b.panel(CRect(120, aT, 370, aB), "FLATTEN", col::amber, 16.0);
    b.toggle(kFlatten, CRect(150, aT + 40, 340, aT + 76), "FLATTEN", 15.0, col::amber);
    b.label(CRect(140, aT + 88, 350, aT + 108), "NOTE", 13.0, col::label);
    b.stepper(kNote, CRect(150, aT + 110, 340, aT + 142), 15.0);
    KnobStyle rk;
    rk.arc = col::amber;
    b.knob(kRange, 245, aT + 230, 70, "RANGE", rk, true, "0%", "100%");

    KnobStyle bk;
    bk.arc = col::cyan;
    bk.bipolar = true;
    const auto depthRow = [&](int first, double x0, double x1, CColor c) {
        const char* names[4] = {"M1", "M2", "AM", "PT"};
        for (int s = 0; s < 4; ++s)
            smallKnob(b, first + s, x0 + (x1 - x0) * (s + 0.5) / 4.0, aB - 66, 38, names[s], c, true, 70.0);
    };
    b.panel(CRect(382, aT, 752, aB), "PITCH", col::cyan, 16.0);
    b.knob(kPitch, 567, aT + 118, 110, "", bk, true, "-12", "+12");
    b.toggle(kFine, CRect(400, aT + 40, 470, aT + 70), "FINE", 13.0, col::amber);
    depthRow(kPitchM1, 392, 742, col::cyan);

    b.panel(CRect(764, aT, 1014, aB), "CENTER", col::cyan, 16.0);
    b.live(CRect(780, aT + 36, 998, aT + 170), [](CDrawContext* c, const CRect& r, UiContext& u) {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        char s[64];
        const double hz = u.tele(kTHz);
        if (hz > 0.0) {
            static const char* nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            const double midi = 69.0 + 12.0 * std::log2(hz / 440.0);
            const int n = static_cast<int>(std::lround(midi));
            std::snprintf(s, sizeof s, "%s%d  %+.0f ct", nm[((n % 12) + 12) % 12], n / 12 - 1, (midi - n) * 100.0);
        } else {
            std::snprintf(s, sizeof s, "--");
        }
        glowText(c, CRect(r.left, r.top + 8, r.right, r.top + 40), s, 22.0, col::cyan);
        std::snprintf(s, sizeof s, "PITCH  %+.2f st", static_cast<double>(u.tele(kTPitch)));
        plainText(c, CRect(r.left, r.top + 50, r.right, r.top + 70), s, 13.0, col::label, kCenterText, false);
        std::snprintf(s, sizeof s, "FORMANT  %+.2f st", static_cast<double>(u.tele(kTFormant)));
        plainText(c, CRect(r.left, r.top + 74, r.right, r.top + 94), s, 13.0, col::label, kCenterText, false);
        std::snprintf(s, sizeof s, "FLATTEN  %+.2f st", static_cast<double>(u.tele(kTFlat)));
        plainText(c, CRect(r.left, r.top + 98, r.right, r.top + 118), s, 13.0, u.tele(kTVoiced) > 0.5f ? col::amber : col::dim, kCenterText, false);
    }, [](UiContext& u) { return u.tele(kTPitch) * 7.0 + u.tele(kTFormant) * 3.0 + u.tele(kTHz) + u.tele(kTFlat) * 11.0; });
    KnobStyle lk;
    lk.arc = col::amber;
    lk.bipolar = true;
    b.knob(kLink, 889, aT + 260, 70, "LINK OFFSET", lk, true, "-12", "+12");

    b.panel(CRect(1026, aT, 1396, aB), "FORMANT", col::amber, 16.0);
    KnobStyle fk;
    fk.arc = col::amber;
    fk.bipolar = true;
    b.knob(kFormant, 1211, aT + 118, 110, "", fk, true, "-12", "+12");
    depthRow(kFormM1, 1036, 1386, col::amber);

    b.panel(CRect(1408, aT, 1558, aB), "MIX", col::amber, 16.0);
    KnobStyle mk;
    mk.arc = col::amber;
    b.knob(kMix, 1483, aT + 118, 80, "", mk, true, "0%", "100%");
    b.toggle(kBypass, CRect(1426, aT + 220, 1540, aT + 256), "BYPASS", 14.0, col::amber);
    MeterStyle ms;
    ms.dbMin = -48.0;
    ms.dbMax = 0.0;
    ms.horizontal = true;
    b.label(CRect(1420, aT + 270, 1546, aT + 286), "IN", 11.0, col::dim, kLeftText);
    b.meter(kTInDb, CRect(1420, aT + 288, 1546, aT + 300), ms);
    b.label(CRect(1420, aT + 304, 1546, aT + 320), "OUT", 11.0, col::dim, kLeftText);
    b.meter(kTOutDb, CRect(1420, aT + 322, 1546, aT + 334), ms);

    // ================= row B: M1 | M2 | AM | PT
    const double bT = 652, bB = Y1 - 142;
    modPanel(b, 0, 120, 560, bT, bB, st);
    modPanel(b, 1, 570, 1010, bT, bB, st);

    b.panel(CRect(1020, bT, 1284, bB), "AM  -  ENVELOPE", col::cyan, 15.0);
    b.toggle(kAmLive, CRect(1038, bT + 38, 1266, bT + 68), "LIVE INPUT", 13.0, col::cyan);
    history(b, CRect(1038, bT + 76, 1266, bT + 196), kTAmHist, false, col::cyan);
    smallKnob(b, kAmAttack, 1038 + 228 * 0.5 / 3, bT + 300, 42, "ATTACK", col::cyan, false, 70.0);
    smallKnob(b, kAmRelease, 1038 + 228 * 1.5 / 3, bT + 300, 42, "RELEASE", col::cyan, false, 70.0);
    smallKnob(b, kAmLevel, 1038 + 228 * 2.5 / 3, bT + 300, 42, "LEVEL", col::amber, false, 70.0);
    b.readout(CRect(1038, bT + 204, 1266, bT + 232), [](UiContext& u) {
        return u.plain(kAmLive) > 0.5 ? std::string("FOLLOWS: THIS TRACK") : std::string("FOLLOWS: SIDE-CHAIN KEY");
    }, 12.0, col::dim, false);

    b.panel(CRect(1294, bT, 1558, bB), "PT  -  PITCH TRACK", col::amber, 15.0);
    b.toggle(kPtLive, CRect(1312, bT + 38, 1540, bT + 68), "LIVE INPUT", 13.0, col::amber);
    history(b, CRect(1312, bT + 76, 1540, bT + 196), kTPtHist, true, col::amber);
    smallKnob(b, kPtSmooth, 1312 + 228 * 0.5 / 3, bT + 300, 42, "SMOOTH", col::amber, false, 70.0);
    smallKnob(b, kPtOffset, 1312 + 228 * 1.5 / 3, bT + 300, 42, "OFFSET", col::amber, true, 70.0);
    smallKnob(b, kPtLevel, 1312 + 228 * 2.5 / 3, bT + 300, 42, "LEVEL", col::amber, false, 70.0);
    b.readout(CRect(1312, bT + 204, 1540, bT + 232), [](UiContext& u) {
        return u.plain(kPtLive) > 0.5 ? std::string("TRACKS: THIS TRACK") : std::string("TRACKS: SIDE-CHAIN KEY");
    }, 12.0, col::dim, false);

    // ================= routing bar: SOURCE -> TARGET, DEPTH, ASSIGN / CLEAR, EXPAND
    const double rT = Y1 - 132, rB = Y1 - 76;
    b.panel(CRect(120, rT, 1558, rB), "", col::cyan);
    b.label(CRect(134, rT + 16, 214, rT + 40), "ROUTING", 14.0, col::amber, kLeftText);
    b.selector(kRouteSource, CRect(220, rT + 12, 520, rT + 44), 4, 4.0, 13.0, col::cyan);
    b.label(CRect(524, rT + 16, 560, rT + 40), ">", 16.0, col::dim);
    b.selector(kRouteTarget, CRect(564, rT + 12, 774, rT + 44), 2, 4.0, 13.0, col::amber);
    b.label(CRect(784, rT + 16, 854, rT + 40), "DEPTH", 13.0, col::label, kRightText);
    b.valueBox(kRouteDepth, CRect(862, rT + 12, 962, rT + 44), 15.0);
    UiContext* c = &b.ctx;
    const auto routeParam = [](UiContext& u) {
        return depthParam(static_cast<int>(std::lround(u.plain(kRouteSource))), static_cast<int>(std::lround(u.plain(kRouteTarget))));
    };
    auto* assign = local(b, CRect(974, rT + 12, 1074, rT + 44), "ASSIGN", col::cyan, 13.0);
    assign->onPress = [c, routeParam] { c->recordUndo(); c->setPlain(routeParam(*c), c->plain(kRouteDepth)); };
    auto* clear = local(b, CRect(1082, rT + 12, 1172, rT + 44), "CLEAR", col::amber, 13.0);
    clear->onPress = [c, routeParam] { c->recordUndo(); c->setPlain(routeParam(*c), 0.0); };
    b.readout(CRect(1180, rT + 12, 1424, rT + 44), [routeParam](UiContext& u) {
        return "NOW  " + u.text(routeParam(u));
    }, 13.0, col::cyan, true);
    auto* expand = local(b, CRect(1432, rT + 12, 1546, rT + 44), "EXPAND", col::amber, 13.0);
    expand->onPress = [st] { st->expanded = true; };
    expand->litWhen = [st] { return st->expanded; };

    // EXPAND cover: both shape editors large, with COLLAPSE
    auto* cover = new ExpandCover(CRect(120, bT, 1558, bB), b.ctx, st);
    b.add(cover);
    auto* big1 = new ShapeView(CRect(140, bT + 50, 830, bB - 20), b.ctx, 0, st);
    auto* big2 = new ShapeView(CRect(848, bT + 50, 1538, bB - 20), b.ctx, 1, st);
    b.add(big1);
    b.add(big2);
    auto* d1 = local(b, CRect(140, bT + 12, 240, bT + 40), "DRAW M1", col::amber);
    d1->onPress = [st] { st->drawOn[0] = !st->drawOn[0]; };
    d1->litWhen = [st] { return st->drawOn[0]; };
    auto* d2 = local(b, CRect(848, bT + 12, 948, bT + 40), "DRAW M2", col::amber);
    d2->onPress = [st] { st->drawOn[1] = !st->drawOn[1]; };
    d2->litWhen = [st] { return st->drawOn[1]; };
    auto* collapse = local(b, CRect(1418, bT + 12, 1538, bT + 40), "COLLAPSE", col::amber);
    collapse->onPress = [st] { st->expanded = false; };
    cover->kids = {big1, big2, d1, d2, collapse};
    for (auto* v : cover->kids) v->setVisible(false);

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::throat

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM ThroatShift";
        i.category = "Fx|Pitch Shift";
        const uint32_t p[4] = {0x48454D52, 0x54485253, 0x91C4E02B, 0x00000001}, c[4] = {0x48454D52, 0x54485253, 0x91C4E02B, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::throat::params();
        i.presets = hem::throat::presets();
        i.sidechain = true;
        i.makeEngine = [] { return std::make_unique<hem::throat::ThroatShiftEngine>(); };
        i.buildUi = &hem::throat::buildUi;
        i.help = {
            "THROATSHIFT  -  moves the notes and the 'throat' (formants) of a voice separately, with 4 modulators.",
            "Everything starts at 0: the voice passes through unchanged until you turn something.",
            "PITCH: moves the notes +-12 semitones; the voice keeps its own throat. FINE: the knob covers +-1 semitone.",
            "FORMANT: changes the throat size (- deeper / bigger, + smaller) without changing the notes.",
            "LINK OFFSET: moves notes and throat together (the classic chipmunk / giant sound).",
            "FLATTEN: tracks the sung note and pulls it to NOTE (NEAREST = the closest semitone, or one key note).",
            "      RANGE = how hard it pulls (100 % = dead flat robot voice, 30-60 % = a gentle tune-up).",
            "The small M1 / M2 / AM / PT knobs under PITCH and FORMANT: how much each modulator moves them (100 % = +-12).",
            "M1 / M2: LFO (smooth) or SEQ (steps; M2 has STEPS). RATE (or SYNC to the song tempo: 4 bars .. 1/32),",
            "      PHASE (start point), WARP (bends the timing), SMOOTH (glides), LEVEL. SHAPE: sine, triangle, saws,",
            "      square, random or DRAWN. DRAW then drag on the screen to paint a shape; ERASE flattens it; BROWSE",
            "      steps through the shapes; SAVE copies the shape you see into your drawing; DELETE clears it to SINE.",
            "AM: follows how loud the voice is (ATTACK / RELEASE / LEVEL). PT: follows the sung note (around middle C).",
            "      LIVE INPUT off = they follow the SIDE-CHAIN input instead (another track sent to this plugin).",
            "ROUTING: pick a source and PITCH or FORMANT, set DEPTH, ASSIGN (or CLEAR). EXPAND = big shape screens.",
            "MIX: how much of the changed voice you hear. BYPASS: the original voice. About 32 ms delay, made up by the DAW.",
            "Click this page to close it.",
        };
        using namespace hem::throat;
        // every control audible on a 440 Hz test tone: a little pitch + formant, flatten pulling the slightly-off tone,
        // all four modulators routed with depth on both targets (LFO shapes asymmetric so PHASE / WARP / SMOOTH act)
        i.testSetup = {{kPitch, 2.0}, {kFormant, 2.0}, {kFlatten, 1.0}, {kNote, 3.0}, {kRange, 60.0}, {kMix, 80.0},
                       {kPitchM1, 20.0}, {kPitchM2, 20.0}, {kPitchAM, 20.0}, {kPitchPT, 20.0},
                       {kFormM1, 20.0}, {kFormM2, 20.0}, {kFormAM, 20.0}, {kFormPT, 20.0},
                       {kM1Rate, 3.0}, {kM1Shape, kSawUp}, {kM1Warp, 30.0}, {kM1Smooth, 20.0}, {kM1Phase, 60.0},
                       {kM2Mode, kSeq}, {kM2Rate, 3.0}, {kM2Shape, kTriangle}, {kM2Steps, 8.0}, {kM2Warp, 30.0}, {kM2Phase, 60.0},
                       {kM2Smooth, 20.0}, {kAmLevel, 80.0}, {kPtLevel, 80.0}, {kPtSmooth, 20.0}, {kPtOffset, 3.0}};
        // LIVE INPUT off switches AM / PT to the side-chain key, which the generic test leaves silent: proven by the
        // side-chain engine test (test_throatshift "key drives AM and PT"). DRAWN points only act with SHAPE = DRAWN:
        // proven by the drawn-shape engine test.
        for (int k = 0; k < kPoints; ++k) {
            i.testSkip.push_back(kM1Pts + k);
            i.testSkip.push_back(kM2Pts + k);
        }
        i.testSkip.push_back(kAmLive);
        i.testSkip.push_back(kPtLive);
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM ThroatShift", 0x48454D52, 0x54485253, 0x91C4E02B, 0x00000001, 0x48454D52, 0x54485253, 0x91C4E02B, 0x00000002,
                 "Fx|Pitch Shift")
