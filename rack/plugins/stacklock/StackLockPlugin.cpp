// HEM StackLock - plugin definition: ids, faceplate (Plate Vault "HEM STACKLOCK"), track list of every linked
// instance, alignment timeline, help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "vstgui/lib/events.h"
#include "StackLockEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::stacklock {
namespace {

const CColor kText(240, 244, 250, 255), kRed(255, 60, 60, 255), kGreen(60, 220, 140, 255);

int ownSlot(UiContext& u) { return static_cast<int>(std::lround(u.tele(kTSlot))); }

const char* stateText(int st, int rendering) {
    if (rendering) return "ALIGNING";
    switch (st) {
    case kCapRecording: return "CAPTURING";
    case kCapAnalysing: return "ANALYSING";
    case kCapReady: return "CAPTURED";
    default: return "EMPTY";
    }
}

// ------------------------------------------------------------------ track list: every StackLock in the session
class TrackList : public RackView {
public:
    TrackList(const CRect& r, UiContext& c) : RackView(r, c) {}
    static constexpr int kRows = 8;
    struct Parts {
        CRect row, name, ref, cap, solo, mute, lvl, state;
    };
    Parts parts(int k) const {
        const CRect r = getViewSize();
        const double h = r.getHeight() / kRows;
        Parts p;
        p.row = CRect(r.left, r.top + k * h + 2, r.right, r.top + (k + 1) * h - 2);
        const double y0 = p.row.top + 4, y1 = p.row.bottom - 4, x = r.left + 8;
        p.ref = CRect(x, y0 + 2, x + (y1 - y0) - 4, y1 - 2);
        p.name = CRect(p.ref.right + 8, y0, p.ref.right + 150, y0 + (y1 - y0) * 0.6);
        p.state = CRect(p.ref.right + 8, p.name.bottom, p.ref.right + 150, y1);
        const double bx = p.name.right + 6;
        p.cap = CRect(bx, y0, bx + 44, y1);
        p.solo = CRect(bx + 48, y0, bx + 84, y1);
        p.mute = CRect(bx + 88, y0, bx + 124, y1);
        p.lvl = CRect(bx + 132, y0 + 4, r.right - 10, y1 - 4);
        return p;
    }
    int rows(std::array<int, Registry::kSlots>& v) const {
        const int n = Registry::get().ordered(v);
        const int base = static_cast<int>(std::lround(ctx_.plain(kBank))) * kRows;
        for (int k = 0; k < kRows; ++k) v[static_cast<std::size_t>(k)] = base + k < n ? v[static_cast<std::size_t>(base + k)] : -1;
        return kRows;
    }
    static double lvlX(const CRect& r, double db) { return r.left + (std::clamp(db, -60.0, 12.0) + 60.0) / 72.0 * r.getWidth(); }
    static double lvlDb(const CRect& r, double x) { return std::clamp(-60.0 + (x - r.left) / r.getWidth() * 72.0, -60.0, 12.0); }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        auto& R = Registry::get();
        std::array<int, Registry::kSlots> v{};
        rows(v);
        const int own = ownSlot(ctx_);
        const bool any = R.anySolo();
        for (int k = 0; k < kRows; ++k) {
            const Parts p = parts(k);
            const int sl = v[static_cast<std::size_t>(k)];
            recess(c, p.row, 5.0, sl == own && sl >= 0, col::cyan);
            if (sl < 0) {
                plainText(c, p.name, "-", 11.0, col::dim, kLeftText);
                continue;
            }
            const auto& S = R.slots[static_cast<std::size_t>(sl)];
            const bool ref = S.ref.load();
            const int nm = std::clamp(S.name.load(), 0, kNumNames - 1);
            char t[64];
            std::snprintf(t, sizeof t, "%s%s  %c", trackNames()[static_cast<std::size_t>(nm)].c_str(), ref ? " REF" : "", 'A' + std::clamp(S.group.load(), 0, 3));
            glowText(c, p.name, t, 11.0, ref ? col::amber : col::cyan, kLeftText);
            plainText(c, p.state, stateText(S.state.load(), S.rendering.load()), 8.5, col::dim, kLeftText);
            // REF radio
            c->setFrameColor(CColor(90, 100, 116, 255));
            c->setLineWidth(2.0);
            c->drawEllipse(p.ref, kDrawStroked);
            if (ref) {
                c->setFillColor(col::amber);
                c->drawEllipse(CRect(p.ref).inset(5, 5), kDrawFilled);
            }
            const bool cap = S.cap.load(), rec = S.state.load() == kCapRecording;
            recess(c, p.cap, 3.0, cap, kRed);
            plainText(c, p.cap, rec ? "REC" : "CAP", 9.5, cap ? kText : col::dim);
            const bool so = S.solo.load(), mu = S.mute.load(), implied = any && !so;
            recess(c, p.solo, 3.0, so, col::amber);
            plainText(c, p.solo, "S", 10.0, so ? kText : col::dim);
            recess(c, p.mute, 3.0, mu || implied, kRed);
            plainText(c, p.mute, "M", 10.0, mu ? kText : implied ? CColor(255, 120, 120, 255) : col::dim);
            // LVL: fader line with the meter under it
            recess(c, p.lvl, 3.0);
            const double mt = std::clamp((S.meter.load() + 60.0) / 72.0, 0.0, 1.0);
            c->setFillColor(col::alpha(col::cyan, 110));
            c->drawRect(CRect(p.lvl.left + 2, p.lvl.bottom - 5, p.lvl.left + 2 + mt * (p.lvl.getWidth() - 4), p.lvl.bottom - 2), kDrawFilled);
            const double lx = lvlX(p.lvl, S.lvl.load());
            c->setFillColor(CColor(190, 196, 206, 255));
            c->drawRect(CRect(lx - 4, p.lvl.top - 2, lx + 4, p.lvl.bottom + 2), kDrawFilled);
            char lb[24];
            if (S.lvl.load() <= -60.0f + 1e-4f) std::snprintf(lb, sizeof lb, "-INF");
            else std::snprintf(lb, sizeof lb, "%+.1f", S.lvl.load());
            plainText(c, CRect(p.lvl.left, p.lvl.top - 1, p.lvl.right, p.lvl.bottom - 5), lb, 8.5, kText);
        }
        setDirty(false);
    }
    bool tick() override {
        auto& R = Registry::get();
        double k = ctx_.plain(kBank) * 7 + ctx_.tele(kTSlot);
        for (int i = 0; i < Registry::kSlots; ++i) {
            const auto& S = R.slots[static_cast<std::size_t>(i)];
            if (!S.active()) continue;
            k += (i + 1) * (S.lvl.load() * 1.3 + S.ref.load() * 11 + S.cap.load() * 13 + S.solo.load() * 17 + S.mute.load() * 19 + S.name.load() * 23 +
                            S.group.load() * 29 + S.state.load() * 31 + S.rendering.load() * 37 + std::round(S.meter.load() * 0.5));
        }
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    void setLvl(int sl, double db) {
        auto& S = Registry::get().slots[static_cast<std::size_t>(sl)];
        if (sl == ownSlot(ctx_)) ctx_.performEdit(kLvl, ctx_.info().params[kLvl].toNorm(db));
        else S.reqLvl.post(static_cast<float>(db));
        S.lvl.store(static_cast<float>(db));
    }
    void toggle(int sl, int param, std::atomic<int>& field, Request& req) {
        const bool nv = !field.load();
        if (sl == ownSlot(ctx_)) ctx_.setPlain(param, nv ? 1.0 : 0.0);
        else req.post(nv ? 1.0f : 0.0f);
        field.store(nv);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        auto& R = Registry::get();
        std::array<int, Registry::kSlots> v{};
        rows(v);
        for (int k = 0; k < kRows; ++k) {
            const Parts p = parts(k);
            const int sl = v[static_cast<std::size_t>(k)];
            if (sl < 0 || !p.row.pointInside(e.mousePosition)) continue;
            auto& S = R.slots[static_cast<std::size_t>(sl)];
            e.consumed = true;
            if (CRect(p.ref).extend(4, 4).pointInside(e.mousePosition)) toggle(sl, kRef, S.ref, S.reqRef);
            else if (p.cap.pointInside(e.mousePosition)) toggle(sl, kCap, S.cap, S.reqCap);
            else if (p.solo.pointInside(e.mousePosition)) toggle(sl, kSolo, S.solo, S.reqSolo);
            else if (p.mute.pointInside(e.mousePosition)) toggle(sl, kMute, S.mute, S.reqMute);
            else if (CRect(p.lvl).extend(6, 4).pointInside(e.mousePosition)) {
                drag_ = sl;
                lr_ = p.lvl;
                if (sl == ownSlot(ctx_)) ctx_.beginEdit(kLvl);
                setLvl(sl, e.clickCount == 2 ? 0.0 : lvlDb(p.lvl, e.mousePosition.x));
            }
            invalid();
            return;
        }
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (drag_ < 0) return;
        setLvl(drag_, lvlDb(lr_, e.mousePosition.x));
        invalid();
        e.consumed = true;
    }
    void end() {
        if (drag_ >= 0 && drag_ == ownSlot(ctx_)) ctx_.endEdit(kLvl);
        drag_ = -1;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        end();
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        end();
        e.consumed = true;
    }

private:
    double key_ = -1.0;
    int drag_ = -1;
    CRect lr_;
};

// ------------------------------------------------------------------ timeline: reference lane + this track's lane
class Timeline : public RackView {
public:
    Timeline(const CRect& r, UiContext& c) : RackView(r, c) {}

    struct View {
        double t0 = 0.0, t1 = 1.0, v0 = 0.0, v1 = 1.0;
        bool any = false;
    };
    std::shared_ptr<const Capture> own() const {
        const int s = ownSlot(ctx_);
        return s >= 0 && s < Registry::kSlots ? Registry::get().slots[static_cast<std::size_t>(s)].capture.load() : nullptr;
    }
    std::shared_ptr<const Capture> ref() const {
        const int s = static_cast<int>(std::lround(ctx_.tele(kTRefSlot)));
        return s >= 0 && s < Registry::kSlots ? Registry::get().slots[static_cast<std::size_t>(s)].capture.load() : nullptr;
    }
    std::shared_ptr<const Render> rend() const {
        const int s = ownSlot(ctx_);
        return s >= 0 && s < Registry::kSlots ? Registry::get().slots[static_cast<std::size_t>(s)].render.load() : nullptr;
    }
    View view(const Capture* a, const Capture* b) {
        View v;
        bool any = false;
        for (const Capture* c : {a, b}) {
            if (!c) continue;
            v.t0 = any ? std::min(v.t0, c->startSec()) : c->startSec();
            v.t1 = any ? std::max(v.t1, c->endSec()) : c->endSec();
            any = true;
        }
        const double cs = ctx_.tele(kTCapStart), ce = ctx_.tele(kTCapEnd);
        if (cs >= 0.0 && ce > cs) {
            v.t0 = any ? std::min(v.t0, static_cast<double>(cs)) : cs;
            v.t1 = any ? std::max(v.t1, static_cast<double>(ce)) : ce;
            any = true;
        }
        if (!any) { v.t0 = 0.0; v.t1 = 10.0; }
        v.t1 = std::max(v.t1, v.t0 + 0.5);
        v.any = any;
        const double z = std::max(1.0, ctx_.plain(kZoom)), span = v.t1 - v.t0, vis = span / z;
        double s0 = v.t0 + ctx_.plain(kScroll) / 100.0 * (span - vis);
        const double ph = ctx_.tele(kTPlaySec);
        if (ctx_.plain(kAutoScroll) > 0.5 && ctx_.tele(kTPlaying) > 0.5 && z > 1.0 && (ph < s0 || ph > s0 + vis))
            s0 = std::clamp(ph - 0.1 * vis, v.t0, v.t1 - vis);
        v.v0 = s0;
        v.v1 = s0 + vis;
        return v;
    }
    CRect lane(int i) const {
        const CRect r = getViewSize();
        const double top = r.top + 22, h = (r.getHeight() - 26) / 2.0;
        return CRect(r.left + 4, top + i * h + 2, r.right - 4, top + (i + 1) * h - 2);
    }
    double xOf(const View& v, double t) const {
        const CRect r = getViewSize();
        return r.left + 4 + (t - v.v0) / (v.v1 - v.v0) * (r.getWidth() - 8);
    }
    double tOf(const View& v, double x) const {
        const CRect r = getViewSize();
        return v.v0 + (x - r.left - 4) / (r.getWidth() - 8) * (v.v1 - v.v0);
    }
    void wave(CDrawContext* c, const CRect& ln, const View& v, double start, double fs, const std::vector<float>& mn, const std::vector<float>& mx,
              const CColor& col, bool outline) {
        if (mn.empty()) return;
        const double mid = ln.getCenter().y, hh = ln.getHeight() * 0.46;
        c->setFrameColor(col);
        c->setLineWidth(1.0);
        const int W = static_cast<int>(ln.getWidth());
        double lastHi = mid, lastLo = mid;
        for (int px = 0; px < W; ++px) {
            const double ta = v.v0 + px * (v.v1 - v.v0) / W, tb = v.v0 + (px + 1) * (v.v1 - v.v0) / W;
            const long ia = static_cast<long>((ta - start) * fs / kOvStep), ib = static_cast<long>((tb - start) * fs / kOvStep);
            if (ib < 0 || ia >= static_cast<long>(mn.size())) continue;
            float lo = 0.0f, hi = 0.0f;
            for (long i = std::max(0L, ia); i <= std::min<long>(ib, static_cast<long>(mn.size()) - 1); ++i) {
                lo = std::min(lo, mn[static_cast<std::size_t>(i)]);
                hi = std::max(hi, mx[static_cast<std::size_t>(i)]);
            }
            const double x = ln.left + px;
            const double yh = mid - std::min(1.0f, hi) * hh, yl = mid - std::max(-1.0f, lo) * hh;
            if (outline) {
                c->drawLine(CPoint(x - 1, lastHi), CPoint(x, yh));
                c->drawLine(CPoint(x - 1, lastLo), CPoint(x, yl));
            } else {
                c->drawLine(CPoint(x, yh), CPoint(x, yl));
            }
            lastHi = yh;
            lastLo = yl;
        }
    }
    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        const CRect r = getViewSize();
        recess(c, r, 6.0);
        const auto oc = own(), rc = ref();
        const auto rd = rend();
        const View v = view(oc.get(), rc.get());
        // ruler
        const double vis = v.v1 - v.v0;
        double step = 0.1;
        for (double s : {0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0})
            if (vis / s <= 14.0) { step = s; break; }
        c->setFrameColor(CColor(60, 68, 82, 255));
        c->setLineWidth(1.0);
        for (double t = std::ceil(v.v0 / step) * step; t <= v.v1; t += step) {
            const double x = xOf(v, t);
            c->drawLine(CPoint(x, r.top + 14), CPoint(x, r.bottom - 4));
            char b[24];
            const int m = static_cast<int>(t / 60.0);
            std::snprintf(b, sizeof b, step < 1.0 ? "%d:%05.2f" : "%d:%02.0f", m, t - m * 60.0);
            plainText(c, CRect(x - 40, r.top + 2, x + 40, r.top + 14), b, 8.0, col::dim);
        }
        const CRect l0 = lane(0), l1 = lane(1);
        plainText(c, CRect(l0.left + 6, l0.top + 2, l0.left + 200, l0.top + 16), rc ? "REFERENCE" : "REFERENCE  -  none captured in this group", 8.5,
                  col::amber, kLeftText);
        plainText(c, CRect(l1.left + 6, l1.top + 2, l1.left + 260, l1.top + 16),
                  ctx_.plain(kRef) > 0.5 ? "THIS TRACK  (the reference)" : rd ? "THIS TRACK  -  aligned (cyan) over captured (grey)" : "THIS TRACK", 8.5,
                  col::cyan, kLeftText);
        // region
        const double ra = ctx_.plain(kRegA), rb = ctx_.plain(kRegB);
        if (rb > ra + 0.005 || drag_) {
            const double xa = std::max(r.left + 4.0, xOf(v, ra)), xb = std::min(r.right - 4.0, xOf(v, std::max(rb, ra + 0.001)));
            if (xb > xa) {
                c->setFillColor(col::alpha(ctx_.plain(kRegBypass) > 0.5 ? col::dim : col::amber, 46));
                c->drawRect(CRect(xa, r.top + 16, xb, r.bottom - 4), kDrawFilled);
                c->setFrameColor(col::amber);
                c->drawLine(CPoint(xa, r.top + 16), CPoint(xa, r.bottom - 4));
                c->drawLine(CPoint(xb, r.top + 16), CPoint(xb, r.bottom - 4));
            }
        }
        if (rc) wave(c, l0, v, rc->startSec(), rc->fs, rc->ovMin, rc->ovMax, col::amber, false);
        if (oc) wave(c, l1, v, oc->startSec(), oc->fs, oc->ovMin, oc->ovMax, rd ? CColor(110, 118, 130, 255) : col::cyan, false);
        if (rd && oc) wave(c, l1, v, static_cast<double>(rd->origin) / oc->fs, oc->fs, rd->ovMin, rd->ovMax, col::cyan, false);
        if (rc && ctx_.plain(kOverlay) > 0.5) wave(c, l1, v, rc->startSec(), rc->fs, rc->ovMin, rc->ovMax, col::alpha(col::amber, 200), true);
        // phrase markers (the reference's when there is one)
        if (ctx_.plain(kMarkers) > 0.5) {
            const Capture* m = rc ? rc.get() : oc.get();
            if (m) {
                c->setFrameColor(col::alpha(col::gold, 170));
                for (std::size_t i = 0; i < m->markers.size(); ++i) {
                    const double x = xOf(v, m->markers[i]);
                    if (x < r.left + 4 || x > r.right - 4) continue;
                    c->drawLine(CPoint(x, r.top + 16), CPoint(x, r.bottom - 4));
                    const CPoint tip(x, r.top + 16);
                    c->setFillColor(col::gold);
                    c->drawRect(CRect(tip.x - 3, tip.y, tip.x + 3, tip.y + 5), kDrawFilled);
                }
            }
        }
        if (!v.any)
            plainText(c, l1, "Arm CAP (or CAPTURE ALL), play the part, stop: the take shows here and gets locked to its reference.", 10.0, col::dim);
        // playhead
        const double ph = ctx_.tele(kTPlaySec);
        if (ph >= v.v0 && ph <= v.v1) {
            const double x = xOf(v, ph);
            c->setFrameColor(kText);
            c->setLineWidth(1.5);
            c->drawLine(CPoint(x, r.top + 12), CPoint(x, r.bottom - 2));
        }
        setDirty(false);
    }
    bool tick() override {
        const auto oc = own(), rc = ref();
        const auto rd = rend();
        double k = ctx_.tele(kTPlaySec) * 997.0 + ctx_.plain(kZoom) * 3 + ctx_.plain(kScroll) * 5 + ctx_.plain(kRegA) * 7 + ctx_.plain(kRegB) * 11 +
                   ctx_.plain(kMarkers) * 13 + ctx_.plain(kOverlay) * 17 + ctx_.plain(kRegBypass) * 19 + ctx_.tele(kTCapEnd) * 23 + ctx_.plain(kRef) * 29;
        k += static_cast<double>(reinterpret_cast<uintptr_t>(oc.get()) % 100003) + static_cast<double>(reinterpret_cast<uintptr_t>(rc.get()) % 100019) * 3 +
             static_cast<double>(reinterpret_cast<uintptr_t>(rd.get()) % 100043) * 7;
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        const auto oc = own(), rc = ref();
        const View v = view(oc.get(), rc.get());
        e.consumed = true;
        if (e.clickCount == 2) {
            // double-click: no region
            ctx_.setPlain(kRegA, 0.0);
            ctx_.setPlain(kRegB, 0.0);
            return;
        }
        drag_ = true;
        v_ = v;
        a_ = std::max(0.0, tOf(v, e.mousePosition.x));
        ctx_.beginEdit(kRegA);
        ctx_.beginEdit(kRegB);
        ctx_.performEdit(kRegA, ctx_.info().params[kRegA].toNorm(a_));
        ctx_.performEdit(kRegB, ctx_.info().params[kRegB].toNorm(a_));
        invalid();
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (!drag_) return;
        const double b = std::max(0.0, tOf(v_, e.mousePosition.x));
        ctx_.performEdit(kRegA, ctx_.info().params[kRegA].toNorm(std::min(a_, b)));
        ctx_.performEdit(kRegB, ctx_.info().params[kRegB].toNorm(std::max(a_, b)));
        invalid();
        e.consumed = true;
    }
    void end() {
        if (!drag_) return;
        ctx_.endEdit(kRegA);
        ctx_.endEdit(kRegB);
        drag_ = false;
    }
    void onMouseUpEvent(MouseUpEvent& e) override {
        end();
        e.consumed = true;
    }
    void onMouseCancelEvent(MouseCancelEvent& e) override {
        end();
        e.consumed = true;
    }
    void onMouseWheelEvent(MouseWheelEvent& e) override {
        const double s = std::clamp(ctx_.plain(kScroll) - e.deltaY * 4.0 + e.deltaX * 4.0, 0.0, 100.0);
        ctx_.setPlain(kScroll, s);
        e.consumed = true;
    }

private:
    double key_ = -1.0, a_ = 0.0;
    bool drag_ = false;
    View v_;
};

Button* local(UiBuilder& b, const CRect& r, const std::string& text, std::function<void()> fn, CColor lit = col::cyan) {
    auto* bt = new Button(r, b.ctx, Button::Mode::Local, 0, 0.0, text, 10.0, lit);
    bt->onPress = std::move(fn);
    b.add(bt);
    return bt;
}

// several lines of live text (a readout per line)
void lines(UiBuilder& b, const CRect& r, int n, std::function<std::vector<std::string>(UiContext&)> fn, double size, CColor c) {
    const double h = r.getHeight() / n;
    for (int i = 0; i < n; ++i)
        b.readout(CRect(r.left, r.top + i * h, r.right, r.top + (i + 1) * h), [fn, i](UiContext& u) {
            const auto l = fn(u);
            return i < static_cast<int>(l.size()) ? l[static_cast<std::size_t>(i)] : std::string();
        }, size, c, false);
}

void buildUi(UiBuilder& b) {
    b.height(1430);
    const double Y1 = b.y1();
    b.title("HEM STACKLOCK", "VOCAL STACK ALIGNMENT", "DOUBLES, HARMONIES, AD-LIBS LOCKED TO THE LEAD");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka, kcb;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    kcb = kc;
    kcb.bipolar = true;
    KnobStyle kab = ka;
    kab.bipolar = true;
    UiContext& u = b.ctx;
    const double T = 298;

    // ================= header: status, CAPTURE ALL, BYPASS
    b.action(kActCaptureAll, CRect(120, T, 280, T + 34), "CAPTURE ALL", 12.0, kRed);
    b.readout(CRect(292, T, 660, T + 34), [](UiContext& c) {
        const int st = static_cast<int>(std::lround(c.tele(kTState)));
        if (c.tele(kTBusy) > 0.5f) {
            char b2[48];
            std::snprintf(b2, sizeof b2, "ALIGNING  %d %%", static_cast<int>(c.tele(kTProgress) * 100.0f));
            return std::string(b2);
        }
        if (st == kCapRecording) return std::string("CAPTURING");
        if (st == kCapAnalysing) return std::string("ANALYSING");
        if (c.plain(kRef) > 0.5) return std::string(st == kCapReady ? "REFERENCE READY" : "REFERENCE  -  CAPTURE IT");
        if (st != kCapReady) return std::string("WAITING FOR CAPTURE");
        const int w = static_cast<int>(c.tele(kTWarn));
        if (w & kWarnNoRef) return std::string("NO REFERENCE IN GROUP");
        if (w & kWarnRefNoCapture) return std::string("REFERENCE NOT CAPTURED");
        return std::string("SYNC READY");
    }, 14.0, kGreen);
    b.readout(CRect(672, T, 900, T + 34), [](UiContext&) {
        return "TRACKS " + std::to_string(Registry::get().countTracks()) + " / " + std::to_string(kMaxTracks);
    }, 12.0, col::cyan);
    b.readout(CRect(912, T, 1140, T + 34), [](UiContext&) {
        return "REFERENCES " + std::to_string(Registry::get().countRefs()) + " / " + std::to_string(kRefGroups);
    }, 12.0, col::amber);
    b.readout(CRect(1152, T, 1420, T + 34), [](UiContext& c) {
        char t[64];
        const double s = c.tele(kTPlaySec);
        const int m = static_cast<int>(s / 60.0);
        std::snprintf(t, sizeof t, "%s %d:%06.3f", c.tele(kTPlaying) > 0.5f ? "PLAY" : "STOP", m, s - m * 60.0);
        return std::string(t);
    }, 12.0, col::cyan);
    b.toggle(kBypass, CRect(1432, T, 1558, T + 34), "BYPASS", 12.0, col::amber);

    // ================= track list | timeline
    const double A = T + 46, A2 = A + 420;
    b.panel(CRect(120, A, 560, A2), "TRACKS", col::cyan, 14.0);
    b.selector(kBank, CRect(410, A + 6, 550, A + 26), 2, 3.0, 9.0, col::cyan);
    b.label(CRect(130, A + 30, 550, A + 44), "REF          NAME / STATE                 CAP    S      M         LVL", 8.5, col::dim, kLeftText);
    b.add(new TrackList(CRect(128, A + 48, 552, A2 - 8), u));

    b.panel(CRect(570, A, 1558, A2), "TIMELINE", col::cyan, 14.0);
    const double tb = A + 30;
    b.toggle(kMarkers, CRect(580, tb, 660, tb + 26), "MARKERS", 9.5, col::gold);
    b.toggle(kOverlay, CRect(666, tb, 746, tb + 26), "OVERLAY", 9.5, col::amber);
    b.action(kActSplit, CRect(752, tb, 822, tb + 26), "SPLIT", 9.5, col::amber);
    b.toggle(kSkipRef, CRect(828, tb, 918, tb + 26), "SKIP REF", 9.5, col::cyan);
    b.toggle(kRegBypass, CRect(924, tb, 1044, tb + 26), "BYPASS REGION", 9.0, col::amber);
    local(b, CRect(1054, tb, 1094, tb + 26), "-", [&u] { u.setPlain(kZoom, std::max(1.0, u.plain(kZoom) / 2.0)); });
    b.valueBox(kZoom, CRect(1096, tb, 1150, tb + 26), 9.5);
    local(b, CRect(1152, tb, 1192, tb + 26), "+", [&u] { u.setPlain(kZoom, std::min(64.0, u.plain(kZoom) * 2.0)); });
    local(b, CRect(1198, tb, 1248, tb + 26), "FIT", [&u] {
        u.setPlain(kZoom, 1.0);
        u.setPlain(kScroll, 0.0);
    });
    b.label(CRect(1256, tb - 14, 1548, tb), "RESOLUTION", 9.0, col::label);
    b.selector(kResolution, CRect(1256, tb, 1548, tb + 26), 3, 3.0, 9.5, col::cyan);
    b.add(new Timeline(CRect(580, tb + 34, 1548, A2 - 40), u));
    b.label(CRect(580, A2 - 36, 640, A2 - 22), "SCROLL", 8.5, col::label, kLeftText);
    FaderStyle hs;
    hs.horizontal = true;
    hs.glow = col::cyan;
    b.fader(kScroll, CRect(640, A2 - 36, 1300, A2 - 18), hs);
    b.readout(CRect(1310, A2 - 38, 1548, A2 - 16), [](UiContext& c) {
        const double a = c.plain(kRegA), bb = c.plain(kRegB);
        if (bb <= a + 0.005) return std::string("no region (drag on the timeline)");
        char t[64];
        std::snprintf(t, sizeof t, "REGION %.2f - %.2f s", a, bb);
        return std::string(t);
    }, 9.0, col::amber, false);

    // ================= GLOBAL ALIGN | TRACK | SELECTED REGION | SETTINGS
    const double C = A2 + 12, C2 = C + 470;
    b.panel(CRect(120, C, 400, C2), "GLOBAL ALIGN", col::cyan, 14.0);
    b.label(CRect(130, C + 32, 390, C + 46), "TIME", 11.0, col::cyan, kCenterText, true);
    b.toggle(kTimeOn, CRect(150, C + 52, 230, C + 78), "ON", 10.0, col::cyan);
    b.knob(kTimeLock, 320, C + 110, 64, "LOCK", kc, true, "0", "100");
    b.label(CRect(130, C + 186, 390, C + 200), "PITCH", 11.0, col::amber, kCenterText, true);
    b.toggle(kPitchOn, CRect(150, C + 206, 230, C + 232), "ON", 10.0, col::amber);
    b.knob(kPitchLock, 320, C + 264, 64, "LOCK", ka, true, "0", "100");
    b.label(CRect(130, C + 340, 390, C + 354), "GLOBAL LINK", 10.0, col::label);
    b.toggle(kLink, CRect(190, C + 358, 330, C + 386), "LINK", 11.0, col::cyan);
    b.beginPage(kTooltips, 1);
    b.label(CRect(130, C + 396, 390, C + 410), "LOCK = how far each take is pulled", 8.5, col::dim);
    b.label(CRect(130, C + 410, 390, C + 424), "onto its reference. LINK shares these", 8.5, col::dim);
    b.label(CRect(130, C + 424, 390, C + 438), "settings with every linked track.", 8.5, col::dim);
    b.endPage();

    b.panel(CRect(410, C, 880, C2), "TRACK", col::cyan, 14.0);
    b.stepper(kName, CRect(420, C + 30, 640, C + 60), 12.0);
    b.toggle(kRef, CRect(650, C + 30, 720, C + 60), "REF", 11.0, col::amber);
    b.toggle(kCap, CRect(726, C + 30, 796, C + 60), "CAP", 11.0, kRed);
    b.toggle(kSolo, CRect(802, C + 30, 836, C + 60), "S", 11.0, col::amber);
    b.toggle(kMute, CRect(840, C + 30, 872, C + 60), "M", 11.0, kRed);
    b.label(CRect(420, C + 68, 640, C + 82), "REF GROUP", 9.5, col::label);
    b.selector(kRefGroup, CRect(420, C + 84, 640, C + 110), 4, 3.0, 11.0, col::amber);
    b.label(CRect(650, C + 68, 872, C + 82), "NOISE FILTER", 9.5, col::label);
    b.selector(kNoise, CRect(650, C + 84, 872, C + 110), 3, 3.0, 10.0, col::cyan);
    b.label(CRect(420, C + 120, 640, C + 134), "TIME MODE", 9.5, col::label);
    b.selector(kTimeMode, CRect(420, C + 136, 640, C + 162), 2, 3.0, 9.5, col::cyan);
    b.label(CRect(650, C + 120, 872, C + 134), "PITCH MODE", 9.5, col::label);
    b.selector(kPitchMode, CRect(650, C + 136, 872, C + 162), 2, 3.0, 9.5, col::amber);
    b.knob(kTranspose, 480, C + 236, 56, "TRANSPOSE", kab, true, "-12", "+12");
    b.knob(kFormant, 600, C + 236, 56, "FORMANT", kcb, true, "-12", "+12");
    b.knob(kFine, 720, C + 236, 56, "FINE", kab, true, "-100", "+100");
    b.knob(kLvl, 480, C + 370, 56, "LVL", kc, true, "-INF", "+12");
    MeterStyle om;
    om.dbMin = -48.0;
    om.dbMax = 6.0;
    om.segments = 20;
    b.meter(kTOutL, CRect(830, C + 196, 842, C + 430), om);
    b.meter(kTOutR, CRect(846, C + 196, 858, C + 430), om);
    b.label(CRect(812, C + 176, 876, C + 190), "OUT", 9.0, col::label);
    lines(b, CRect(560, C + 330, 800, C + 420), 3, [](UiContext& c) {
        std::vector<std::string> l(3);
        char t[64];
        if (c.plain(kRef) > 0.5) return std::vector<std::string>{"this track is the reference", "of its group: it plays", "untouched"};
        std::snprintf(t, sizeof t, "stack interval %+d st", static_cast<int>(c.tele(kTInterval)));
        l[0] = t;
        std::snprintf(t, sizeof t, "mean time move %.1f ms", c.tele(kTShiftMs));
        l[1] = t;
        std::snprintf(t, sizeof t, "mean pitch fix %.0f cents", c.tele(kTCorrCents));
        l[2] = t;
        return l;
    }, 9.5, col::cyan);

    b.panel(CRect(890, C, 1250, C2), "SELECTED REGION", col::amber, 14.0);
    b.knob(kRegTime, 960, C + 90, 54, "TIME", kc, true, "0", "100");
    b.knob(kRegPitch, 1070, C + 90, 54, "PITCH", ka, true, "0", "100");
    b.label(CRect(1120, C + 36, 1240, C + 50), "TIME MODE", 9.0, col::label);
    b.selector(kRegTimeMode, CRect(1130, C + 52, 1240, C + 110), 1, 3.0, 9.0, col::cyan);
    b.knob(kRegTranspose, 960, C + 224, 50, "TRANSPOSE", kab, true, "-12", "+12");
    b.knob(kRegFormant, 1070, C + 224, 50, "FORMANT", kcb, true, "-12", "+12");
    b.knob(kRegFine, 1180, C + 224, 50, "FINE", kab, true, "-100", "+100");
    b.toggle(kRegLinkPlay, CRect(910, C + 318, 1090, C + 346), "LINK TO PLAYHEAD", 10.0, col::amber);
    local(b, CRect(1100, C + 318, 1240, C + 346), "CLEAR REGION", [&u] {
        u.setPlain(kRegA, 0.0);
        u.setPlain(kRegB, 0.0);
    }, col::amber);
    b.valueBox(kRegA, CRect(910, C + 360, 1070, C + 386), 10.0, col::amber);
    b.valueBox(kRegB, CRect(1080, C + 360, 1240, C + 386), 10.0, col::amber);
    b.beginPage(kTooltips, 1);
    b.label(CRect(900, C + 396, 1240, C + 410), "Inside the region these settings replace the track's.", 8.5, col::dim);
    b.label(CRect(900, C + 410, 1240, C + 424), "SPLIT marks it at the playhead; LINK TO PLAYHEAD picks", 8.5, col::dim);
    b.label(CRect(900, C + 424, 1240, C + 438), "the phrase being played. Double-click the timeline = none.", 8.5, col::dim);
    b.endPage();

    b.panel(CRect(1260, C, 1558, C2), "SETTINGS", col::cyan, 14.0);
    b.toggle(kAutoScroll, CRect(1272, C + 32, 1406, C + 58), "AUTO SCROLL", 9.5, col::cyan);
    b.toggle(kTooltips, CRect(1412, C + 32, 1548, C + 58), "TOOLTIPS", 9.5, col::cyan);
    b.label(CRect(1272, C + 66, 1548, C + 80), "STEREO MODE", 9.5, col::label);
    b.selector(kStereo, CRect(1272, C + 82, 1548, C + 108), 3, 3.0, 9.5, col::cyan);
    b.label(CRect(1272, C + 116, 1548, C + 130), "SOLO MODE", 9.5, col::label);
    b.selector(kSoloMode, CRect(1272, C + 132, 1548, C + 158), 2, 3.0, 9.5, col::amber);
    b.toggle(kWarnings, CRect(1272, C + 168, 1406, C + 194), "WARNINGS", 9.5, col::amber);
    b.action(kActExport, CRect(1272, C + 204, 1548, C + 230), "EXPORT CAPTURE", 10.0, col::cyan);
    b.action(kActClearCapture, CRect(1272, C + 238, 1548, C + 264), "CLEAR CAPTURE", 10.0, kRed);
    b.action(kActClearCache, CRect(1272, C + 272, 1548, C + 298), "CLEAR CACHE", 10.0, col::amber);
    local(b, CRect(1272, C + 306, 1548, C + 332), "SHORTCUTS", [&u] { u.helpShown = !u.helpShown; });
    b.readout(CRect(1272, C + 340, 1548, C + 362), [](UiContext& c) {
        const int ok = static_cast<int>(c.tele(kTExportOk)), bad = static_cast<int>(c.tele(kTExportFail));
        if (bad > 0 && ok == 0) return std::string("export: nothing captured yet");
        if (ok > 0) return "exported " + std::to_string(ok) + " to Documents/HEM StackLock";
        return std::string("exports go to Documents/HEM StackLock");
    }, 8.5, col::dim, false);
    b.beginPage(kWarnings, 1);
    lines(b, CRect(1272, C + 368, 1548, C + 458), 4, [](UiContext& c) {
        const int w = static_cast<int>(c.tele(kTWarn));
        std::vector<std::string> l;
        if (w & kWarnNoTransport) l.push_back("host sends no song position");
        if ((w & kWarnNoRef) && c.plain(kRef) < 0.5) l.push_back("no REF track in this group");
        if (w & kWarnRefNoCapture) l.push_back("the reference isn't captured");
        if (w & kWarnDropouts) l.push_back("capture missed samples: redo it");
        if (w & kWarnFull) l.push_back("capture is full (10 minutes)");
        if (l.empty()) l.push_back("no warnings");
        return l;
    }, 9.0, kRed);
    b.endPage();

    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::stacklock

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM StackLock";
        i.category = "Fx|Pitch Shift";
        const uint32_t p[4] = {0x48454D52, 0x53544C4B, 0x2B7D40E9, 0x00000001}, c[4] = {0x48454D52, 0x53544C4B, 0x2B7D40E9, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::stacklock::params();
        i.presets = hem::stacklock::presets();
        i.makeEngine = [] { return std::make_unique<hem::stacklock::StackLockEngine>(); };
        i.buildUi = &hem::stacklock::buildUi;
        i.help = {
            "STACKLOCK  -  put one on EVERY vocal track: lead, doubles, harmonies, ad-libs. They all show in the TRACKS list.",
            "1. On the lead press REF (one reference per REF GROUP A-D; e.g. A = lead stack, B = ad-lib stack). Give each track its group.",
            "2. Press CAPTURE ALL (or CAP on single tracks), play the song section once, stop. Every track is captured against the song position.",
            "3. Each track is analysed and locked to its reference: TIME LOCK pulls the timing, PITCH LOCK the tuning (harmonies keep their interval).",
            "While the song plays over a captured part, the aligned take plays instead of the original. Edited a take? CAP it again.",
            "TIME MODE A = tight, B = loose. PITCH MODE NATURAL keeps each singer's own vibrato, VIBRATO follows the reference's.",
            "Drag on the TIMELINE for a region (or SPLIT twice at the playhead): its own TIME / PITCH / TRANSPOSE / FORMANT / FINE, or BYPASS REGION.",
            "SKIP REF = leave a take alone where the reference is silent. NOISE FILTER lowers the take's own noise floor between words.",
            "EXPORT CAPTURE writes the aligned take to Documents/HEM StackLock. Captures are not saved with the project: capture again after reopening.",
            "Shortcuts: double-click timeline = no region, wheel = scroll, double-click a knob = default, LVL in the list drags left / right.",
        };
        using namespace hem::stacklock;
        i.testSetup = {{kLvl, -3.0}, {kLink, 0.0}};
        // everything but LVL and MUTE acts on captured takes only (the generic test has no song position):
        // stacklock_align_time / _pitch / _harmony / _region / _modes / _linked prove those controls
        i.testSkip = {kName, kRef, kRefGroup, kCap, kSolo, kTimeOn, kTimeLock, kPitchOn, kPitchLock, kLink, kResolution, kStereo, kSoloMode,
                      kTimeMode, kPitchMode, kTranspose, kFormant, kFine, kNoise, kRegA, kRegB, kRegTime, kRegPitch, kRegTimeMode, kRegTranspose,
                      kRegFormant, kRegFine, kRegLinkPlay, kRegBypass, kSkipRef, kMarkers, kOverlay, kZoom, kScroll, kAutoScroll, kTooltips,
                      kWarnings, kBank};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM StackLock", 0x48454D52, 0x53544C4B, 0x2B7D40E9, 0x00000001, 0x48454D52, 0x53544C4B, 0x2B7D40E9, 0x00000002,
                 "Fx|Pitch Shift")
