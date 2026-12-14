// HEM Analysis Meters - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Every number and picture on this panel is measured: the live values come from the audio thread (AnalysisCore::live),
// the map, spectra, DNA and budget from the app's own analysers run on the last 8 s (AnalysisCore::snapshot).
// Nothing is drawn until it has been measured; empty displays say what they are waiting for.
#include "AnalysisEditor.h"

#include "AnalysisLayout.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicspath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace VSTGUI;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::analysis {

namespace L = layout;

namespace {
CRect rectOf(const L::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }
SharedPointer<CBitmap> bitmap(const char* name) { return makeOwned<CBitmap>(CResourceDescription(name)); }

const char* const kScaleNames[4] = {"VU", "LUFS", "PEAK", "K-14"};
const char* const kWindowNames[4] = {"SLOW 3 s", "FAST 1 s", "INTEGRATED", "MOMENTARY 400 ms"};
const char* const kWeightNames[4] = {"A-WEIGHT", "C-WEIGHT", "FLAT", "MUSICAL (+3 dB / octave)"};

CColor heat(double t) {
    // obsidian -> deep teal -> HEM cyan -> HEM amber -> warm white
    struct S { double t; double r, g, b; };
    static const S s[] = {{0.0, 11, 13, 16}, {0.35, 0, 70, 90}, {0.62, 0, 240, 255}, {0.86, 255, 140, 0}, {1.0, 255, 236, 200}};
    t = std::clamp(t, 0.0, 1.0);
    for (int i = 1; i < 5; ++i)
        if (t <= s[i].t) {
            const double u = (t - s[i - 1].t) / (s[i].t - s[i - 1].t);
            return CColor(static_cast<uint8_t>(s[i - 1].r + u * (s[i].r - s[i - 1].r)), static_cast<uint8_t>(s[i - 1].g + u * (s[i].g - s[i - 1].g)),
                          static_cast<uint8_t>(s[i - 1].b + u * (s[i].b - s[i - 1].b)), 255);
        }
    return CColor(255, 236, 200, 255);
}

std::string clock(double sec) {
    char b[24];
    const int s = static_cast<int>(std::max(0.0, std::floor(sec)));
    std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

const char* freqLabel(double hz) {
    static char b[16];
    if (hz >= 9950.0) std::snprintf(b, sizeof b, "%.0fk", hz / 1000.0);
    else if (hz >= 1000.0) std::snprintf(b, sizeof b, "%.3gk", hz / 1000.0);
    else std::snprintf(b, sizeof b, "%.0f", hz);
    return b;
}

constexpr double kLoHz = 20.0, kHiHz = 20000.0;
double xOfHz(const CRect& r, double hz) { return r.left + r.getWidth() * std::log(std::clamp(hz, kLoHz, kHiHz) / kLoHz) / std::log(kHiHz / kLoHz); }
} // namespace

double snapNorm(ParamID id, double v) {
    switch (id) {
    case kParamScale:
    case kParamWindow:
    case kParamWeighting: return std::round(std::clamp(v, 0.0, 1.0) * 3.0) / 3.0;
    case kParamDisplay:
    case kParamBypass:
    case kParamMonitor: return v > 0.5 ? 1.0 : 0.0;
    default: return std::clamp(v, 0.0, 1.0);
    }
}

std::string formatValue(ParamID id, double v) {
    char b[128];
    const double c = std::clamp(v, 0.0, 1.0);
    switch (id) {
    case kParamScale: {
        static const char* what[4] = {"VU: RMS, 0 VU = -18 dBFS", "LUFS: BS.1770 loudness", "PEAK: sample peak, dBFS", "K-14: RMS, 0 = -14 dBFS"};
        return std::string("METER SCALE ") + what[scaleFromNorm(c)];
    }
    case kParamWindow: return std::string("TIME WINDOW ") + kWindowNames[windowFromNorm(c)] + (windowFromNorm(c) == 2 ? " (since RESET, gated)" : "");
    case kParamWeighting: return std::string("DNA WEIGHTING ") + kWeightNames[weightingFromNorm(c)] + " (how the spectra are shown)";
    case kParamTarget:
        std::snprintf(b, sizeof b, "BUDGET TARGET %.2f dB: most a 1/3-octave band may change%s", targetFromNorm(c),
                      std::abs(targetFromNorm(c) - 1.0) < 0.005 ? " (app Normal)" : "");
        return b;
    case kParamDisplay: return c > 0.5 ? "DISPLAY MODE SPECTRUM: each band's average and maximum over the window" : "DISPLAY MODE MAP: time x frequency";
    case kParamBypass: return c > 0.5 ? "BYPASS ON: the input, nothing measured" : "BYPASS OFF";
    case kParamMonitor: return c > 0.5 ? "MONITOR: hearing the residual (processed - original)" : "MONITOR OFF: hearing the output";
    case kParamBalance:
        std::snprintf(b, sizeof b, c <= 0.0 ? "REF TONE BALANCE 0 %%: hearing the input" : "REF TONE BALANCE %.0f %% toward the original", c * 100.0);
        return b;
    default: return "";
    }
}

// ================================================================================================ ARTIFACT MAP
class MapView : public CView {
public:
    explicit MapView(const CRect& r) : CView(r) {
        setTooltipText("ARTIFACT MAP: the last 8 s, 1/3-octave bands (the app's Musical DNA features). Amber marks = clicks found by the "
                       "app's song analyser, red marks = hard-clipped runs found by the app's declip detector. "
                       "DISPLAY MODE switches to each band's average (bar) and maximum (tick).");
    }
    void set(const Snapshot& s, Weighting w, bool spectrum, const std::string& top, double measuredSec) {
        const bool changed = s.count != s_.count || s.endSec != s_.endSec || s.valid != s_.valid || w != w_ || spectrum != spectrum_ || top != top_ ||
                             (!s.valid && std::floor(measuredSec) != std::floor(measured_));
        if (!changed) return;
        s_ = s;
        w_ = w;
        spectrum_ = spectrum;
        top_ = top;
        measured_ = measuredSec;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect pr(r.left + 34, r.top + 16, r.right - 8, r.bottom - 16);
        ctx->setFillColor(CColor(6, 8, 10, 255));
        ctx->drawRect(pr, kDrawFilled);
        const int B = s_.bands, M = s_.mapCols;
        const bool have = s_.valid && B > 0 && M > 0 && s_.mapDb.size() == static_cast<std::size_t>(B * M) && s_.bandHz.size() == static_cast<std::size_t>(B);
        // frequency axis (log, the band centres)
        const auto yOfBand = [&](double b) { return pr.bottom - (b + 0.5) * pr.getHeight() / std::max(1, B); };
        const auto yOfHz = [&](double hz) {
            if (B < 2) return pr.bottom - pr.getHeight() * std::log(hz / kLoHz) / std::log(kHiHz / kLoHz);
            const double lo = s_.bandHz.front(), hi = s_.bandHz.back();
            const double t = std::log(hz / lo) / std::log(hi / lo);
            return yOfBand(t * (B - 1));
        };
        ctx->setFont(hem::ui::font(7.0, false));
        ctx->setLineWidth(1.0);
        for (double hz : {50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
            if (spectrum_) break;
            const double y = yOfHz(hz);
            if (y < pr.top - 1 || y > pr.bottom + 1) continue;
            ctx->setFrameColor(CColor(0, 240, 255, 22));
            ctx->drawLine(CPoint(pr.left, y), CPoint(pr.right, y));
            ctx->setFontColor(CColor(0, 240, 255, 120));
            char t[16];
            std::snprintf(t, sizeof t, "%s", freqLabel(hz));
            ctx->drawString(t, CRect(r.left + 1, y - 5, pr.left - 3, y + 5), kRightText);
        }
        if (!have) {
            ctx->setFont(hem::ui::font(8.5));
            ctx->setFontColor(CColor(0, 240, 255, 170));
            char t[96];
            std::snprintf(t, sizeof t, "FIRST MAP AFTER 8 s OF AUDIO (%.0f s IN)", std::min(measured_, 8.0));
            ctx->drawString(t, pr, kCenterText);
        } else {
            std::vector<float> wdb(static_cast<std::size_t>(B));
            for (int b = 0; b < B; ++b) wdb[static_cast<std::size_t>(b)] = static_cast<float>(weightingDb(w_, s_.bandHz[static_cast<std::size_t>(b)]));
            double top = -240.0;
            for (int c = 0; c < M; ++c)
                for (int b = 0; b < B; ++b)
                    top = std::max(top, static_cast<double>(s_.mapDb[static_cast<std::size_t>(c * B + b)] + wdb[static_cast<std::size_t>(b)]));
            const double floorDb = top - 60.0;
            if (!spectrum_) {
                const double cw = pr.getWidth() / M, bh = pr.getHeight() / B;
                for (int c = 0; c < M; ++c)
                    for (int b = 0; b < B; ++b) {
                        const double v = s_.mapDb[static_cast<std::size_t>(c * B + b)] + wdb[static_cast<std::size_t>(b)];
                        if (v <= floorDb) continue;
                        ctx->setFillColor(heat((v - floorDb) / 60.0));
                        const double x0 = pr.left + c * cw, y1 = pr.bottom - b * bh;
                        ctx->drawRect(CRect(x0, y1 - bh, x0 + cw + 0.6, y1 + 0.6), kDrawFilled);
                    }
            } else {
                // each band: average over the window (bar) and maximum (amber tick), dB re the top
                const double bw = pr.getWidth() / B;
                const auto yOf = [&](double v) { return pr.bottom - pr.getHeight() * std::clamp((v - floorDb) / 60.0, 0.0, 1.0); };
                for (int k = 0; k <= 6; ++k) {
                    const double y = pr.bottom - pr.getHeight() * k / 6.0;
                    ctx->setFrameColor(CColor(0, 240, 255, 20));
                    ctx->drawLine(CPoint(pr.left, y), CPoint(pr.right, y));
                    char t[16];
                    std::snprintf(t, sizeof t, "%d", -60 + 10 * k);
                    ctx->setFontColor(CColor(0, 240, 255, 120));
                    ctx->drawString(t, CRect(r.left + 1, y - 5, pr.left - 3, y + 5), kRightText);
                }
                for (int b = 0; b < B; ++b) {
                    double mx = -240.0;
                    for (int c = 0; c < M; ++c) mx = std::max(mx, static_cast<double>(s_.mapDb[static_cast<std::size_t>(c * B + b)]));
                    mx += wdb[static_cast<std::size_t>(b)];
                    const double avg = (b < static_cast<int>(s_.specMain.size()) ? s_.specMain[static_cast<std::size_t>(b)] : -240.0) + wdb[static_cast<std::size_t>(b)];
                    const double x0 = pr.left + b * bw + 1.0, x1 = x0 + bw - 2.0;
                    ctx->setFillColor(CColor(0, 240, 255, 150));
                    ctx->drawRect(CRect(x0, yOf(avg), x1, pr.bottom), kDrawFilled);
                    ctx->setFillColor(hem::ui::kAmber);
                    const double ym = yOf(mx);
                    ctx->drawRect(CRect(x0, ym - 1.0, x1, ym + 1.0), kDrawFilled);
                    if (b % 4 == 2) {
                        ctx->setFontColor(CColor(0, 240, 255, 120));
                        ctx->drawString(freqLabel(s_.bandHz[static_cast<std::size_t>(b)]), CRect(x0 - 8, pr.bottom + 1, x1 + 8, pr.bottom + 11), kCenterText);
                    }
                }
            }
            // markers (clicks amber, clipped runs red), at their time in the window
            const double win = std::max(1e-6, s_.windowSec);
            if (!spectrum_) {
                ctx->setLineWidth(1.0);
                for (float t : s_.clipSec) {
                    const double x = pr.left + pr.getWidth() * std::clamp(t / win, 0.0, 1.0);
                    ctx->setFrameColor(CColor(255, 64, 48, 150));
                    ctx->drawLine(CPoint(x, pr.top), CPoint(x, pr.top + 10));
                }
                for (float t : s_.clickSec) {
                    const double x = pr.left + pr.getWidth() * std::clamp(t / win, 0.0, 1.0);
                    ctx->setFrameColor(CColor(255, 140, 0, 70));
                    ctx->drawLine(CPoint(x, pr.top + 4), CPoint(x, pr.bottom));
                    CGraphicsPath* p = ctx->createGraphicsPath();
                    if (p) {
                        p->beginSubpath(CPoint(x - 3, pr.top));
                        p->addLine(CPoint(x + 3, pr.top));
                        p->addLine(CPoint(x, pr.top + 5));
                        p->closeSubpath();
                        ctx->setFillColor(hem::ui::kAmber);
                        ctx->drawGraphicsPath(p, CDrawContext::kPathFilled);
                        p->forget();
                    }
                }
                // time axis: song time of the window
                ctx->setFontColor(CColor(0, 240, 255, 120));
                const double t0 = s_.endSec - s_.windowSec;
                for (int k = 0; k <= 4; ++k) {
                    const double x = pr.left + pr.getWidth() * k / 4.0;
                    ctx->drawString(clock(t0 + s_.windowSec * k / 4.0).c_str(), CRect(x - 16, pr.bottom + 1, x + 16, pr.bottom + 11),
                                    k == 0 ? kLeftText : k == 4 ? kRightText : kCenterText);
                }
            }
        }
        ctx->setFont(hem::ui::font(7.5));
        ctx->setFontColor(hem::ui::kAmber);
        ctx->drawString(top_.c_str(), CRect(r.left + 6, r.top + 2, r.right - 6, r.top + 14), kLeftText);
        setDirty(false);
    }
private:
    Snapshot s_;
    Weighting w_ = Weighting::Flat;
    bool spectrum_ = false;
    std::string top_;
    double measured_ = -1.0;
};

// ================================================================================================ MUSICAL DNA
class DnaView : public CView {
public:
    explicit DnaView(const CRect& r) : CView(r) {
        setTooltipText("MUSICAL DNA: long-term 1/3-octave spectra of the last 8 s. Cyan = this track (the input), amber = the original on the "
                       "side-chain, grey = the residual (input - original). The verdict lines are the app's Musical DNA and Correction Budget.");
    }
    void set(const Snapshot& s, Weighting w, const std::string& top, const std::string& line1, const std::string& line2) {
        if (s.count == s_.count && s.endSec == s_.endSec && s.valid == s_.valid && w == w_ && top == top_ && line1 == l1_ && line2 == l2_) return;
        s_ = s;
        w_ = w;
        top_ = top;
        l1_ = line1;
        l2_ = line2;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const CRect pr(r.left + 30, r.top + 16, r.right - 10, r.bottom - 36);
        const int B = s_.bands;
        const bool have = s_.valid && B > 0 && s_.bandHz.size() == static_cast<std::size_t>(B) && s_.specMain.size() == static_cast<std::size_t>(B);
        double top = -40.0;
        const auto wOf = [&](int b) { return weightingDb(w_, s_.bandHz[static_cast<std::size_t>(b)]); };
        if (have) {
            top = -240.0;
            for (const auto* v : {&s_.specMain, &s_.specOrig})
                if (v->size() == static_cast<std::size_t>(B))
                    for (int b = 0; b < B; ++b) top = std::max(top, (*v)[static_cast<std::size_t>(b)] + wOf(b));
            top = std::ceil(top / 10.0) * 10.0;
        }
        const double span = 70.0;
        const auto yOf = [&](double v) { return pr.top + pr.getHeight() * std::clamp((top - v) / span, 0.0, 1.0); };
        ctx->setLineWidth(1.0);
        ctx->setFont(hem::ui::font(7.0, false));
        for (int k = 0; k <= 7; ++k) {
            const double y = pr.top + pr.getHeight() * k / 7.0;
            ctx->setFrameColor(CColor(0, 240, 255, 20));
            ctx->drawLine(CPoint(pr.left, y), CPoint(pr.right, y));
            if (k % 2 == 0) {
                char t[16];
                std::snprintf(t, sizeof t, "%.0f", top - span * k / 7.0);
                ctx->setFontColor(CColor(0, 240, 255, 110));
                ctx->drawString(t, CRect(r.left + 1, y - 5, pr.left - 3, y + 5), kRightText);
            }
        }
        for (double hz : {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
            const double x = xOfHz(pr, hz);
            ctx->setFrameColor(CColor(0, 240, 255, 20));
            ctx->drawLine(CPoint(x, pr.top), CPoint(x, pr.bottom));
            ctx->setFontColor(CColor(0, 240, 255, 110));
            ctx->drawString(freqLabel(hz), CRect(x - 14, pr.bottom + 1, x + 14, pr.bottom + 10), kCenterText);
        }
        if (!have) {
            ctx->setFont(hem::ui::font(8.5));
            ctx->setFontColor(CColor(0, 240, 255, 170));
            ctx->drawString("WAITING FOR THE FIRST 8 s ANALYSIS", pr, kCenterText);
        } else {
            const auto curve = [&](const std::vector<float>& v, const CColor& col, double width) {
                if (v.size() != static_cast<std::size_t>(B)) return;
                CDrawContext::LineList lines;
                CPoint prev(xOfHz(pr, s_.bandHz[0]), yOf(v[0] + wOf(0)));
                for (int b = 1; b < B; ++b) {
                    const CPoint p(xOfHz(pr, s_.bandHz[static_cast<std::size_t>(b)]), yOf(v[static_cast<std::size_t>(b)] + wOf(b)));
                    lines.emplace_back(prev, p);
                    prev = p;
                }
                ctx->setLineWidth(width);
                ctx->setFrameColor(col);
                ctx->drawLines(lines);
            };
            curve(s_.specResidual, CColor(170, 176, 186, 200), 1.2);
            curve(s_.specOrig, hem::ui::kAmber, 1.6);
            curve(s_.specMain, hem::ui::kCyan, 1.8);
        }
        ctx->setFont(hem::ui::font(7.5));
        ctx->setFontColor(hem::ui::kAmber);
        ctx->drawString(top_.c_str(), CRect(r.left + 6, r.top + 2, r.right - 6, r.top + 14), kLeftText);
        ctx->setFont(hem::ui::font(7.5, false));
        ctx->setFontColor(hem::ui::kLabel);
        ctx->drawString(l1_.c_str(), CRect(r.left + 6, r.bottom - 23, r.right - 6, r.bottom - 13), kLeftText);
        ctx->drawString(l2_.c_str(), CRect(r.left + 6, r.bottom - 12, r.right - 6, r.bottom - 2), kLeftText);
        setDirty(false);
    }
private:
    Snapshot s_;
    Weighting w_ = Weighting::Flat;
    std::string top_, l1_, l2_;
};

// ================================================================================================ needle meter
class NeedleView : public CView {
public:
    NeedleView(const CRect& r, const char* tip) : CView(r) { setTooltipText(tip); }
    void set(double value, double lo, double hi, const std::string& unit, bool valid) {
        if (value == v_ && lo == lo_ && hi == hi_ && unit == unit_ && valid == valid_) return;
        v_ = value;
        lo_ = lo;
        hi_ = hi;
        unit_ = unit;
        valid_ = valid;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        // warm meter face
        const CRect face(r.left + 3, r.top + 3, r.right - 3, r.bottom - 3);
        ctx->setFillColor(CColor(24, 20, 14, 255));
        ctx->drawRect(face, kDrawFilled);
        ctx->setFrameColor(hem::ui::kTitanium);
        ctx->setLineWidth(1.0);
        ctx->drawRect(face, kDrawStroked);
        const CPoint pivot(face.getCenter().x, face.bottom + face.getHeight() * 0.18);
        const double rad = face.getHeight() * 0.92;
        const double a0 = -48.0, a1 = 48.0; // degrees from vertical
        const auto pt = [&](double deg, double rr) {
            const double a = deg * 3.14159265358979323846 / 180.0;
            return CPoint(pivot.x + rr * std::sin(a), pivot.y - rr * std::cos(a));
        };
        const auto degOf = [&](double v) { return a0 + (a1 - a0) * std::clamp((v - lo_) / std::max(1e-9, hi_ - lo_), 0.0, 1.0); };
        // scale: ticks every ~1/8 of the range, numbers on 4 of them; the top end in amber (above 0 for level scales)
        ctx->setFont(hem::ui::font(6.0, false));
        const double step = (hi_ - lo_) / 8.0;
        for (int k = 0; k <= 8; ++k) {
            const double v = lo_ + step * k;
            const double d = degOf(v);
            const bool hot = v > 0.0 && lo_ < 0.0;
            ctx->setFrameColor(hot ? hem::ui::kAmber : CColor(214, 206, 190, 220));
            ctx->setLineWidth(k % 2 == 0 ? 1.4 : 0.8);
            ctx->drawLine(pt(d, rad * (k % 2 == 0 ? 0.80 : 0.84)), pt(d, rad * 0.90));
            if (k % 4 == 0) {
                char t[16];
                std::snprintf(t, sizeof t, "%.0f", v);
                const CPoint p = pt(d, rad * 0.68);
                ctx->setFontColor(hot ? hem::ui::kAmber : CColor(214, 206, 190, 220));
                ctx->drawString(t, CRect(p.x - 12, p.y - 5, p.x + 12, p.y + 5), kCenterText);
            }
        }
        ctx->setFont(hem::ui::font(6.0));
        ctx->setFontColor(CColor(214, 206, 190, 200));
        ctx->drawString(unit_.c_str(), CRect(face.left + 4, face.bottom - 10, face.right - 4, face.bottom - 2), kLeftText);
        if (valid_) {
            const double d = degOf(v_);
            ctx->setLineWidth(1.6);
            ctx->setFrameColor(hem::ui::kAmber);
            ctx->drawLine(pt(d, rad * 0.25), pt(d, rad * 0.93));
        }
        setDirty(false);
    }
private:
    double v_ = 0.0, lo_ = -20.0, hi_ = 3.0;
    std::string unit_;
    bool valid_ = false;
};

// ================================================================================================ digital readout
class ReadoutView : public CView {
public:
    ReadoutView(const CRect& r, const char* tip) : CView(r) { setTooltipText(tip); }
    void set(const std::string& value, const std::string& unit, bool warn = false) {
        if (value == v_ && unit == u_ && warn == warn_) return;
        v_ = value;
        u_ = unit;
        warn_ = warn;
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const double uw = u_.empty() ? 0.0 : std::max(16.0, 5.2 * static_cast<double>(u_.size()) + 4.0);
        // largest font (up to 58 % of the box height) at which the whole value fits
        const CRect vr(r.left + 3, r.top, r.right - uw - 3, r.bottom);
        double px = r.getHeight() * 0.58;
        ctx->setFont(hem::ui::font(px));
        while (px > 7.0 && ctx->getStringWidth(v_.c_str()) > vr.getWidth()) {
            px -= 0.5;
            ctx->setFont(hem::ui::font(px));
        }
        ctx->setFontColor(warn_ ? hem::ui::kAmber : hem::ui::kCyan);
        ctx->drawString(v_.c_str(), vr, kRightText);
        if (!u_.empty()) {
            ctx->setFont(hem::ui::font(r.getHeight() * 0.30, false));
            ctx->setFontColor(hem::ui::kLabel);
            ctx->drawString(u_.c_str(), CRect(r.right - uw - 2, r.top, r.right - 2, r.bottom), kCenterText);
        }
        setDirty(false);
    }
private:
    std::string v_, u_;
    bool warn_ = false;
};

// ================================================================================================ meter columns
void drawAmberColumn(CDrawContext* ctx, const CRect& b, double value, int segs) {
    const double gap = 1.6, h = (b.getHeight() - gap * (segs - 1)) / segs;
    const int lit = static_cast<int>(std::floor(std::clamp(value, 0.0, 1.0) * segs + 1e-9));
    for (int i = 0; i < segs; ++i) {
        const double y1 = b.bottom - i * (h + gap);
        const CRect seg(b.left, y1 - h, b.right, y1);
        ctx->setFillColor(i < lit ? hem::ui::kAmber : CColor(42, 23, 0, 255));
        ctx->drawRect(seg, kDrawFilled);
    }
}

class MetersView : public CView {
public:
    explicit MetersView(const CRect& r) : CView(r) {
        setTooltipText("INPUT PEAK / RMS: sample peak (held, falls 20 dB/s) and 300 ms RMS, -60 to +6 dBFS. CORRECTION BUDGET: the worst budget "
                       "item, share of its limit (100 % line). RESIDUAL: input - original, 300 ms, dB re the original (needs the side-chain).");
    }
    void set(double peakDb, double rmsDb, double spent, bool spentValid, double residualDb, bool residualValid) {
        const double v[4] = {peakDb, rmsDb, spentValid ? spent : -1.0, residualValid ? residualDb : -999.0};
        bool same = true;
        for (int i = 0; i < 4; ++i) same = same && std::abs(v[i] - last_[i]) < 1e-3;
        if (same) return;
        for (int i = 0; i < 4; ++i) last_[i] = v[i];
        invalid();
    }
    void draw(CDrawContext* ctx) override {
        const CRect r = getViewSize();
        ctx->setDrawMode(kAntiAliasing);
        const double top = r.top + 6, bottom = r.bottom - 8;
        const auto lvl = [&](double db) { return std::clamp((db + 60.0) / 66.0, 0.0, 1.0); };
        const auto yLvl = [&](double db) { return bottom - (bottom - top) * lvl(db); };
        // INPUT PEAK / RMS (centred under the printed header)
        const CRect pk(r.left + 31, top, r.left + 44, bottom), rm(r.left + 52, top, r.left + 65, bottom);
        hem::ui::drawLedColumn(ctx, pk, lvl(last_[0]), 33, true);
        hem::ui::drawLedColumn(ctx, rm, lvl(last_[1]), 33, true);
        ctx->setFont(hem::ui::font(6.5, false));
        for (int db : {6, 0, -6, -12, -18, -24, -30, -40, -50, -60}) {
            const double y = yLvl(db);
            char t[8];
            std::snprintf(t, sizeof t, "%+d", db);
            ctx->setFontColor(db > 0 ? hem::ui::kAmber : hem::ui::kLabel);
            ctx->drawString(db == 0 ? "0" : t, CRect(r.left, y - 5, r.left + 27, y + 5), kRightText);
        }
        // CORRECTION BUDGET: 0 .. 150 % of the worst item's limit
        const CRect bu(r.left + 107, top, r.left + 121, bottom);
        const double spent = last_[2];
        drawAmberColumn(ctx, bu, spent < 0.0 ? 0.0 : spent / 1.5, 30);
        const double y100 = bottom - (bottom - top) / 1.5;
        ctx->setFrameColor(CColor(255, 64, 48, 220));
        ctx->setLineWidth(1.2);
        ctx->drawLine(CPoint(bu.left - 3, y100), CPoint(bu.right + 3, y100));
        for (int pc : {150, 100, 50, 0}) {
            const double y = bottom - (bottom - top) * pc / 150.0;
            char t[8];
            std::snprintf(t, sizeof t, "%d%%", pc);
            ctx->setFontColor(pc > 100 ? CColor(255, 64, 48, 255) : hem::ui::kLabel);
            ctx->drawString(t, CRect(bu.right + 3, y - 5, bu.right + 33, y + 5), kLeftText);
        }
        if (spent < 0.0) {
            ctx->setFontColor(CColor(0, 240, 255, 150));
            ctx->drawString("--", CRect(bu.left - 6, bottom + 0.5, bu.right + 6, bottom + 8.5), kCenterText);
        }
        // RESIDUAL / ARTIFACTS: dB re the original, -60 .. 0
        const CRect re(r.left + 186, top, r.left + 199, bottom);
        const bool resValid = last_[3] > -998.0;
        drawAmberColumn(ctx, re, resValid ? std::clamp((last_[3] + 60.0) / 60.0, 0.0, 1.0) : 0.0, 30);
        for (int db : {0, -12, -24, -36, -48, -60}) {
            const double y = bottom - (bottom - top) * (db + 60.0) / 60.0;
            char t[8];
            std::snprintf(t, sizeof t, "%d", db);
            ctx->setFontColor(hem::ui::kLabel);
            ctx->drawString(t, CRect(re.right + 2, y - 5, re.right + 26, y + 5), kLeftText);
        }
        if (!resValid) {
            ctx->setFontColor(CColor(0, 240, 255, 150));
            ctx->drawString("--", CRect(re.left - 6, bottom + 0.5, re.right + 6, bottom + 8.5), kCenterText);
        }
        setDirty(false);
    }
private:
    double last_[4] = {-999.0, -999.0, -999.0, -999.0};
};

// ================================================================================================ panel
AnalysisPanel AnalysisPanel::build(const PanelData& data, IControlListener* listener) {
    AnalysisPanel p;
    auto knob = bitmap("knob_cap.png");
    auto handle = bitmap("slider_handle.png");
    auto toggle = bitmap("toggle.png");
    p.root = new CViewContainer(CRect(0, 0, L::kEditorW, L::kEditorH));
    p.root->setBackground(bitmap("analysis_bg.png"));
    constexpr int kFrames = 128;
    struct K { ParamID id; L::Rect r; double s0, s1; bool arc; const char* tip; };
    for (const K& k : {K{kParamScale, L::kKnobScale, -56.0, 56.0, false, "METER SCALE: what the left needle and its readout show: VU, LUFS, PEAK or K-14"},
                       K{kParamWindow, L::kKnobWindow, -60.0, 60.0, false,
                         "TIME WINDOW: SLOW 3 s, FAST 1 s, INTEGRATED (everything since RESET; LUFS gated like the app), MOMENTARY 400 ms"},
                       K{kParamWeighting, L::kKnobWeighting, -60.0, 60.0, false,
                         "DNA WEIGHTING: how the spectra and the map are shown: A, C, FLAT or MUSICAL (+3 dB/octave). Display only"},
                       K{kParamTarget, L::kKnobTarget, -120.0, 120.0, true,
                         "BUDGET TARGET: most a 1/3-octave band may change, 0.5 to 3.0 dB (app Normal 1.0 dB). The other budget items keep the app's limits"}}) {
        auto* c = new hem::ui::FilmKnob(rectOf(k.r), listener, static_cast<int32_t>(k.id), knob, kFrames, static_cast<float>(kDefaults[k.id]));
        c->setSweep(k.s0, k.s1);
        c->setArcRadius(k.arc ? k.r.w / 2.0 + 2.0 : 0.0);
        c->setTooltipText(k.tip);
        p.root->addView(c);
        p.controls[k.id] = c;
    }
    auto* bal = new hem::ui::HFader(rectOf(L::kSliderBalance), listener, kParamBalance, handle, static_cast<float>(kDefaults[kParamBalance]));
    bal->setTooltipText("REF TONE BALANCE: crossfade what you hear from this track (0 %) to the original on the side-chain (100 %, bit for bit)");
    p.root->addView(bal);
    p.controls[kParamBalance] = bal;
    struct T { ParamID id; L::Rect r; const char* tip; };
    for (const T& t : {T{kParamDisplay, L::kToggleDisplay, "DISPLAY MODE: down = MAP (time x frequency), up = SPECTRUM (each band's average and maximum)"},
                       T{kParamBypass, L::kToggleBypass, "BYPASS: the input, bit for bit; nothing is measured"},
                       T{kParamMonitor, L::kToggleMonitor, "MONITOR (RESIDUAL ONLY): up = hear this track minus the original (silent without a side-chain)"}}) {
        auto* c = new hem::ui::Toggle(rectOf(t.r), listener, static_cast<int32_t>(t.id), toggle);
        c->setTooltipText(t.tip);
        p.root->addView(c);
        p.controls[t.id] = c;
    }
    p.resetBtn = new hem::ui::LampButton(rectOf(L::kBtnReset), bitmap("btn_reset.png"));
    p.resetBtn->setTooltipText("RESET MAX / HOLD: clears the peak hold, the integrated loudness and the analysis, and starts measuring again");
    p.root->addView(p.resetBtn);
    p.map = new MapView(rectOf(L::kMap));
    p.dna = new DnaView(rectOf(L::kDna));
    p.needleL = new NeedleView(rectOf(L::kNeedleL), "The level METER SCALE and TIME WINDOW select");
    p.readL = new ReadoutView(rectOf(L::kReadL), "The level METER SCALE and TIME WINDOW select, in that scale's unit");
    p.needleR = new NeedleView(rectOf(L::kNeedleR), "CREST: peak minus RMS over the last 3 s, dB (how punchy / how squashed)");
    p.readR = new ReadoutView(rectOf(L::kReadR), "CREST: peak minus RMS over the last 3 s");
    p.meters = new MetersView(rectOf(L::kMeters));
    p.budget = new ReadoutView(rectOf(L::kBudget), "BUDGET: the app's Correction Budget, worst item as a share of its limit (needs the original)");
    p.dnaUsed = new ReadoutView(rectOf(L::kDnaUsed), "DNA USED: the app's Musical DNA verdict, worst criterion as a share of its limit; over 100 % = fails");
    for (CView* v : std::initializer_list<CView*>{p.map, p.dna, p.needleL, p.readL, p.needleR, p.readR, p.meters, p.budget, p.dnaUsed}) p.root->addView(v);
    p.refresh(data);
    return p;
}

void AnalysisPanel::showReadout(const std::string& text) {
    readoutText = text;
    readoutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
}

void AnalysisPanel::refresh(const PanelData& data) {
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CControl* c = controls[i];
        if (!c || c->isEditing()) continue;
        const auto v = static_cast<float>(data.param(static_cast<ParamID>(i)));
        if (std::abs(c->getValueNormalized() - v) > 1e-6f) {
            c->setValueNormalized(v);
            c->invalid();
        }
    }
    if (resetBtn) resetBtn->setLamp(resetLit ? hem::ui::LampButton::Lamp::On : hem::ui::LampButton::Lamp::Off, false);
    const DisplayData& d = data.display();
    const Live& lv = d.live;
    const Snapshot& s = d.snap;
    const bool bypass = data.param(kParamBypass) > 0.5;
    const int scale = scaleFromNorm(data.param(kParamScale)), window = windowFromNorm(data.param(kParamWindow));
    const auto w = static_cast<Weighting>(weightingFromNorm(data.param(kParamWeighting)));
    const double target = targetFromNorm(data.param(kParamTarget));
    const bool spectrum = data.param(kParamDisplay) > 0.5;
    char b[200];

    // ---- map header
    std::string mapTop;
    if (bypass) mapTop = "BYPASSED: NOTHING IS MEASURED";
    else if (s.valid) {
        std::snprintf(b, sizeof b, "%s  %s-%s   CLICKS %zu   CLIP RUNS %zu", spectrum ? "SPECTRUM" : "MAP", clock(s.endSec - s.windowSec).c_str(),
                      clock(s.endSec).c_str(), s.clicks, s.clipRuns);
        mapTop = b;
    } else mapTop = spectrum ? "SPECTRUM" : "MAP";
    if (map) map->set(s, w, spectrum, mapTop, lv.seconds);

    // ---- DNA box
    std::string top;
    if (std::chrono::steady_clock::now() < readoutUntil) top = readoutText;
    else if (data.param(kParamMonitor) > 0.5) top = lv.original ? "MONITOR: HEARING THE RESIDUAL (THIS TRACK - ORIGINAL)" : "MONITOR: NO ORIGINAL ON THE SIDE-CHAIN, OUTPUT IS SILENT";
    else if (data.param(kParamBalance) > 0.0) {
        std::snprintf(b, sizeof b, lv.original ? "REF TONE BALANCE %.0f %% TOWARD THE ORIGINAL" : "REF TONE BALANCE: NO ORIGINAL ON THE SIDE-CHAIN",
                      data.param(kParamBalance) * 100.0);
        top = b;
    } else {
        std::snprintf(b, sizeof b, "WEIGHTING %s   %s", kWeightNames[static_cast<int>(w)], lv.original ? "ORIGINAL CONNECTED" : "NO ORIGINAL ON THE SIDE-CHAIN");
        top = b;
    }
    std::string l1, l2;
    if (s.valid && s.dnaJudged) {
        std::snprintf(b, sizeof b, "DNA %s: worst %s at %.0f %% of its limit", s.dnaPass ? "PASS" : "FAIL", s.dnaWorst.c_str(), s.dnaWorstRatio * 100.0);
        l1 = b;
    } else if (s.valid) {
        std::snprintf(b, sizeof b, "DNA of this track: tempo %.1f BPM   voiced %.0f %%   range %.1f LU   stereo corr %.2f", s.tempoBpm, s.voicedShare * 100.0,
                      s.rangeLu, s.stereoCorr);
        l1 = b;
    }
    if (s.valid && s.budgetJudged) {
        std::snprintf(b, sizeof b, "BUDGET: band %.2f dB vs target %.2f dB (%.0f %%); worst other: %s %.0f %%", s.bandDb, target,
                      100.0 * s.bandDb / target, s.budgetOtherWorst.c_str(), s.budgetOtherSpent * 100.0);
        l2 = b;
    } else if (s.valid) l2 = "BUDGET and DNA verdict need the untouched original on the side-chain input";
    if (dna) dna->set(s, w, top, l1, l2);

    // ---- needles and readouts
    const Reading rd = reading(lv, static_cast<MeterScale>(scale), static_cast<TimeWindow>(window));
    const bool lvlValid = d.valid && !bypass && lv.seconds > 0.0 && !(scale == 1 && rd.value <= -69.9) && rd.value > -119.0;
    if (needleL) needleL->set(rd.value, rd.lo, rd.hi, std::string(rd.unit) + "  " + kWindowNames[window], lvlValid);
    if (readL) {
        if (lvlValid) std::snprintf(b, sizeof b, "%.1f", rd.value);
        else std::snprintf(b, sizeof b, "--.-");
        readL->set(b, rd.unit);
    }
    const bool crestValid = d.valid && !bypass && lv.crestDb > 0.0;
    if (needleR) needleR->set(lv.crestDb, 0.0, 24.0, "CREST dB", crestValid);
    if (readR) {
        if (crestValid) std::snprintf(b, sizeof b, "%.1f", lv.crestDb);
        else std::snprintf(b, sizeof b, "--.-");
        readR->set(b, "dB");
    }

    // ---- meters and the two boxes
    bool bandWorst = false;
    const double spent = s.budgetJudged ? budgetSpent(s, target, &bandWorst) : 0.0;
    if (meters)
        meters->set(d.valid && !bypass ? lv.peakDb : -120.0, d.valid && !bypass ? lv.rmsDb : -120.0, spent, s.valid && s.budgetJudged, lv.residualDb,
                    d.valid && !bypass && lv.original);
    if (budget) {
        if (s.valid && s.budgetJudged) {
            std::snprintf(b, sizeof b, "%.0f", spent * 100.0);
            budget->set(b, "%", spent > 1.0);
        } else budget->set("--", "%");
    }
    if (dnaUsed) {
        if (s.valid && s.dnaJudged) {
            std::snprintf(b, sizeof b, "%.0f", s.dnaWorstRatio * 100.0);
            dnaUsed->set(b, "%", !s.dnaPass);
        } else dnaUsed->set("--", "%");
    }
}

// ================================================================================================ editor
AnalysisEditor::AnalysisEditor(AnalysisController* ctl) : VSTGUIEditor(ctl), ctl_(ctl) {
    ViewRect vr(0, 0, L::kEditorW, L::kEditorH);
    setRect(vr);
}

bool PLUGIN_API AnalysisEditor::open(void* parent, const PlatformType& platformType) {
    if (frame) return false;
    frame = new CFrame(CRect(0, 0, L::kEditorW, L::kEditorH), this);
    frame->setBackgroundColor(hem::ui::kObsidian);
    panel_ = AnalysisPanel::build(*this, this);
    frame->addView(panel_.root);
    for (CControl* c : panel_.controls) {
        auto fn = [this](CControl* cc) {
            const auto id = static_cast<ParamID>(cc->getTag());
            panel_.showReadout(formatValue(id, snapNorm(id, cc->getValueNormalized())));
        };
        if (auto* k = dynamic_cast<hem::ui::FilmKnob*>(c)) k->setReadout(fn);
        if (auto* f = dynamic_cast<hem::ui::HFader*>(c)) f->setReadout(fn);
    }
    panel_.resetBtn->setOnPress([this](bool down) {
        panel_.resetLit = down;
        if (!down) return;
        ctl_->requestReset();
        panel_.showReadout("RESET: PEAK HOLD, INTEGRATED LOUDNESS AND ANALYSIS CLEARED");
    });
    frame->enableTooltips(true);
    frame->open(parent, platformType);
    timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, 33, true);
    ctl_->requestDisplay(true);
    return true;
}

void PLUGIN_API AnalysisEditor::close() {
    timer_ = nullptr;
    if (frame) {
        frame->forget();
        frame = nullptr;
    }
    panel_ = AnalysisPanel{};
}

void AnalysisEditor::onTimer() {
    ctl_->requestDisplay(++tick_ % 15 == 0); // live values 30 times a second, the 8 s analysis twice a second
    panel_.refresh(*this);
}

void AnalysisEditor::setParam(ParamID id, double v) {
    ctl_->setParamNormalized(id, v);
    ctl_->performEdit(id, v);
}

void AnalysisEditor::valueChanged(CControl* control) {
    const auto id = static_cast<ParamID>(control->getTag());
    const double v = snapNorm(id, control->getValueNormalized());
    setParam(id, v);
    if (id == kParamDisplay || id == kParamBypass || id == kParamMonitor) panel_.showReadout(formatValue(id, v));
}

void AnalysisEditor::controlBeginEdit(CControl* control) { ctl_->beginEdit(static_cast<ParamID>(control->getTag())); }
void AnalysisEditor::controlEndEdit(CControl* control) { ctl_->endEdit(static_cast<ParamID>(control->getTag())); }

double AnalysisEditor::param(ParamID id) const { return ctl_->getParamNormalized(id); }
const DisplayData& AnalysisEditor::display() const { return ctl_->display(); }

} // namespace hem::analysis
