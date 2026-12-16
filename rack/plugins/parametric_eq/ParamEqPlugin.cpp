// HEM Parametric EQ - plugin definition: ids, faceplate layout (Plate Vault "Parametric EQ" on the blank crown frame).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ParamEqEngine.h"
#include "RackFactory.h"
#include "RackUi.h"

#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/events.h"

#include <cmath>
#include <numbers>

using namespace VSTGUI;
using namespace hem::rack;

namespace hem::peq {
namespace {

const CColor kBandCol[6] = {{235, 50, 50, 255}, {255, 140, 0, 255}, {240, 210, 30, 255}, {40, 200, 60, 255}, {30, 150, 255, 255}, {170, 80, 240, 255}};

// ------------------------------------------------------------------------------------------------ the curve screen
class EqGraph : public RackView {
public:
    EqGraph(const CRect& r, UiContext& c) : RackView(r, c) {}

    CRect plot() const { CRect r = getViewSize(); return CRect(r.left + 46, r.top + 34, r.right - 18, r.bottom - 34); }
    bool logScale() const { return std::lround(ctx_.plain(kScale)) == 1; }
    double xOf(double f) const {
        const CRect p = plot();
        const double t = logScale() ? std::log(f / 20.0) / std::log(1000.0) : (f - 20.0) / (20000.0 - 20.0);
        return p.left + std::clamp(t, 0.0, 1.0) * p.getWidth();
    }
    double fOf(double x) const {
        const CRect p = plot();
        const double t = std::clamp((x - p.left) / p.getWidth(), 0.0, 1.0);
        return logScale() ? 20.0 * std::pow(1000.0, t) : 20.0 + t * (20000.0 - 20.0);
    }
    double yOf(double db) const { const CRect p = plot(); return p.top + (24.0 - std::clamp(db, -24.0, 24.0)) / 48.0 * p.getHeight(); }
    double dbOf(double y) const { const CRect p = plot(); return 24.0 - (y - p.top) / p.getHeight() * 48.0; }

    Settings settings() const {
        Settings s;
        s.mode = static_cast<int>(std::lround(ctx_.plain(kMode)));
        for (int b = 0; b < 6; ++b) {
            s.f[static_cast<std::size_t>(b)] = ctx_.plain(bandFreq(b));
            s.g[static_cast<std::size_t>(b)] = ctx_.plain(bandGain(b));
            s.q[static_cast<std::size_t>(b)] = ctx_.plain(bandQ(b));
        }
        s.hpF = ctx_.plain(kHpFreq);
        s.hpSlope = static_cast<int>(std::lround(ctx_.plain(kHpSlope)));
        s.lpF = ctx_.plain(kLpFreq);
        s.lpSlope = static_cast<int>(std::lround(ctx_.plain(kLpSlope)));
        return s;
    }

    bool tick() override {
        double k = 0.0;
        for (int i = 0; i < kNumParams; ++i) k = k * 1.000003 + ctx_.norm(i) * (i + 1);
        const int view = static_cast<int>(std::lround(ctx_.plain(kView)));
        const bool live = view != 0 && std::lround(ctx_.plain(kAnalyzer)) != 3;
        if (live) k += ctx_.tele(kTPost + 40) + ctx_.tele(kTPre + 40) + ctx_.tele(kTPost + 100);
        if (k == key_) return false;
        key_ = k;
        return true;
    }

    void drawSpectrum(CDrawContext* c, int base, const CColor& line, const CColor& fill) {
        const CRect p = plot();
        auto path = owned(c->createGraphicsPath());
        if (!path) return;
        path->beginSubpath(CPoint(p.left, p.bottom));
        for (int i = 0; i < dsp::Analyzer::kPoints; ++i) {
            const double f = dsp::Analyzer::freqOf(i);
            const double db = ctx_.tele(base + i);
            const double t = std::clamp((db + 90.0) / 90.0, 0.0, 1.0); // -90..0 dBFS over the full height
            path->addLine(CPoint(xOf(f), p.bottom - t * p.getHeight()));
        }
        path->addLine(CPoint(p.right, p.bottom));
        path->closeSubpath();
        c->setFillColor(fill);
        c->drawGraphicsPath(path, CDrawContext::kPathFilled);
        c->setFrameColor(line);
        c->setLineWidth(1.2);
        c->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }

    void draw(CDrawContext* c) override {
        const CRect r = getViewSize(), p = plot();
        c->setDrawMode(kAntiAliasing | kNonIntegralMode);
        recess(c, r, 8.0);
        glowText(c, CRect(r.left, r.top + 6, r.right, r.top + 30), "PARAMETRIC EQ  -  FREQUENCY RESPONSE", 17.0, col::cyan);
        // grid
        c->setLineWidth(1.0);
        for (double f : {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
            const double x = xOf(f);
            c->setFrameColor(CColor(40, 70, 90, 120));
            c->drawLine(CPoint(x, p.top), CPoint(x, p.bottom));
            char b[16];
            if (f >= 1000.0) std::snprintf(b, sizeof b, "%gk", f / 1000.0);
            else std::snprintf(b, sizeof b, "%g", f);
            plainText(c, CRect(x - 30, p.bottom + 6, x + 30, p.bottom + 26), b, 14.0, col::label, kCenterText, false);
        }
        for (double db : {24.0, 12.0, 0.0, -12.0, -24.0}) {
            const double y = yOf(db);
            c->setFrameColor(db == 0.0 ? CColor(0, 200, 230, 90) : CColor(40, 70, 90, 120));
            c->drawLine(CPoint(p.left, y), CPoint(p.right, y));
            char b[16];
            std::snprintf(b, sizeof b, db > 0 ? "+%.0f" : "%.0f", db);
            plainText(c, CRect(r.left + 2, y - 9, p.left - 6, y + 9), b, 14.0, col::label, kRightText, false);
        }
        const int view = static_cast<int>(std::lround(ctx_.plain(kView)));
        const int an = static_cast<int>(std::lround(ctx_.plain(kAnalyzer)));
        c->setClipRect(p);
        if (view != 0 && an != 3) {
            if (an == 0 || an == 2) drawSpectrum(c, kTPre, CColor(150, 160, 180, 160), CColor(120, 130, 150, 40));
            if (an == 1 || an == 2) drawSpectrum(c, kTPost, CColor(0, 240, 255, 170), CColor(0, 240, 255, 34));
        }
        const Settings s = settings();
        const double fs = ctx_.tele(kTRate) > 8000.0f ? ctx_.tele(kTRate) : 48000.0;
        if (view == 0 || view == 3) {
            const bool fir = s.mode == kLinearPhase || s.mode == kMinimumPhase;
            const Chain ch = buildChain(s, fs);
            auto path = owned(c->createGraphicsPath());
            auto fill = owned(c->createGraphicsPath());
            if (path && fill) {
                fill->beginSubpath(CPoint(p.left, yOf(0.0)));
                for (int i = 0; i <= 360; ++i) {
                    const double x = p.left + p.getWidth() * i / 360.0, f = fOf(x);
                    double db;
                    if (fir) db = targetDb(s, f);
                    else {
                        double m = 1.0;
                        for (int k = 0; k < ch.n; ++k) m *= ch.c[static_cast<std::size_t>(k)].mag(2.0 * std::numbers::pi * std::min(f, fs * 0.5) / fs);
                        db = 20.0 * std::log10(std::max(m, 1e-12));
                    }
                    const CPoint pt(x, yOf(db));
                    if (i == 0) path->beginSubpath(pt);
                    else path->addLine(pt);
                    fill->addLine(pt);
                }
                fill->addLine(CPoint(p.right, yOf(0.0)));
                fill->closeSubpath();
                c->setFillColor(CColor(0, 240, 255, 30));
                c->drawGraphicsPath(fill, CDrawContext::kPathFilled);
                c->setFrameColor(CColor(0, 240, 255, 60));
                c->setLineWidth(6.0);
                c->drawGraphicsPath(path, CDrawContext::kPathStroked);
                c->setFrameColor(col::cyan);
                c->setLineWidth(2.2);
                c->drawGraphicsPath(path, CDrawContext::kPathStroked);
            }
        }
        c->resetClipRect();
        // band handles
        for (int b = 0; b < 6; ++b) {
            const CPoint ce(xOf(s.f[static_cast<std::size_t>(b)]), yOf(s.g[static_cast<std::size_t>(b)]));
            const CRect d(ce.x - 12, ce.y - 12, ce.x + 12, ce.y + 12);
            c->setFillColor(col::alpha(kBandCol[b], b == drag_ ? 110 : 60));
            c->drawEllipse(CRect(d).extend(5, 5), kDrawFilled);
            c->setFillColor(kBandCol[b]);
            c->drawEllipse(d, kDrawFilled);
            c->setFrameColor(CColor(255, 255, 255, 200));
            c->setLineWidth(1.5);
            c->drawEllipse(d, kDrawStroked);
            plainText(c, d, std::to_string(b + 1), 15.0, CColor(10, 10, 14, 255));
        }
        // mode tag
        static const char* modes[] = {"DIGITAL", "ANALOG", "LINEAR PHASE", "MINIMUM PHASE"};
        plainText(c, CRect(p.right - 260, p.top + 4, p.right - 8, p.top + 22), modes[std::clamp(s.mode, 0, 3)], 13.0, col::amber, kRightText);
        setDirty(false);
    }

    int hit(const CPoint& m) const {
        int best = -1;
        double bd = 26.0 * 26.0;
        for (int b = 0; b < 6; ++b) {
            const double dx = m.x - xOf(ctx_.plain(bandFreq(b))), dy = m.y - yOf(ctx_.plain(bandGain(b)));
            if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = b; }
        }
        return best;
    }
    void onMouseDownEvent(MouseDownEvent& e) override {
        if (!e.buttonState.isLeft()) return;
        const int b = hit(e.mousePosition);
        if (b < 0) return;
        if (e.clickCount == 2) {
            ctx_.setPlain(bandGain(b), 0.0);
            e.consumed = true;
            return;
        }
        drag_ = b;
        ctx_.beginEdit(bandFreq(b));
        ctx_.beginEdit(bandGain(b));
        e.consumed = true;
        invalid();
    }
    void onMouseMoveEvent(MouseMoveEvent& e) override {
        if (drag_ < 0) return;
        const Param& pf = ctx_.info().params[static_cast<std::size_t>(bandFreq(drag_))];
        const Param& pg = ctx_.info().params[static_cast<std::size_t>(bandGain(drag_))];
        ctx_.performEdit(bandFreq(drag_), pf.toNorm(std::clamp(fOf(e.mousePosition.x), pf.min, pf.max)));
        ctx_.performEdit(bandGain(drag_), pg.toNorm(std::clamp(dbOf(e.mousePosition.y), -24.0, 24.0)));
        invalid();
        e.consumed = true;
    }
    void endDrag() {
        if (drag_ < 0) return;
        ctx_.endEdit(bandFreq(drag_));
        ctx_.endEdit(bandGain(drag_));
        drag_ = -1;
        invalid();
    }
    void onMouseUpEvent(MouseUpEvent& e) override { endDrag(); e.consumed = true; }
    void onMouseCancelEvent(MouseCancelEvent& e) override { endDrag(); e.consumed = true; }
    void onMouseWheelEvent(MouseWheelEvent& e) override {
        const int b = hit(e.mousePosition);
        if (b < 0) return;
        const double n = ctx_.norm(bandQ(b)) + (e.deltaY > 0 ? 0.02 : -0.02);
        ctx_.set(bandQ(b), std::clamp(n, 0.0, 1.0));
        e.consumed = true;
    }

private:
    double key_ = -1.0;
    int drag_ = -1;
};

std::string fmtDb(float db) {
    if (db < -99.0f) return "-inf dB";
    char b[24];
    std::snprintf(b, sizeof b, "%.1f dB", static_cast<double>(db));
    return b;
}

void buildUi(UiBuilder& b) {
    b.height(1250);
    const double Y1 = b.y1(); // 1145
    b.title("PARAMETRIC EQ", "SURGICAL CONTROL  -  MUSICAL TONE  -  ZERO LIMITS",
            "6 BANDS  -  HP/LP FILTERS  -  ANALYZER  -  LINEAR PHASE");

    // ---- row 1: meters, mode/analyzer, curve, view/scale
    const double r1 = 252, r1b = 640;
    MeterStyle ms;
    ms.dbMin = -48;
    ms.dbMax = 6;
    b.panel(CRect(120, r1, 232, r1b), "INPUT");
    ms.holdSlot = kTInHold;
    b.meter(kTInL, CRect(146, r1 + 50, 164, r1b - 62), ms);
    b.meter(kTInR, CRect(168, r1 + 50, 186, r1b - 62), ms);
    b.meterScale(CRect(146, r1 + 50, 186, r1b - 62), ms, {6, 0, -6, -12, -18, -24, -36, -48}, true, 12.0);
    b.readout(CRect(130, r1b - 52, 222, r1b - 18), [](UiContext& c) { return fmtDb(c.tele(kTInHold)); }, 15.0);

    b.panel(CRect(242, r1, 452, r1 + 196), "EQ MODE");
    b.selector(kMode, CRect(258, r1 + 42, 436, r1 + 184), 1, 6.0, 14.0);
    b.panel(CRect(242, r1 + 204, 452, r1b), "ANALYZER");
    b.selector(kAnalyzer, CRect(258, r1 + 246, 436, r1b - 14), 1, 6.0, 14.0);

    b.add(new EqGraph(CRect(462, r1, 1214, r1b), b.ctx));

    b.panel(CRect(1224, r1, 1434, r1 + 196), "VIEW");
    b.selector(kView, CRect(1240, r1 + 42, 1418, r1 + 184), 1, 6.0, 14.0);
    b.panel(CRect(1224, r1 + 204, 1434, r1b), "SCALE");
    b.selector(kScale, CRect(1240, r1 + 250, 1418, r1 + 340), 1, 8.0, 14.0);
    b.label(CRect(1234, r1 + 350, 1424, r1b - 10), "frequency axis", 13.0, col::dim);

    b.panel(CRect(1444, r1, 1558, r1b), "OUTPUT");
    ms.holdSlot = kTOutHold;
    b.meter(kTOutL, CRect(1470, r1 + 50, 1488, r1b - 62), ms);
    b.meter(kTOutR, CRect(1492, r1 + 50, 1510, r1b - 62), ms);
    b.meterScale(CRect(1470, r1 + 50, 1510, r1b - 62), ms, {6, 0, -6, -12, -18, -24, -36, -48}, true, 12.0);
    b.readout(CRect(1454, r1b - 52, 1548, r1b - 18), [](UiContext& c) { return fmtDb(c.tele(kTOutHold)); }, 15.0);

    // ---- row 2: the six bands
    const double r2 = r1b + 12, r2b = r2 + 236;
    const double bw = (1558.0 - 120.0 - 5 * 10.0) / 6.0;
    for (int i = 0; i < 6; ++i) {
        const double x0 = 120 + i * (bw + 10), x1 = x0 + bw;
        const CColor kc = kBandCol[i];
        const auto& d = kBands[static_cast<std::size_t>(i)];
        b.panel(CRect(x0, r2, x1, r2b), "");
        b.paint(CRect(x0 + 10, r2 + 10, x1 - 10, r2 + 44), [i, kc, name = std::string(d.name)](CDrawContext* c, const CRect& r) {
            c->setDrawMode(kAntiAliasing | kNonIntegralMode);
            c->setFillColor(col::alpha(kc, 40));
            c->drawRect(r, kDrawFilled);
            const CRect badge(r.left + 4, r.top + 4, r.left + 30, r.bottom - 4);
            c->setFillColor(kc);
            c->drawRect(badge, kDrawFilled);
            plainText(c, badge, std::to_string(i + 1), 17.0, CColor(12, 12, 16, 255));
            glowText(c, CRect(badge.right + 10, r.top, r.right, r.bottom), name, 17.0, kc, kLeftText);
        });
        const char* fmin = "20";
        char fmax[16];
        std::snprintf(fmax, sizeof fmax, d.fMax >= 1000 ? "%gk" : "%g", d.fMax >= 1000 ? d.fMax / 1000 : d.fMax);
        char fminb[16];
        std::snprintf(fminb, sizeof fminb, d.fMin >= 1000 ? "%gk" : "%g", d.fMin >= 1000 ? d.fMin / 1000 : d.fMin);
        fmin = fminb;
        const double ky = r2 + 108, kd = 58;
        const double cx[3] = {x0 + bw * 0.19, x0 + bw * 0.5, x0 + bw * 0.81};
        KnobStyle ks;
        b.knob(bandFreq(i), cx[0], ky, kd, "FREQ", ks, false, fmin, fmax);
        KnobStyle kg;
        kg.bipolar = true;
        b.knob(bandGain(i), cx[1], ky, kd, "GAIN", kg, false, "-24", "+24");
        b.knob(bandQ(i), cx[2], ky, kd, "Q", ks, false, "0.1", "10");
        for (int k = 0; k < 3; ++k)
            b.valueBox(bandFreq(i) + k, CRect(cx[k] - 34, ky + 58, cx[k] + 34, ky + 86), 14.0);
    }

    // ---- row 3: filters, global, presets
    const double r3 = r2b + 12, r3b = Y1 - 14;
    b.panel(CRect(120, r3, 700, r3b), "FILTERS");
    b.knob(kHpFreq, 220, r3 + 120, 76, "HIGH PASS", {}, true, "20", "1k");
    b.label(CRect(300, r3 + 40, 420, r3 + 62), "SLOPE", 15.0);
    b.selector(kHpSlope, CRect(310, r3 + 66, 410, r3b - 14), 1, 5.0, 13.0, col::amber);
    b.knob(kLpFreq, 510, r3 + 120, 76, "LOW PASS", {}, true, "1k", "20k");
    b.label(CRect(588, r3 + 40, 690, r3 + 62), "SLOPE", 15.0);
    b.selector(kLpSlope, CRect(594, r3 + 66, 686, r3b - 14), 1, 5.0, 13.0, col::amber);

    b.panel(CRect(710, r3, 1180, r3b), "GLOBAL");
    KnobStyle kb;
    kb.bipolar = true;
    b.knob(kInGain, 800, r3 + 120, 76, "INPUT GAIN", kb, true, "-24", "+24");
    b.knob(kOutGain, 945, r3 + 120, 76, "OUTPUT GAIN", kb, true, "-24", "+24");
    b.knob(kMix, 1090, r3 + 120, 76, "DRY / WET", {}, true, "0", "100");

    b.panel(CRect(1190, r3, 1558, r3b), "PRESETS");
    b.presets(CRect(1206, r3 + 44, 1542, r3b - 12), 25.0, 15.0);
}

const uint32_t kPUid[4] = {0x48454D52, 0x50455131, 0x9A1C4E02, 0x7B3D5E01};
const uint32_t kCUid[4] = {0x48454D52, 0x50455132, 0x9A1C4E02, 0x7B3D5E02};

} // namespace
} // namespace hem::peq

const hem::rack::PluginInfo& hem::rack::pluginInfo() {
    static const PluginInfo info = [] {
        PluginInfo i;
        i.name = "HEM Parametric EQ";
        i.category = "Fx|EQ";
        std::copy(std::begin(hem::peq::kPUid), std::end(hem::peq::kPUid), i.processorUid);
        std::copy(std::begin(hem::peq::kCUid), std::end(hem::peq::kCUid), i.controllerUid);
        i.params = hem::peq::params();
        i.presets = hem::peq::presets();
        i.makeEngine = [] { return std::make_unique<hem::peq::ParamEqEngine>(); };
        i.buildUi = &hem::peq::buildUi;
        // every band up 6 dB and both filters at 12 dB/oct, so each FREQ / Q / filter control is audible
        for (int b = 0; b < 6; ++b) i.testSetup.push_back({hem::peq::bandGain(b), 6.0});
        i.testSetup.push_back({hem::peq::kHpSlope, 1});
        i.testSetup.push_back({hem::peq::kLpSlope, 1});
        return i;
    }();
    return info;
}

HEM_RACK_FACTORY("HEM Parametric EQ", 0x48454D52, 0x50455131, 0x9A1C4E02, 0x7B3D5E01, 0x48454D52, 0x50455132, 0x9A1C4E02, 0x7B3D5E02, "Fx|EQ")
