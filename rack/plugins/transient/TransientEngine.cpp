// HEM Transient Shaper - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TransientEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::trans {
using namespace hem::dsp;

namespace {
inline double env(double e, double x, double a, double r) { return e + (x - e) * (x > e ? a : r); }
inline double db(double x) { return 20.0 * std::log10(std::max(x, 1e-9)); }
} // namespace

void TransientEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    vuCoef_ = coefFor(300.0, fs);
    // peak rider: hold each peak 12 ms (longer than half a cycle of anything above 42 Hz, so a steady note reads as a
    // flat line), then fall with a 4 ms time constant
    holdLen_ = static_cast<int>(0.012 * fs);
    fall_ = std::exp(-1.0 / (0.004 * fs));
    cFa_ = coefFor(0.1, fs);
    cSa_ = coefFor(20.0, fs);                 // slow attack: the hit's first 20 ms read as "transient"
    cFr_ = coefFor(40.0, fs);
    cRr_ = coefFor(30.0, fs);
    cSr_ = coefFor(400.0, fs);                // slow release: the ring-out after the hit reads as "sustain"
    dirty_ = true;
    configure();
    reset();
}

void TransientEngine::reset() {
    for (auto& b : hp_) b.reset();
    pk_ = fA_ = sA_ = fR_ = sR_ = 0.0;
    hold_ = 0;
    gDb_ = gSm_ = attAmt_ = susAmt_ = 0.0;
    inMs_ = outMs_ = 0.0;
}

void TransientEngine::setParam(int i, double v) {
    switch (i) {
    case kAttack: attack_ = v; break;
    case kSustain: sustain_ = v; break;
    case kSensitivity: sens_ = v / 100.0; break;
    case kWidth: width_ = v / 100.0; break;
    case kMix: mix_ = v / 100.0; break;
    case kMode: mode_ = static_cast<int>(v); break;
    case kDetection: det_ = static_cast<int>(v); break;
    case kHpf: hpf_ = v >= 0.5; break;
    case kHpfFreq: hpfHz_ = v; break;
    default: return;
    }
    dirty_ = true;
}

void TransientEngine::configure() {
    const Coefs c = bilinear(proto::highPass(0.70710678118654752), 2.0 * std::numbers::pi * hpfHz_ / fs_);
    for (auto& b : hp_) b.c = c;
    dirty_ = false;
}

void TransientEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    if (side && sideCh > 0) {
        double e = 0.0;
        for (int i = 0; i < frames; ++i) e += static_cast<double>(side[0][i]) * side[0][i];
        if (e > 1e-9 * frames) extHold_ = static_cast<int>(fs_ * 0.5);
    }
    extActive_ = extHold_ > 0;
    extHold_ = std::max(0, extHold_ - frames);
    const bool useExt = det_ == kExt && extActive_ && side;
    // SENSITIVITY: how many dB of envelope difference make a "full" transient (30 dB at 0 %, 3 dB at 100 %)
    const double span = 30.0 - 27.0 * sens_;
    const bool doAtt = mode_ != kSustainOnly, doSus = mode_ != kTransient;
    const double gSmooth = coefFor(0.1, fs_); // fast: the sustain gain on a dying tail must be gone by the next hit's first peak
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : xl;
        inM_[0].push(static_cast<float>(xl));
        inM_[1].push(static_cast<float>(xr));
        const double mi = 0.5 * (xl + xr);
        inMs_ += (mi * mi - inMs_) * vuCoef_;
        // detector
        double dl, dr;
        if (useExt) {
            dl = side[0][i];
            dr = side[sideCh > 1 ? 1 : 0][i];
        } else {
            dl = xl;
            dr = xr;
        }
        if (hpf_) {
            dl = hp_[0].tick(dl);
            dr = hp_[1].tick(dr);
        }
        const double d = std::max(std::fabs(dl), std::fabs(dr));
        if (d >= pk_) {
            pk_ = d;
            hold_ = holdLen_;
        } else if (hold_ > 0) {
            --hold_;
        } else {
            pk_ = std::max(d, pk_ * fall_);
        }
        fA_ = env(fA_, pk_, cFa_, cFr_);
        sA_ = env(sA_, pk_, cSa_, cFr_);
        fR_ = env(fR_, pk_, cFa_, cRr_);
        sR_ = env(sR_, pk_, cFa_, cSr_);
        // 0.5 dB dead zone: what is left of the rider's ripple never counts as shape
        attAmt_ = sA_ > 1e-6 ? std::clamp((db(fA_) - db(sA_) - 0.5) / span, 0.0, 1.0) : 0.0;
        susAmt_ = fR_ > 1e-6 || sR_ > 1e-6 ? std::clamp((db(sR_) - db(fR_) - 0.5) / span, 0.0, 1.0) : 0.0;
        const double target = std::clamp((doAtt ? attack_ * attAmt_ : 0.0) + (doSus ? sustain_ * susAmt_ : 0.0), -40.0, 40.0);
        gSm_ += (target - gSm_) * gSmooth;
        gDb_ = gSm_;
        const double g = dbToLin(gDb_);
        double yl = xl * g, yr = xr * g;
        if (mix_ < 1.0) {
            yl = xl + mix_ * (yl - xl);
            yr = xr + mix_ * (yr - xr);
        }
        if (nch > 1 && width_ != 1.0) {
            const double m = 0.5 * (yl + yr), s = 0.5 * (yl - yr) * width_;
            yl = m + s;
            yr = m - s;
        }
        out[0][i] = static_cast<float>(yl);
        if (nch > 1) out[1][i] = static_cast<float>(yr);
        outM_[0].push(static_cast<float>(yl));
        outM_[1].push(static_cast<float>(yr));
        const double mo = 0.5 * (yl + yr);
        outMs_ += (mo * mo - outMs_) * vuCoef_;
        const float gf = static_cast<float>(gDb_);
        if (std::fabs(gf) >= std::fabs(gHold_)) {
            gHold_ = gf;
            gHoldLeft_ = static_cast<int>(fs_ * 0.8);
        } else if (--gHoldLeft_ <= 0) {
            gHold_ *= 0.9995f;
        }
    }
}

void TransientEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    // VU: 0 VU = a sine peaking at -18 dBFS
    t.set(kTInVu, static_cast<float>(10.0 * std::log10(2.0 * inMs_ + 1e-14) + 18.0));
    t.set(kTOutVu, static_cast<float>(10.0 * std::log10(2.0 * outMs_ + 1e-14) + 18.0));
    t.set(kTGain, static_cast<float>(gDb_));
    t.set(kTGainHold, gHold_);
    t.set(kTAttackAmt, static_cast<float>(attAmt_));
    t.set(kTSustainAmt, static_cast<float>(susAmt_));
    t.set(kTExtActive, extActive_ ? 1.0f : 0.0f);
}

} // namespace hem::trans
