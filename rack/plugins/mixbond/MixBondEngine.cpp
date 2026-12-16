// HEM MixBond - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MixBondEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::mixbond {
using namespace hem::dsp;

namespace {
constexpr double kKnee = 4.0;      // dB: a soft knee just wide enough to make the threshold smooth
constexpr double kDrive = 0.5;     // analog stage: tanh drive (0 dBFS peaks see -0.7 dB, -18 dBFS sees 0.00 dB)
constexpr double kBias = 0.08;     // analog stage: asymmetry -> a touch of 2nd harmonic
// small-signal gain of the biased curve is sech^2(bias): divide it out so quiet material passes at exactly unity
const double kSatNorm = 1.0 / (kDrive * (1.0 - std::tanh(kBias) * std::tanh(kBias)));
inline double sat(AdaaTanh& a, double x) { return (a.tick(kDrive * x + kBias) - std::tanh(kBias)) * kSatNorm; }
} // namespace

void MixBondEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    byStep_ = 1.0 / (0.010 * fs);
    pkHoldLen_ = static_cast<int>(0.010 * fs);
    pkFall_ = std::exp(-1.0 / (0.003 * fs));
    dcR_ = std::exp(-2.0 * std::numbers::pi * 3.0 / fs); // 3 Hz DC blocker after the asymmetric analog stage
    dirty_ = true;
    configure();
    reset();
}

void MixBondEngine::reset() {
    for (auto& b : hp_) b.reset();
    for (auto& s : sat_) s.reset();
    gr_ = grF_ = grSlow_ = grMax_ = 0.0;
    pk_ = 0.0;
    pkHold_ = 0;
    dcX_ = {0.0, 0.0};
    dcY_ = {0.0, 0.0};
    fadeP_ = fade_ ? 0.0 : 1.0;
    fadeG_ = std::sin(fadeP_ * std::numbers::pi / 2.0);
    byMix_ = bypass_ ? 1.0 : 0.0;
}

void MixBondEngine::setParam(int i, double v) {
    switch (i) {
    case kThreshold: thr_ = v + kThresholdOffset; break;
    case kMakeup: makeup_ = dbToLin(v); break;
    case kAttack: attack_ = std::clamp(static_cast<int>(std::lround(v)), 0, 5); break;
    case kRelease: release_ = std::clamp(static_cast<int>(std::lround(v)), 0, 4); break;
    case kRatio: ratio_ = kRatios[std::clamp(static_cast<int>(std::lround(v)), 0, 2)]; break;
    case kScHpf: scHp_ = v >= 0.5; break;
    case kScHpfFreq: hpHz_ = v; break;
    case kExtSc: ext_ = v >= 0.5; break;
    case kFadeTime: fadeT_ = v; break;
    case kFade: fade_ = v >= 0.5; break;
    case kMix: mix_ = v / 100.0; break;
    case kTrim: trim_ = dbToLin(v); break;
    case kAnalog: analog_ = v >= 0.5; break;
    case kCompIn: compIn_ = v >= 0.5; break;
    case kMasterBypass: bypass_ = v >= 0.5; break;
    default: return;
    }
    dirty_ = true;
}

void MixBondEngine::configure() {
    const Coefs c = bilinear(proto::highPass(0.70710678118654752), 2.0 * std::numbers::pi * hpHz_ / fs_);
    for (auto& b : hp_) b.c = c;
    aC_ = coefFor(kAttackMs[attack_], fs_);
    rC_ = release_ < kRelAuto ? coefFor(kReleaseS[release_] * 1000.0, fs_) : coefFor(100.0, fs_);
    // AUTO: a fast (0.1 s) release for short peaks plus a slow (1.2 s) one that only builds up under sustained
    // compression (300 ms to engage), the gain follows whichever asks for more reduction
    rFast_ = coefFor(100.0, fs_);
    rSlow_ = coefFor(1200.0, fs_);
    aSlow_ = coefFor(300.0, fs_);
    dirty_ = false;
}

void MixBondEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    if (side && sideCh > 0) {
        double e = 0.0;
        for (int i = 0; i < frames; ++i) e += static_cast<double>(side[0][i]) * side[0][i];
        if (e > 1e-9 * frames) extHold_ = static_cast<int>(fs_ * 0.5);
    }
    keyExt_ = ext_ && side && extHold_ > 0;
    extHold_ = std::max(0, extHold_ - frames);
    const double fadeStep = 1.0 / (std::max(0.1, fadeT_) * fs_);
    const double slope = 1.0 - 1.0 / ratio_;
    grMaxBlock_ = 0.0f;
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : xl;
        inM_[0].push(static_cast<float>(xl));
        inM_[1].push(static_cast<float>(xr));
        // ---- detector (stereo-linked peak, optionally high-passed / from the side-chain)
        double dl = keyExt_ ? side[0][i] : xl, dr = keyExt_ ? side[sideCh > 1 ? 1 : 0][i] : xr;
        if (scHp_) {
            dl = hp_[0].tick(dl);
            dr = hp_[1].tick(dr);
        }
        const double d = std::max(std::fabs(dl), std::fabs(dr));
        if (d >= pk_) {
            pk_ = d;
            pkHold_ = pkHoldLen_;
        } else if (pkHold_ > 0) {
            --pkHold_;
        } else {
            pk_ = std::max(d, pk_ * pkFall_);
        }
        const double lvl = 20.0 * std::log10(std::max(pk_, 1e-9));
        const double over = lvl - thr_;
        double target;
        if (over <= -kKnee / 2) target = 0.0;
        else if (over >= kKnee / 2) target = slope * over;
        else target = slope * (over + kKnee / 2) * (over + kKnee / 2) / (2.0 * kKnee);
        if (!compIn_) target = 0.0;
        // ---- ballistics in dB
        if (release_ == kRelAuto) {
            grF_ += (target - grF_) * (target > grF_ ? aC_ : rFast_);
            grSlow_ += (grF_ - grSlow_) * (grF_ > grSlow_ ? aSlow_ : rSlow_);
            gr_ = std::max(grF_, grSlow_);
        } else {
            gr_ += (target - gr_) * (target > gr_ ? aC_ : rC_);
            grF_ = grSlow_ = gr_;
        }
        grMaxBlock_ = std::max(grMaxBlock_, static_cast<float>(gr_));
        const double g = dbToLin(-gr_) * makeup_;
        double yl = xl * g, yr = xr * g;
        if (mix_ < 1.0) {
            yl = xl + mix_ * (yl - xl);
            yr = xr + mix_ * (yr - xr);
        }
        if (analog_) {
            yl = sat(sat_[0], yl);
            yr = sat(sat_[1], yr);
            const double l0 = yl - dcX_[0] + dcR_ * dcY_[0], r0 = yr - dcX_[1] + dcR_ * dcY_[1];
            dcX_ = {yl, yr};
            dcY_ = {l0, r0};
            yl = l0;
            yr = r0;
        }
        // ---- auto-fade (equal-power curve over FADE TIMER seconds; switching FADE off fades back in)
        fadeP_ = fade_ ? std::max(0.0, fadeP_ - fadeStep) : std::min(1.0, fadeP_ + fadeStep);
        fadeG_ = std::sin(fadeP_ * std::numbers::pi / 2.0);
        const double post = trim_ * fadeG_;
        yl *= post;
        yr *= post;
        // ---- master bypass: 10 ms crossfade to the untouched input
        byMix_ = bypass_ ? std::min(1.0, byMix_ + byStep_) : std::max(0.0, byMix_ - byStep_);
        if (byMix_ > 0.0) {
            yl = byMix_ >= 1.0 ? xl : yl + (xl - yl) * byMix_;
            yr = byMix_ >= 1.0 ? xr : yr + (xr - yr) * byMix_;
        }
        out[0][i] = static_cast<float>(yl);
        if (nch > 1) out[1][i] = static_cast<float>(yr);
        outM_[0].push(static_cast<float>(yl));
        outM_[1].push(static_cast<float>(yr));
    }
    grMax_ = std::max(grMax_ * 0.97, static_cast<double>(grMaxBlock_));
}

void MixBondEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTGr, static_cast<float>(gr_));
    t.set(kTGrMax, static_cast<float>(grMax_));
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTFade, static_cast<float>(fadeG_));
    t.set(kTKeyExt, keyExt_ ? 1.0f : 0.0f);
    t.set(kTFading, fade_ ? 1.0f : 0.0f);
}

} // namespace hem::mixbond
