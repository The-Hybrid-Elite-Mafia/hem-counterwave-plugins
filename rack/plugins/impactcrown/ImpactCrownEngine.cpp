// HEM ImpactCrown - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactCrownEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::impactcrown {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
int idx(double v) { return static_cast<int>(std::lround(v)); }
inline double toDb(double a) { return 20.0 * std::log10(std::max(a, 1e-12)); }
} // namespace

void ImpactCrownEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto* s : {&in_, &drive_, &att_, &image_}) s->setTime(20.0, fs);
    in_.snap(dbToLin(P(kInput)));
    drive_.snap(dbToLin(P(kDrive)));
    att_.snap(dbToLin(P(kOutAtt)));
    image_.snap(1.0 + P(kImage) / 100.0);
    cEnvRel_ = coefFor(100.0, fs);
    cAtk_ = coefFor(0.1, fs);
    cFastRel_ = coefFor(40.0, fs);
    cSlowAtk_ = coefFor(15.0, fs);
    cOpen_ = coefFor(20.0, fs);
    cG_ = coefFor(0.5, fs);
    cLimRel_ = coefFor(60.0, fs);
    grFall_ = std::exp(-1.0 / (0.3 * fs));
    dirty_ = true;
    configure();
    reset();
}

void ImpactCrownEngine::reset() {
    for (auto* a : {&low_, &body_, &focus_, &high_, &enhHp_, &enhHp2_, &enhOut_})
        for (auto& b : *a) b.reset();
    env_ = pFast_ = pSlow_ = open_ = 0.0;
    punchG_ = 0.0;
    limG_ = 1.0;
    gr_ = peak_ = outLvl_ = 0.0;
    over_ = false;
}

void ImpactCrownEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kInput) in_.target = dbToLin(v);
    else if (i == kDrive) drive_.target = dbToLin(v);
    else if (i == kOutAtt) att_.target = dbToLin(v);
    else if (i == kImage) image_.target = 1.0 + v / 100.0;
    else dirty_ = true;
}

void ImpactCrownEngine::action(int id) {
    if (id == 1) {
        peak_ = 0.0;
        over_ = false;
    }
}

void ImpactCrownEngine::configure() {
    dirty_ = false;
    const auto w = [&](double f) { return 2.0 * kPi * f / fs_; };
    const auto set = [](std::array<Biquad, 2>& b, const Coefs& c) { b[0].c = b[1].c = c; };
    lowOn_ = on(kLowOn) && P(kLow) > 0.0;
    bodyOn_ = on(kBodyOn) && P(kBody) > 0.0;
    highOn_ = on(kHighOn) && P(kHigh) > 0.0;
    focusOn_ = P(kFocus) > 0.0;
    enhOn_ = on(kEnhOn) && P(kEnhance) > 0.0;
    const double note = kNoteHz[static_cast<std::size_t>(std::clamp(idx(P(kNote)), 0, 13))];
    if (lowOn_) set(low_, matched(proto::peak(0.09 * P(kLow), 1.2), w(note)));
    if (bodyOn_) set(body_, bilinear(proto::peak(0.06 * P(kBody), 0.9), w(220.0)));
    if (focusOn_) set(focus_, bilinear(proto::peak(0.06 * P(kFocus), 0.7), w(1600.0)));
    if (highOn_) set(high_, bilinear(proto::highShelf(0.08 * P(kHigh), 0.7071), w(8000.0)));
    set(enhHp_, bilinear(proto::highPass(0.7071), w(3000.0)));
    set(enhHp2_, bilinear(proto::highPass(0.7071), w(3000.0)));
    set(enhOut_, bilinear(proto::highPass(0.7071), w(4500.0)));
    enhAmt_ = P(kEnhance) / 100.0;
    punchAmt_ = P(kPunch) / 100.0 * 8.0;
    thr_ = sensThreshold(idx(P(kSens)));
    ceil_ = dbToLin(P(kCeiling));
}

void ImpactCrownEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = on(kBypass), limit = idx(P(kFinal)) == kLimit;
    const double knee = ceil_ * 0.8912509381337456; // soft clip starts 1 dB under the ceiling
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        const double ig = in_.next();
        double v[2] = {x0 * ig, x1 * ig};
        // detector: level vs the SENSITIVITY point
        const double a = std::max(std::fabs(v[0]), std::fabs(v[1]));
        env_ += (a - env_) * (a > env_ ? cAtk_ : cEnvRel_);
        const double openT = std::clamp((toDb(env_) - thr_) / 12.0, 0.0, 1.0);
        open_ += (openT - open_) * (openT > open_ ? cAtk_ * 0.1 : cOpen_); // ~1 ms to wake, 20 ms to settle back
        // tone bands
        for (int c = 0; c < nch; ++c) {
            double s = v[c];
            if (lowOn_) s = low_[static_cast<std::size_t>(c)].tick(s);
            if (bodyOn_) s = body_[static_cast<std::size_t>(c)].tick(s);
            if (focusOn_) s = focus_[static_cast<std::size_t>(c)].tick(s);
            if (highOn_) s = high_[static_cast<std::size_t>(c)].tick(s);
            if (enhOn_) {
                const auto k = static_cast<std::size_t>(c);
                const double h = enhHp2_[k].tick(enhHp_[k].tick(v[c]));
                const double harm = enhOut_[k].tick(std::tanh(6.0 * h) / 6.0 - h);
                s += enhAmt_ * open_ * (0.4 * h - 6.0 * harm);
            }
            v[c] = s;
        }
        if (nch < 2) v[1] = v[0];
        // DYNAMIC PUNCH
        if (punchAmt_ > 0.0) {
            pFast_ += (a - pFast_) * (a > pFast_ ? cAtk_ : cFastRel_);
            pSlow_ += (pFast_ - pSlow_) * (pFast_ > pSlow_ ? cSlowAtk_ : cFastRel_);
            const double t = std::clamp((toDb(pFast_) - toDb(pSlow_)) / 12.0, 0.0, 1.0);
            punchG_ += (punchAmt_ * t * open_ - punchG_) * cG_;
            const double g = dbToLin(punchG_);
            v[0] *= g;
            v[1] *= g;
        } else punchG_ = 0.0;
        // STEREO IMAGE
        const double img = image_.next();
        if (nch > 1 && img != 1.0) {
            const double m = 0.5 * (v[0] + v[1]), sd = 0.5 * (v[0] - v[1]) * img;
            v[0] = m + sd;
            v[1] = m - sd;
        }
        // FINAL STAGE
        const double dg = drive_.next();
        v[0] *= dg;
        v[1] *= dg;
        const double pk = std::max(std::fabs(v[0]), std::fabs(v[1]));
        double red = 0.0;
        if (limit) {
            const double need = pk > ceil_ ? ceil_ / pk : 1.0;
            limG_ = std::min(need, limG_ + (1.0 - limG_) * cLimRel_);
            v[0] *= limG_;
            v[1] *= limG_;
            red = -toDb(limG_);
        } else if (pk > knee) {
            const double r = ceil_ - knee;
            for (double& s : v) {
                const double as = std::fabs(s);
                if (as > knee) s = (s < 0.0 ? -1.0 : 1.0) * (knee + r * std::tanh((as - knee) / r));
            }
            red = toDb(pk) - toDb(std::max(std::fabs(v[0]), std::fabs(v[1])));
        }
        limG_ = limit ? limG_ : 1.0;
        gr_ = red > gr_ ? red : gr_ * grFall_;
        const double at = att_.next();
        double y0 = v[0] * at, y1 = v[1] * at;
        if (bypass) { y0 = x0; y1 = x1; }
        out[0][i] = static_cast<float>(y0);
        if (nch > 1) out[1][i] = static_cast<float>(y1);
        const double oa = std::max(std::fabs(y0), std::fabs(y1));
        peak_ = std::max(peak_, oa);
        outLvl_ = oa > outLvl_ ? oa : outLvl_ * grFall_;
    }
}

void ImpactCrownEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTDet, static_cast<float>(toDb(env_)));
    t.set(kTOver, static_cast<float>(toDb(env_) - thr_));
    t.set(kTGr, static_cast<float>(gr_));
    t.set(kTPeak, static_cast<float>(toDb(peak_)));
    t.set(kTOutLvl, static_cast<float>(toDb(outLvl_)));
}

} // namespace hem::impactcrown
