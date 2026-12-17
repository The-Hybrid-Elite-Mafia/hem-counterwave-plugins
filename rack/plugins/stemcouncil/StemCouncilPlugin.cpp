// HEM StemCouncil - plugin definition: ids, faceplate (Plate Vault "HEM STEMCOUNCIL"), strip row of every linked
// instance, help page.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackFactory.h"
#include "RackUi.h"
#include "vstgui/lib/events.h"
#include "StemCouncilEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::stemcouncil {
namespace {

// ------------------------------------------------------------------ strip row: every StemCouncil in the session
class StripRow : public RackView {
public:
    StripRow(const CRect& r, UiContext& c) : RackView(r, c) {}

    int ownSlot() const { return static_cast<int>(std::lround(ctx_.tele(kTSlot))); }
    // slots shown left to right
    std::vector<int> shown(int& count) const {
        auto& R = Registry::get();
        const int view = static_cast<int>(std::lround(ctx_.plain(kView)));
        std::vector<int> v;
        if (view == kViewExpanded) {
            for (int ch = 1; ch <= kMaxChannels; ++ch) v.push_back(R.slotOfChannel(ch));
        } else if (view == kViewGroup) {
            const int g = static_cast<int>(std::lround(ctx_.plain(kGroup)));
            for (int ch = 1; ch <= kMaxChannels && static_cast<int>(v.size()) < 8; ++ch) {
                const int s = R.slotOfChannel(ch);
                if (s >= 0 && g > 0 && R.slots[static_cast<std::size_t>(s)].group.load() == g) v.push_back(s);
            }
            while (v.size() < 8) v.push_back(-1);
        } else {
            const int base = static_cast<int>(std::lround(ctx_.plain(kBank))) * 8;
            for (int k = 1; k <= 8; ++k) v.push_back(R.slotOfChannel(base + k));
        }
        count = static_cast<int>(v.size());
        return v;
    }
    CRect stripRect(int k, int n) const {
        const CRect r = getViewSize();
        const double w = r.getWidth() / n;
        return CRect(r.left + k * w + 3, r.top, r.left + (k + 1) * w - 3, r.bottom);
    }
    struct Parts {
        CRect head, chips, pan, fader, meter, value, mute, solo;
    };
    Parts parts(const CRect& s) const {
        Parts p;
        const double w = s.getWidth();
        p.head = CRect(s.left, s.top, s.right, s.top + 26);
        p.chips = CRect(s.left + 4, s.top + 30, s.right - 4, s.top + 48);
        const double pc = std::min(36.0, w * 0.4);
        p.pan = CRect(s.left + 8, s.top + 58, s.left + 8 + pc, s.top + 58 + pc);
        p.fader = CRect(s.left + w * 0.5 - 10, s.top + 58, s.left + w * 0.5 + 10, s.bottom - 66);
        p.meter = CRect(s.right - 18, s.top + 58, s.right - 8, s.bottom - 66);
        p.value = CRect(s.left + 4, s.bottom - 60, s.right - 4, s.bottom - 38);
        p.mute = CRect(s.left + 6, s.bottom - 32, s.left + w * 0.5 - 3, s.bottom - 8);
        p.solo = CRect(s.left + w * 0.5 + 3, s.bottom - 32, s.right - 6, s.bottom - 8);
        return p;
    }
    static double faderY(const CRect& f, double db) { return f.bottom - (std::clamp(db, -60.0, 12.0) + 60.0) / 72.0 * f.getHeight(); }
    static double faderDb(const CRect& f, double y) { return std::clamp(-60.0 + (f.bottom - y) / f.getHeight() * 72.0, -60.0, 12.0); }

    void draw(CDrawContext* c) override {
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        auto& R = Registry::get();
        int n = 0;
        const auto v = shown(n);
        const int own = ownSlot();
        const bool any = R.anySolo();
        for (int k = 0; k < n; ++k) {
            const CRect s = stripRect(k, n);
            const int sl = v[static_cast<std::size_t>(k)];
            recess(c, s, 6.0, sl == own && sl >= 0, col::cyan);
            const Parts p = parts(s);
            if (sl < 0) {
                plainText(c, p.head, "-", 12.0, col::dim);
                continue;
            }
            const auto& S = R.slots[static_cast<std::size_t>(sl)];
            const int nm = std::clamp(S.name.load(), 0, kNumNames - 1);
            char h[48];
            std::snprintf(h, sizeof h, "%d %s", S.channel.load(), channelNames()[static_cast<std::size_t>(nm)].c_str());
            glowText(c, p.head, h, n > 8 ? 9.0 : 11.5, S.group.load() > 0 ? col::amber : col::cyan);
            // stage chips IN / EQ / DYN
            const char* cn[3] = {"IN", "EQ", "DYN"};
            const int chips = S.chips.load();
            for (int i = 0; i < 3; ++i) {
                const double cw = p.chips.getWidth() / 3.0;
                const CRect cr(p.chips.left + i * cw + 1, p.chips.top, p.chips.left + (i + 1) * cw - 1, p.chips.bottom);
                recess(c, cr, 3.0, (chips >> i) & 1, i == 1 ? col::amber : col::cyan);
                plainText(c, cr, cn[i], 8.5, (chips >> i) & 1 ? CColor(240, 244, 250, 255) : col::dim);
            }
            // pan dial
            const double pan = S.pan.load() / 100.0;
            c->setFrameColor(CColor(70, 80, 96, 255));
            c->setLineWidth(2.0);
            c->drawEllipse(p.pan, kDrawStroked);
            const CPoint ce = p.pan.getCenter();
            const double ang = (-135.0 + (pan + 1.0) * 135.0) * 3.14159265 / 180.0, rr = p.pan.getWidth() / 2 - 3;
            c->setFrameColor(col::cyan);
            c->drawLine(ce, CPoint(ce.x + std::sin(ang) * rr, ce.y - std::cos(ang) * rr));
            // fader + meter
            recess(c, p.fader, 3.0);
            const double fy = faderY(p.fader, S.fader.load());
            c->setFillColor(CColor(190, 196, 206, 255));
            c->drawRect(CRect(p.fader.left - 4, fy - 6, p.fader.right + 4, fy + 6), kDrawFilled);
            c->setFillColor(col::amber);
            c->drawRect(CRect(p.fader.left - 4, fy - 1, p.fader.right + 4, fy + 1), kDrawFilled);
            recess(c, p.meter, 2.0);
            const double lv = std::max(S.outL.load(), S.outR.load());
            const double mt = std::clamp((lv + 48.0) / 60.0, 0.0, 1.0);
            c->setFillColor(lv > 0.0 ? CColor(255, 60, 60, 255) : col::cyan);
            c->drawRect(CRect(p.meter.left + 2, p.meter.bottom - mt * p.meter.getHeight(), p.meter.right - 2, p.meter.bottom), kDrawFilled);
            char vb[24];
            const double fd = S.fader.load();
            if (fd <= -60.0 + 1e-6) std::snprintf(vb, sizeof vb, "-INF");
            else std::snprintf(vb, sizeof vb, "%+.1f dB", fd);
            recess(c, p.value, 3.0);
            plainText(c, p.value, vb, 10.0, col::cyan);
            const bool mu = S.mute.load(), so = S.solo.load(), implied = any && !so;
            recess(c, p.mute, 3.0, mu || implied, CColor(255, 60, 60, 255));
            plainText(c, p.mute, "M", 11.0, mu ? CColor(240, 244, 250, 255) : implied ? CColor(255, 120, 120, 255) : col::dim);
            recess(c, p.solo, 3.0, so, col::amber);
            plainText(c, p.solo, "S", 11.0, so ? CColor(240, 244, 250, 255) : col::dim);
        }
        setDirty(false);
    }
    bool tick() override {
        auto& R = Registry::get();
        double k = ctx_.plain(kView) * 7 + ctx_.plain(kBank) * 3 + ctx_.tele(kTSlot);
        for (int i = 0; i < Registry::kSlots; ++i) {
            const auto& S = R.slots[static_cast<std::size_t>(i)];
            if (!S.active()) continue;
            k += (i + 1) * (S.fader.load() * 1.3 + S.pan.load() * 0.7 + S.mute.load() * 11 + S.solo.load() * 13 + S.channel.load() * 17 +
                            S.name.load() * 19 + S.group.load() * 23 + S.chips.load() * 29 + std::round(S.outL.load()) + std::round(S.outR.load()));
        }
        if (k == key_) return false;
        key_ = k;
        return true;
    }
    // edits: own channel through its parameters (automation-safe), other channels through their requests
    void setFader(int sl, double db) {
        auto& R = Registry::get();
        auto& S = R.slots[static_cast<std::size_t>(sl)];
        const double delta = db - S.fader.load();
        if (sl == ownSlot()) ctx_.performEdit(kFader, ctx_.info().params[kFader].toNorm(db));
        else S.reqFader.post(static_cast<float>(db));
        S.fader.store(static_cast<float>(db));
        R.linkedFaderMove(sl, delta);
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        auto& R = Registry::get();
        int n = 0;
        const auto v = shown(n);
        for (int k = 0; k < n; ++k) {
            const int sl = v[static_cast<std::size_t>(k)];
            if (sl < 0) continue;
            const CRect s = stripRect(k, n);
            if (!s.pointInside(e.mousePosition)) continue;
            const Parts p = parts(s);
            auto& S = R.slots[static_cast<std::size_t>(sl)];
            const bool own = sl == ownSlot();
            e.consumed = true;
            if (p.mute.pointInside(e.mousePosition)) {
                const bool nv = !S.mute.load();
                if (own) ctx_.setPlain(kMute, nv ? 1.0 : 0.0);
                else S.reqMute.post(nv ? 1.0f : 0.0f);
                S.mute.store(nv);
            } else if (p.solo.pointInside(e.mousePosition)) {
                const bool nv = !S.solo.load();
                if (own) ctx_.setPlain(kSolo, nv ? 1.0 : 0.0);
                else S.reqSolo.post(nv ? 1.0f : 0.0f);
                S.solo.store(nv);
            } else if (CRect(p.fader).extend(10, 8).pointInside(e.mousePosition)) {
                drag_ = sl;
                mode_ = 1;
                if (own) ctx_.beginEdit(kFader);
                if (e.clickCount == 2) setFader(sl, 0.0);
                else setFader(sl, faderDb(p.fader, e.mousePosition.y));
                fr_ = p.fader;
            } else if (CRect(p.pan).extend(4, 4).pointInside(e.mousePosition)) {
                drag_ = sl;
                mode_ = 2;
                y0_ = e.mousePosition.y;
                pan0_ = e.clickCount == 2 ? 0.0 : S.pan.load();
                if (own) ctx_.beginEdit(kPan);
                setPan(sl, pan0_);
            }
            invalid();
            return;
        }
    }
    void setPan(int sl, double v) {
        auto& S = Registry::get().slots[static_cast<std::size_t>(sl)];
        v = std::clamp(v, -100.0, 100.0);
        if (sl == ownSlot()) ctx_.performEdit(kPan, ctx_.info().params[kPan].toNorm(v));
        else S.reqPan.post(static_cast<float>(v));
        S.pan.store(static_cast<float>(v));
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (drag_ < 0) return;
        if (mode_ == 1) setFader(drag_, faderDb(fr_, e.mousePosition.y));
        else setPan(drag_, pan0_ + (y0_ - e.mousePosition.y) * 1.5);
        invalid();
        e.consumed = true;
    }
    void end() {
        if (drag_ >= 0 && drag_ == ownSlot()) ctx_.endEdit(mode_ == 1 ? kFader : kPan);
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
    double key_ = -1.0, y0_ = 0.0, pan0_ = 0.0;
    int drag_ = -1, mode_ = 0;
    CRect fr_;
};

void buildUi(UiBuilder& b) {
    b.height(1700);
    const double Y1 = b.y1();
    b.title("HEM STEMCOUNCIL", "MULTITRACK CHANNEL CONTROL", "ONE CHANNEL PER STEM  -  EVERY STEM ON ONE STRIP ROW");
    b.toolBar(CRect(262, 246, 1416, 286));
    KnobStyle kc, ka;
    kc.arc = col::cyan;
    ka.arc = col::amber;
    KnobStyle kcb = kc, kab = ka;
    kcb.bipolar = true;
    kab.bipolar = true;
    const double T = 298;
    const CColor red(255, 90, 90, 255);

    // ================= group / order / bank / view
    b.label(CRect(120, T - 4, 420, T + 10), "GROUP", 10.0, col::label);
    b.selector(kGroupSel, CRect(120, T + 10, 420, T + 38), 8, 3.0, 11.0, col::amber);
    b.action(1, CRect(430, T + 10, 510, T + 38), "ASSIGN", 10.0, col::amber);
    b.action(3, CRect(516, T + 10, 596, T + 38), "RENAME", 10.0, col::amber);
    b.toggle(kGroupLock, CRect(602, T + 10, 682, T + 38), "LOCK", 10.0, col::amber);
    b.action(2, CRect(688, T + 10, 768, T + 38), "CLEAR", 10.0, red);
    b.readout(CRect(430, T - 6, 768, T + 8), [](UiContext& u) {
        const int g = static_cast<int>(std::lround(u.plain(kGroup)));
        if (g == 0) return std::string("this channel: no group");
        return "this channel: group " + std::to_string(g) + "  " + u.text(kGroupName) + (u.plain(kGroupLock) > 0.5 ? "  (LOCKED)" : "");
    }, 9.0, col::dim, false);
    b.label(CRect(780, T - 4, 900, T + 10), "TRACK ORDER", 10.0, col::label);
    b.action(4, CRect(780, T + 10, 836, T + 38), "UP", 10.0, col::cyan);
    b.action(5, CRect(842, T + 10, 900, T + 38), "DOWN", 10.0, col::cyan);
    b.label(CRect(912, T - 4, 1120, T + 10), "BANK", 10.0, col::label);
    b.selector(kBank, CRect(912, T + 10, 1120, T + 38), 2, 4.0, 11.0, col::cyan);
    b.label(CRect(1132, T - 4, 1558, T + 10), "VIEW", 10.0, col::label);
    b.selector(kView, CRect(1132, T + 10, 1558, T + 38), 3, 4.0, 11.0, col::cyan);

    // ================= channel bar + signal-flow chips
    const double Cb = T + 50;
    b.label(CRect(120, Cb + 6, 200, Cb + 26), "CHANNEL", 11.0, col::label, kLeftText);
    b.stepper(kChannel, CRect(196, Cb, 300, Cb + 32), 14.0);
    b.stepper(kName, CRect(308, Cb, 520, Cb + 32), 13.0);
    const int chips[5] = {kInOn, kEqOn, kDynOn, kInsOn, kOutOn};
    const char* chipN[5] = {"INPUT", "EQ", "DYNAMICS", "INSERT", "OUTPUT"};
    const CColor chipC[5] = {col::cyan, col::amber, CColor(60, 220, 140, 255), CColor(200, 90, 255, 255), col::cyan};
    for (int i = 0; i < 5; ++i) {
        const double x0 = 540 + i * 204;
        b.toggle(chips[i], CRect(x0, Cb, x0 + 170, Cb + 32), chipN[i], 12.0, chipC[i]);
        if (i < 4) b.label(CRect(x0 + 170, Cb + 4, x0 + 204, Cb + 28), ">", 16.0, col::dim);
    }

    // ================= INPUT | EQ | DYNAMICS | INSERT / STEREO / LINK
    const double C = Cb + 46, C2 = C + 440;
    b.panel(CRect(120, C, 330, C2), "INPUT", col::cyan, 14.0);
    b.selector(kInType, CRect(130, C + 30, 320, C + 56), 3, 3.0, 10.0, col::cyan);
    b.knob(kTrim, 180, C + 120, 60, "TRIM", kcb, true, "-24", "+24");
    b.label(CRect(232, C + 66, 296, C + 80), "NOISE", 9.5, col::label);
    b.toggle(kNoise, CRect(232, C + 82, 296, C + 104), "ON", 10.0, col::cyan);
    b.selector(kHumHz, CRect(232, C + 108, 296, C + 152), 1, 2.0, 9.0, col::cyan);
    b.label(CRect(232, C + 158, 296, C + 172), "POLARITY", 9.0, col::label);
    b.toggle(kPolarity, CRect(232, C + 174, 296, C + 196), "INVERT", 9.5, col::amber);
    b.label(CRect(130, C + 196, 230, C + 210), "PAD", 9.5, col::label);
    b.toggle(kPad, CRect(140, C + 212, 220, C + 236), "-20 dB", 10.0, col::amber);
    b.knob(kHpf, 175, C + 310, 52, "HPF", kc, true, "OFF", "20k");
    b.knob(kLpf, 275, C + 310, 52, "LPF", kc, true, "20", "OFF");
    MeterStyle im;
    im.dbMin = -48.0;
    im.dbMax = 6.0;
    im.segments = 18;
    b.meter(kTInL, CRect(304, C + 66, 312, C + 236), im);
    b.meter(kTInR, CRect(314, C + 66, 322, C + 236), im);

    b.panel(CRect(340, C, 760, C2), "EQ", col::amber, 14.0);
    b.toggle(kEqSolo, CRect(680, C + 6, 750, C + 28), "SOLO", 10.0, col::amber);
    const char* bn[4] = {"LF", "LMF", "HMF", "HF"};
    const CColor bc[4] = {CColor(255, 90, 90, 255), CColor(255, 196, 60, 255), CColor(60, 220, 140, 255), CColor(60, 170, 255, 255)};
    const int gp[4] = {kLfGain, kLmfGain, kHmfGain, kHfGain}, fp[4] = {kLfFreq, kLmfFreq, kHmfFreq, kHfFreq}, qp[4] = {kLfQ, kLmfQ, kHmfQ, kHfQ};
    const char* fmin[4] = {"20", "100", "500", "1k"};
    const char* fmax[4] = {"500", "2k", "10k", "20k"};
    for (int k = 0; k < 4; ++k) {
        const double cx = 395 + k * 105;
        KnobStyle s, sb;
        s.arc = bc[k];
        sb = s;
        sb.bipolar = true;
        b.label(CRect(cx - 48, C + 32, cx + 48, C + 50), bn[k], 13.0, bc[k], kCenterText, true);
        if (k == 0) b.selector(kLfType, CRect(cx - 46, C + 54, cx + 46, C + 76), 2, 2.0, 9.0, bc[k]);
        else if (k == 3) b.selector(kHfType, CRect(cx - 46, C + 54, cx + 46, C + 76), 2, 2.0, 9.0, bc[k]);
        else b.label(CRect(cx - 46, C + 56, cx + 46, C + 74), "BELL", 10.0, col::dim);
        b.knob(gp[k], cx, C + 124, 54, "GAIN", sb, true, "-18", "+18");
        b.knob(fp[k], cx, C + 248, 54, "FREQ", s, true, fmin[k], fmax[k]);
        b.knob(qp[k], cx, C + 372, 54, "Q", s, true, "0.1", "10");
    }

    const CColor green(60, 220, 140, 255);
    b.panel(CRect(770, C, 1220, C2), "DYNAMICS", green, 14.0);
    b.selector(kCompType, CRect(780, C + 30, 1080, C + 54), 3, 3.0, 10.0, green);
    b.toggle(kFastAttack, CRect(1090, C + 30, 1180, C + 54), "FAST ATTACK", 9.0, CColor(255, 60, 60, 255));
    const int cp[4] = {kCompThr, kCompRatio, kCompRel, kCompMix};
    const char* cl[4] = {"THRESHOLD", "RATIO", "RELEASE", "MIX"};
    const char* c0[4] = {"-60", "1:1", "20", "0"};
    const char* c1[4] = {"0", "20:1", "2000", "100"};
    for (int i = 0; i < 4; ++i) b.knob(cp[i], 820 + i * 92, C + 112, 50, cl[i], kc, true, c0[i], c1[i]);
    MeterStyle gm;
    gm.dbMin = 0.0;
    gm.dbMax = 24.0;
    gm.reduction = true;
    b.label(CRect(1180, C + 60, 1214, C + 74), "GR", 9.5, col::label);
    b.meter(kTCompGr, CRect(1190, C + 78, 1204, C + 176), gm);
    b.selector(kGateType, CRect(780, C + 196, 1080, C + 220), 3, 3.0, 10.0, green);
    const int gtp[5] = {kGateThr, kGateRange, kGateAtt, kGateHold, kGateRel};
    const char* gl[5] = {"THRESH", "RANGE", "ATTACK", "HOLD", "RELEASE"};
    const char* g0[5] = {"OFF", "0", "0.1", "0", "20"};
    const char* g1[5] = {"0", "60", "100", "1000", "2000"};
    for (int i = 0; i < 5; ++i) b.knob(gtp[i], 812 + i * 76, C + 276, 44, gl[i], kc, true, g0[i], g1[i]);
    b.label(CRect(1180, C + 226, 1214, C + 240), "GR", 9.5, col::label);
    b.meter(kTGateGr, CRect(1190, C + 244, 1204, C + 340), [] {
        MeterStyle m;
        m.dbMin = 0.0;
        m.dbMax = 60.0;
        m.reduction = true;
        return m;
    }());
    b.toggle(kScEq, CRect(780, C + 374, 880, C + 400), "SIDECHAIN EQ", 9.0, green);
    b.toggle(kExtSc, CRect(886, C + 374, 976, C + 400), "EXT SC", 9.5, green);
    b.toggle(kGateListen, CRect(982, C + 374, 1092, C + 400), "GATE LISTEN", 9.0, col::amber);
    b.toggle(kCompListen, CRect(1098, C + 374, 1210, C + 400), "COMP LISTEN", 9.0, col::amber);
    b.label(CRect(780, C + 406, 1210, C + 422), "EXT SC keys both from the plugin's side-chain input; LISTEN plays the key", 8.5, col::dim);

    const CColor purple(200, 90, 255, 255);
    b.panel(CRect(1230, C, 1558, C + 250), "INSERT", purple, 14.0);
    b.label(CRect(1240, C + 28, 1548, C + 42), "SELECT PROCESSOR", 9.5, col::label);
    b.selector(kIns, CRect(1240, C + 44, 1548, C + 124), 3, 3.0, 9.5, purple);
    b.toggle(kInsExpand, CRect(1240, C + 130, 1330, C + 154), "EXPAND", 10.0, purple);
    b.beginPage(kInsExpand, 0);
    b.knob(kInsAmount, 1470, C + 182, 44, "AMOUNT", ka, true, "0", "100");
    b.label(CRect(1240, C + 160, 1420, C + 176), "EXPAND for TONE", 9.0, col::dim, kLeftText);
    b.endPage();
    b.beginPage(kInsExpand, 1);
    b.knob(kInsAmount, 1380, C + 182, 44, "AMOUNT", ka, true, "0", "100");
    b.knob(kInsTone, 1490, C + 182, 44, "TONE", kab, true, "-", "+");
    b.endPage();
    b.panel(CRect(1230, C + 258, 1558, C + 340), "STEREO", col::cyan, 13.0);
    b.selector(kStereo, CRect(1240, C + 288, 1548, C + 314), 3, 3.0, 10.5, col::cyan);
    b.label(CRect(1240, C + 318, 1548, C + 334), "how DYNAMICS listen: linked / L + R / M + S", 8.5, col::dim);
    b.panel(CRect(1230, C + 348, 1558, C2), "CHANNEL LINK", col::cyan, 13.0);
    b.toggle(kChanLink, CRect(1300, C + 378, 1488, C + 404), "LINK", 11.0, col::cyan);
    b.label(CRect(1240, C + 408, 1548, C + 424), "follow the group's LOCKed fader moves", 8.5, col::dim);

    // ================= MASTER | OUTPUT
    const double D = C2 + 12, D2 = D + 250;
    b.panel(CRect(120, D, 760, D2), "MASTER", col::cyan, 14.0);
    b.label(CRect(130, D + 30, 300, D + 44), "WIDTH", 9.5, col::label);
    b.selector(kWidthMode, CRect(130, D + 46, 300, D + 72), 2, 3.0, 9.5, col::cyan);
    b.knob(kPan, 370, D + 92, 62, "PAN", kcb, true, "L", "R");
    b.label(CRect(450, D + 30, 560, D + 44), "PROTECT LOWS", 9.5, col::label);
    b.toggle(kProtect, CRect(460, D + 46, 550, D + 72), "ON", 10.0, col::cyan);
    b.label(CRect(580, D + 30, 740, D + 44), "MONITOR", 9.5, col::label);
    b.selector(kMonitor, CRect(580, D + 46, 740, D + 72), 2, 3.0, 9.5, col::cyan);
    b.label(CRect(130, D + 98, 300, D + 112), "REVERSE (swap L / R)", 9.5, col::label);
    b.toggle(kReverse, CRect(170, D + 114, 260, D + 140), "REVERSE", 10.0, col::amber);
    b.knob(kCal, 500, D + 176, 52, "VU CAL", kcb, true, "-18", "+18");
    b.label(CRect(580, D + 98, 740, D + 112), "VU SOURCE", 9.5, col::label);
    b.selector(kVuSource, CRect(580, D + 114, 740, D + 140), 3, 3.0, 9.5, col::amber);

    b.panel(CRect(772, D, 1558, D2), "OUTPUT", col::cyan, 14.0);
    b.toggle(kOutLink, CRect(790, D + 30, 900, D + 56), "LINKED", 10.0, col::cyan);
    FaderStyle fs;
    fs.glow = col::cyan;
    b.fader(kOutL, CRect(800, D + 64, 836, D2 - 40), fs);
    b.fader(kOutR, CRect(860, D + 64, 896, D2 - 40), fs);
    b.valueBox(kOutL, CRect(784, D2 - 36, 850, D2 - 12), 9.5);
    b.valueBox(kOutR, CRect(852, D2 - 36, 918, D2 - 12), 9.5);
    MeterStyle om;
    om.dbMin = -36.0;
    om.dbMax = 18.0;
    om.segments = 22;
    b.meter(kTOutL, CRect(930, D + 40, 944, D2 - 20), om);
    b.meter(kTOutR, CRect(950, D + 40, 964, D2 - 20), om);
    b.meterScale(CRect(950, D + 40, 964, D2 - 20), om, {18, 12, 6, 0, -6, -12, -24, -36}, true, 9.0);
    NeedleStyle ns;
    ns.dbMin = -20.0;
    ns.dbMax = 3.0;
    ns.redFrom = 0.0;
    ns.title = "VU";
    ns.marks = {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3};
    b.needle(kTVu, CRect(1010, D + 34, 1380, D2 - 16), ns);
    b.label(CRect(1400, D + 50, 1540, D + 66), "PEAK", 10.5, col::label);
    b.live(CRect(1452, D + 70, 1488, D + 106), [](CDrawContext* c, const CRect& r, UiContext& u) {
        skin::led(c, u, r, CColor(255, 60, 60, 255), u.tele(kTPeakLamp) > 0.5f);
    }, [](UiContext& u) { return static_cast<double>(u.tele(kTPeakLamp)); });
    b.action(6, CRect(1420, D + 116, 1520, D + 142), "CLR", 10.5, red);
    b.label(CRect(1400, D + 160, 1550, D + 176), "STRIP FADER", 10.0, col::label);
    b.valueBox(kFader, CRect(1420, D + 180, 1520, D + 206), 11.0);

    // ================= strip row | master row
    const double E = D2 + 12, E2 = Y1 - 74;
    b.panel(CRect(120, E, 1296, E2), "", col::cyan, 1.0);
    b.add(new StripRow(CRect(128, E + 8, 1288, E2 - 8), b.ctx));
    b.panel(CRect(1306, E, 1558, E2), "MASTER ROW", col::cyan, 12.0);
    b.knob(kWidth, 1370, E + 90, 54, "WIDTH", kc, true, "0", "200%");
    b.knob(kProtectFreq, 1490, E + 90, 54, "PROTECT LOWS", kc, true, "20", "500");
    b.label(CRect(1316, E + 166, 1548, E + 180), "MONITOR", 10.0, col::label);
    b.selector(kMonSel, CRect(1316, E + 184, 1548, E + 212), 5, 3.0, 10.0, col::amber);
    b.toggle(kBypass, CRect(1330, E2 - 44, 1534, E2 - 14), "MASTER BYPASS", 11.0, col::cyan);

    b.ctx.onUserEdit = [](UiContext& u, int p, double old) {
        std::vector<double> v(kNumParams);
        for (int i = 0; i < kNumParams; ++i) v[static_cast<std::size_t>(i)] = u.plain(i);
        for (const auto& [i, x] : linkedMoves(v, p, old)) u.setPlain(i, x);
        if (p == kFader) Registry::get().linkedFaderMove(static_cast<int>(std::lround(u.tele(kTSlot))), u.plain(kFader) - old);
    };
    b.studioBar(CRect(120, Y1 - 62, 1558, Y1 - 18));
    b.helpPage();
}

} // namespace
} // namespace hem::stemcouncil

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM StemCouncil";
        i.category = "Fx|Mixing";
        const uint32_t p[4] = {0x48454D52, 0x5354434C, 0x6C2E91B7, 0x00000001}, c[4] = {0x48454D52, 0x5354434C, 0x6C2E91B7, 0x00000002};
        std::copy(std::begin(p), std::end(p), i.processorUid);
        std::copy(std::begin(c), std::end(c), i.controllerUid);
        i.params = hem::stemcouncil::params();
        i.presets = hem::stemcouncil::presets();
        i.makeEngine = [] { return std::make_unique<hem::stemcouncil::StemCouncilEngine>(); };
        i.buildUi = &hem::stemcouncil::buildUi;
        i.sidechain = true;
        i.help = {
            "STEMCOUNCIL  -  a full console channel. Put one on EVERY stem: each becomes one channel of the same desk.",
            "Set CHANNEL (1-16) and its name. The strip row at the bottom shows every StemCouncil in the song: move any fader, pan, M or S.",
            "INPUT: LINE / MIC / ANALOG colour, TRIM, PAD, POLARITY, NOISE (hum filter), HPF / LPF. EQ: four bands, SOLO = hear only the EQ.",
            "DYNAMICS: gate / expander / ducker (THRESH OFF = not used) then compressor (THRESHOLD 0 = not used). LISTEN plays the key.",
            "INSERT: TAPE, TUBE, CLIPPER, EXCITER, DE-ESSER, TRANSIENT. AMOUNT 0 = untouched; EXPAND shows TONE.",
            "The chips INPUT > EQ > DYNAMICS > INSERT > OUTPUT switch whole stages in or out.",
            "GROUPS: pick 1-8, ASSIGN puts this channel in it, LOCK + CHANNEL LINK make the group's faders move together, CLEAR empties it.",
            "TRACK ORDER moves this channel left / right in the strip row. BANK shows 1-8 or 9-16, VIEW GROUP shows only this group.",
            "MASTER: WIDTH, PROTECT LOWS (mono under the set frequency), REVERSE, MONITOR (mono, L, R, M, S), VU CAL / SOURCE. No latency.",
        };
        using namespace hem::stemcouncil;
        i.testSetup = {{kCompThr, -20.0}, {kGateThr, -50.0}, {kInsAmount, 50.0}, {kIns, kInsTape}, {kLfGain, 3.0}, {kLmfGain, -3.0},
                       {kHmfGain, 3.0}, {kHfGain, -3.0}, {kWidth, 120.0}, {kTrim, 3.0}, {kNoise, 1.0}, {kProtect, 1.0}};
        // linked-instance controls only reach the shared table (stemcouncil_linked_instances); SOLO alone mutes nobody;
        // EXT SC needs the side-chain input (stemcouncil_dynamics); the steady test tone keeps the gate open at any
        // threshold, so the gate controls are proven in stemcouncil_dynamics
        i.testSkip = {kChannel, kName, kGroup, kGroupLock, kGroupName, kChanLink, kSolo, kExtSc, kOutLink,
                      kGateThr, kGateRange, kGateAtt, kGateHold, kGateRel};
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM StemCouncil", 0x48454D52, 0x5354434C, 0x6C2E91B7, 0x00000001, 0x48454D52, 0x5354434C, 0x6C2E91B7, 0x00000002,
                 "Fx|Mixing")
