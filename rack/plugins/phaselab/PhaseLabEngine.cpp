// HEM Stereo Phase Lab - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PhaseLabEngine.h"

#include <algorithm>
#include <cmath>

namespace hem::phaselab {
using namespace hem::dsp;

void PhaseLabEngine::prepare(double fs, int, int) {
    fs_ = fs;
    width_.setTime(20.0, fs);
    gl_.setTime(20.0, fs);
    gr_.setTime(20.0, fs);
    corr_.prepare(fs);
    for (auto& r : rms_) r.prepare(fs);
    for (auto& p : pk_) p.prepare(fs);
    gon_.step = std::max(1, static_cast<int>(fs / 12000.0));
    dirty_ = true;
    reset();
}

void PhaseLabEngine::reset() {
    for (auto& h : sideHp_) h.reset();
    corr_.reset();
    double l = 1, r = 1;
    hem::stereo::balanceGains(P(kBalance) / 100.0, l, r);
    const double o = dbToLin(P(kOutput));
    gl_.snap(l * o);
    gr_.snap(r * o);
    width_.snap(P(kWidth) / 100.0);
}

void PhaseLabEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    dirty_ = true;
}

void PhaseLabEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const int nch = std::clamp(channels, 1, 2);
    if (dirty_) {
        dirty_ = false;
        for (auto& h : sideHp_) h.set(P(kMonoBass), fs_);
        double l = 1, r = 1;
        hem::stereo::balanceGains(P(kBalance) / 100.0, l, r);
        const double o = dbToLin(P(kOutput));
        gl_.target = l * o;
        gr_.target = r * o;
        width_.target = P(kWidth) / 100.0;
    }
    const bool invL = P(kInvertL) > 0.5, invR = P(kInvertR) > 0.5, swap = P(kSwap) > 0.5, mono = P(kMono) > 0.5;
    const bool monoBass = P(kMonoBassOn) > 0.5;
    for (int i = 0; i < frames; ++i) {
        double l = in[0][i], r = nch > 1 ? in[1][i] : in[0][i];
        pk_[0].push(static_cast<float>(l));
        pk_[1].push(static_cast<float>(r));
        rms_[0].push(l);
        rms_[1].push(r);
        if (invL) l = -l;
        if (invR) r = -r;
        if (swap) std::swap(l, r);
        const double m = 0.5 * (l + r);
        double s = 0.5 * (l - r);
        if (monoBass) s = sideHp_[0].tick(s);
        s *= width_.next();
        if (mono) s = 0.0;
        l = (m + s) * gl_.next();
        r = (m - s) * gr_.next();
        if (nch == 1) l = 0.5 * (l + r);
        out[0][i] = static_cast<float>(l);
        if (nch > 1) out[1][i] = static_cast<float>(r);
        pk_[2].push(static_cast<float>(l));
        pk_[3].push(static_cast<float>(nch > 1 ? r : l));
        rms_[2].push(l);
        rms_[3].push(nch > 1 ? r : l);
        corr_.push(l, nch > 1 ? r : l);
        gon_.push(l, nch > 1 ? r : l);
    }
}

void PhaseLabEngine::publish(hem::rack::Telemetry& t) {
    for (int k = 0; k < 2; ++k) {
        t.set(kTInPkL + k, pk_[static_cast<std::size_t>(k)].db());
        t.set(kTInRmsL + k, static_cast<float>(rms_[static_cast<std::size_t>(k)].db()));
        t.set(kTOutPkL + k, pk_[static_cast<std::size_t>(k + 2)].db());
        t.set(kTOutRmsL + k, static_cast<float>(rms_[static_cast<std::size_t>(k + 2)].db()));
    }
    t.set(kTCorr, static_cast<float>(corr_.value()));
    for (int k = 0; k < kGonN; ++k) {
        const std::size_t s = static_cast<std::size_t>((gon_.pos + k) % kGonN);
        t.set(kTGonL + k, gon_.l[s]);
        t.set(kTGonR + k, gon_.r[s]);
    }
}

} // namespace hem::phaselab
