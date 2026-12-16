// HEM BusFoundry - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BusFoundryEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::busfoundry {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
}

void BusFoundryEngine::prepare(double fs, int, int) {
    fs_ = fs;
    msC_ = coefFor(10.0, fs);
    vuC_ = coefFor(300.0, fs);
    mk_.setTime(20.0, fs);
    for (auto& w : warm_) w.prepare(fs);
    dirty_ = true;
    configure();
    mk_.snap(dbToLin(P(kMakeup) + autoMk_));
    reset();
}

void BusFoundryEngine::reset() {
    for (auto& c : core_) c.reset();
    for (auto& a : lf_)
        for (auto& b : a) b.reset();
    for (auto& w : warm_) w.reset();
    ms_ = gr_ = vuIn_ = vuOut_ = {};
    clip_ = false;
}

void BusFoundryEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i != kVuMode) dirty_ = true;
}

void BusFoundryEngine::configure() {
    dirty_ = false;
    const bool ext = P(kExtSc) > 0.5;
    const int rel = static_cast<int>(std::lround(P(kRelease)));
    for (auto& c : core_) {
        c.model = CompModel::Vca;
        c.feedback = !ext && std::lround(P(kTopology)) == kFeedback;
        c.thrDb = P(kThreshold);
        c.ratio = ratioOf(static_cast<int>(std::lround(P(kRatio))));
        c.kneeDb = kneeDb(static_cast<int>(std::lround(P(kKnee))));
        c.attackMs = attackMs(static_cast<int>(std::lround(P(kAttack))));
        c.releaseMs = rel == kReleaseVar ? std::clamp(P(kVarRelease), 50.0, 3000.0) : releaseMs(rel);
        c.fs = fs_;
        c.configure();
    }
    const bool compIn = std::lround(P(kCompIn)) == kCompOn;
    autoMk_ = compIn && std::lround(P(kAutoMakeup)) == kAuto ? core_[0].curve(-6.0 - P(kThreshold)) : 0.0;
    mk_.target = dbToLin(P(kMakeup) + autoMk_);
    const int lf = static_cast<int>(std::lround(P(kLinkFilter)));
    Coefs a{}, b{};
    if (lf == kLfHp) a = b = bilinear(proto::highPass(0.7071), 2.0 * kPi * 150.0 / fs_);
    else if (lf == kLfLp) a = b = bilinear(proto::lowPass(0.7071), 2.0 * kPi * 2000.0 / fs_);
    else if (lf == kLfBp) { a = bilinear(proto::highPass(0.7071), 2.0 * kPi * 500.0 / fs_); b = bilinear(proto::lowPass(0.7071), 2.0 * kPi * 2000.0 / fs_); }
    for (auto& ch : lf_) { ch[0].c = a; ch[1].c = b; }
    for (auto& w : warm_) w.drive = P(kAnalog) > 0.5 ? 1.2 : 0.0;
}

void BusFoundryEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, compIn = std::lround(P(kCompIn)) == kCompOn;
    const bool ext = P(kExtSc) > 0.5 && side && sideCh > 0;
    const double link = linkOf(static_cast<int>(std::lround(P(kLink))));
    const int wt = static_cast<int>(std::lround(P(kWeight)));
    if (clipReset_) { clip_ = false; clipReset_ = false; }
    for (int i = 0; i < frames; ++i) {
        double g[2] = {0.0, 0.0};
        for (int c = 0; c < 2; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const int ic = std::min(c, nch - 1);
            double k = ext ? static_cast<double>(side[std::min(c, sideCh - 1)][i]) : static_cast<double>(in[ic][i]);
            k = lf_[ci][1].tick(lf_[ci][0].tick(k));
            ms_[ci] += (k * k - ms_[ci]) * msC_;
            const double rms = std::sqrt(2.0 * ms_[ci]), pk = std::fabs(k); // a sine's RMS reads as its peak
            const double det = wt == kNormal ? rms : wt == kStrong ? pk : 0.5 * (rms + pk);
            g[c] = core_[ci].tick(det);
        }
        const double mx = std::max(g[0], g[1]);
        const double m = mk_.next();
        for (int c = 0; c < 2; ++c) gr_[static_cast<std::size_t>(c)] = compIn ? (1.0 - link) * g[c] + link * mx : 0.0;
        for (int c = 0; c < nch; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = in[c][i];
            double y = warm_[ci].tick(x * dbToLin(-gr_[ci]) * m);
            if (bypass) y = x;
            if (std::fabs(y) > 1.0) clip_ = true;
            vuIn_[ci] += (x * x - vuIn_[ci]) * vuC_;
            vuOut_[ci] += (y * y - vuOut_[ci]) * vuC_;
            out[c][i] = static_cast<float>(y);
        }
        if (nch == 1) { vuIn_[1] = vuIn_[0]; vuOut_[1] = vuOut_[0]; }
    }
}

void BusFoundryEngine::publish(hem::rack::Telemetry& t) {
    const int mode = static_cast<int>(std::lround(P(kVuMode)));
    for (int c = 0; c < 2; ++c) {
        const std::size_t ci = static_cast<std::size_t>(c);
        double v;
        if (mode == kVuGr) v = -gr_[ci];
        else v = 10.0 * std::log10(std::max(2.0 * (mode == kVuIn ? vuIn_[ci] : vuOut_[ci]), 1e-20)) + 18.0;
        t.set(c == 0 ? kTVuL : kTVuR, static_cast<float>(v));
        t.set(c == 0 ? kTGrL : kTGrR, static_cast<float>(gr_[ci]));
    }
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    t.set(kTAutoMk, static_cast<float>(autoMk_));
}

} // namespace hem::busfoundry
