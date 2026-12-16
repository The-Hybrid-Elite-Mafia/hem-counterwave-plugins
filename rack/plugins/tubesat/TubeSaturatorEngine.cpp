// HEM Analog Tube Saturator - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TubeSaturatorEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::tubesat {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
// per tube type: bias at SATURATION 100 %
constexpr double kBias[3] = {0.45, 0.30, 0.38};
constexpr double kModeGain[3] = {1.0, 4.0, 16.0};
} // namespace

void TubeSaturatorEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    for (auto& o : ovs_) o.setFactorLog2(2);
    for (auto& d : dry_) d.prepare(64);
    for (auto& d : lin_) d.prepare(64);
    byStep_ = 1.0 / (0.010 * fs);
    vuC_ = coefFor(300.0, fs);
    gC_ = coefFor(120.0, fs);
    dcR_ = std::exp(-2.0 * kPi * 3.0 / fs);
    dirty_ = true;
    configure();
    reset();
}

void TubeSaturatorEngine::reset() {
    for (auto& o : ovs_) o.reset();
    for (auto& d : dry_) d.reset();
    for (auto& d : lin_) d.reset();
    for (auto* a : {&hp_, &lp_, &lo_, &hi_})
        for (auto& q : *a) q.reset();
    dcX_.fill(0.0);
    dcY_.fill(0.0);
    vu_.fill(0.0);
    glow_.fill(0.0);
    ring_.fill(0.0f);
    byMix_ = (bypass_ || !power_) ? 1.0 : 0.0;
}

void TubeSaturatorEngine::setParam(int i, double v) {
    const int n = static_cast<int>(std::lround(v));
    switch (i) {
    case kInput: inDb_ = v; break;
    case kDrive: drive_ = std::clamp(v, 0.0, 10.0); break;
    case kSaturation: sat_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kTone: toneDb_ = v; break;
    case kMix: mix_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kOutput: outDb_ = v; break;
    case kPower: power_ = v >= 0.5; break;
    case kBypass: bypass_ = v >= 0.5; break;
    case kTubeType: type_ = std::clamp(n, 0, 2); break;
    case kMode: mode_ = std::clamp(n, 0, 2); break;
    case kHpf: hpf_ = v; break;
    case kLpf: lpf_ = v; break;
    default: return;
    }
    dirty_ = true;
}

// the tube's own transfer curve
double TubeSaturatorEngine::tubeCurve(double u) const {
    switch (type_) {
    case k12AU7: return u / std::sqrt(1.0 + u * u);                         // low-mu: rounder, more headroom
    case kECC83: return u >= 0.0 ? std::tanh(u) : 1.25 * std::tanh(u / 1.25); // grid side softer than the cut-off side
    default: return std::tanh(u);                                             // 12AX7
    }
}

// the tube's curve followed by the mode's extra clipping
double TubeSaturatorEngine::curve(double u) const {
    double y = tubeCurve(u);
    switch (mode_) {
    case kDist: y = 1.3 * y / std::pow(1.0 + std::pow(std::fabs(1.3 * y), 4.0), 0.25); break;
    case kFuzz: {
        // rectifier-style: the positive half clips hard at 0.9, the negative half at 0.55 (strong even harmonics)
        const double p = 0.9, q = 0.55;
        y = y >= 0.0 ? p * std::tanh(3.0 * y / p) : q * std::tanh(3.0 * y / q);
        break;
    }
    default: break;
    }
    return y;
}

double TubeSaturatorEngine::shape(double x) const { return (curve(G_ * x + b_) - fb_) * norm_; }

void TubeSaturatorEngine::configure() {
    G_ = dbToLin(drive_ * 3.6) * kModeGain[mode_];
    b_ = sat_ * kBias[type_];
    fb_ = curve(b_);
    // slope of the tube's own curve at the bias point (numerically: the curve is smooth there). The output is
    // normalised by it and by sqrt(DRIVE gain) only: a fully driven signal leaves at the same level in every MODE (the
    // curves all top out near 1), while DIST / FUZZ lift quiet passages more, like the pedals do
    const double e = 1e-5;
    const double d = (tubeCurve(b_ + e) - tubeCurve(b_ - e)) / (2.0 * e);
    const double gd = dbToLin(drive_ * 3.6);
    norm_ = 1.0 / (std::max(d, 1e-6) * std::sqrt(gd));
    ssG_ = (curve(b_ + e) - curve(b_ - e)) / (2.0 * e) * G_ * norm_;
    active_ = drive_ > 0.0 || sat_ > 0.0 || mode_ != kOd;
    hpOn_ = hpf_ > kHpfOff * 1.01;
    lpOn_ = lpf_ < kLpfOff * 0.99;
    toneOn_ = std::fabs(toneDb_) > 0.01;
    const Coefs hc = bilinear(proto::highPass(0.70710678118654752), 2.0 * kPi * std::min(hpf_, 0.45 * fs_) / fs_);
    const Coefs lc = bilinear(proto::lowPass(0.70710678118654752), 2.0 * kPi * std::min(lpf_, 0.45 * fs_) / fs_);
    const Coefs ls = bilinear(proto::lowShelf(-toneDb_ / 2.0, 0.6), 2.0 * kPi * 800.0 / fs_);
    const Coefs hs = bilinear(proto::highShelf(toneDb_ / 2.0, 0.6), 2.0 * kPi * 800.0 / fs_);
    for (int c = 0; c < 2; ++c) {
        hp_[static_cast<std::size_t>(c)].c = hc;
        lp_[static_cast<std::size_t>(c)].c = lc;
        lo_[static_cast<std::size_t>(c)].c = ls;
        hi_[static_cast<std::size_t>(c)].c = hs;
    }
    inG_ = dbToLin(inDb_);
    outG_ = dbToLin(outDb_);
    dirty_ = false;
}

void TubeSaturatorEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const int lat = 48;
    const bool off = !power_;
    // POWER off and faded out: dry (latency-aligned), DSP idle, tubes dark
    if (off && byMix_ >= 1.0) {
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < 2; ++c) {
                const auto cc = static_cast<std::size_t>(c);
                const float x = in[c < nch ? c : 0][i];
                dry_[cc].push(x);
                const float y = dry_[cc].tap(lat);
                if (c < nch) out[c][i] = y;
                inM_[cc].push(x);
                outM_[cc].push(y);
                vu_[cc] += (static_cast<double>(y) * y - vu_[cc]) * vuC_;
            }
        for (auto& g : glow_) g *= 0.8;
        return;
    }
    const bool wantDry = off || bypass_;
    for (int i = 0; i < frames; ++i) {
        byMix_ = wantDry ? std::min(1.0, byMix_ + byStep_) : std::max(0.0, byMix_ - byStep_);
        for (int c = 0; c < 2; ++c) {
            const auto cc = static_cast<std::size_t>(c);
            const float xin = in[c < nch ? c : 0][i];
            inM_[cc].push(xin);
            dry_[cc].push(xin);
            const double dry = dry_[cc].tap(lat);
            double v = xin * inG_;
            if (hpOn_) v = hp_[cc].tick(v);
            double sh;
            if (active_) {
                const double pre = v;
                sh = ovs_[cc].tick(v, [this](double s) { return shape(s); });
                // DC blocker (the bias leaves a little offset on loud passages)
                const double o = sh - dcX_[cc] + dcR_ * dcY_[cc];
                dcX_[cc] = sh;
                dcY_[cc] = o;
                sh = o;
                if (c == 0) {
                    glow_[0] += (std::min(1.0, std::fabs(pre) * G_ * 0.5) - glow_[0]) * gC_;
                    glow_[1] += (std::min(1.0, std::fabs(curve(G_ * pre + b_) - fb_)) - glow_[1]) * gC_;
                }
            } else {
                lin_[cc].push(static_cast<float>(v));
                sh = lin_[cc].tap(lat);
                if (c == 0) glow_[0] += (0.0 - glow_[0]) * gC_, glow_[1] += (0.0 - glow_[1]) * gC_;
            }
            if (lpOn_) sh = lp_[cc].tick(sh);
            if (toneOn_) sh = hi_[cc].tick(lo_[cc].tick(sh));
            double y = (mix_ >= 1.0 ? sh : dry * inG_ + mix_ * (sh - dry * inG_)) * outG_;
            if (byMix_ > 0.0) y = byMix_ >= 1.0 ? dry : y + (dry - y) * byMix_;
            if (c < nch) out[c][i] = static_cast<float>(y);
            outM_[cc].push(static_cast<float>(y));
            vu_[cc] += (y * y - vu_[cc]) * vuC_;
            if (c == 0) {
                glow_[2] += (std::min(1.0, std::fabs(y) * 1.5) * (active_ ? 1.0 : 0.25) - glow_[2]) * gC_;
                ring_[static_cast<std::size_t>(ringPos_)] = static_cast<float>(y);
                ringPos_ = (ringPos_ + 1) & 1023;
            }
        }
    }
}

void TubeSaturatorEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    for (int c = 0; c < 2; ++c)
        t.set(kTVuL + c, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[static_cast<std::size_t>(c)], 1e-20)) + 18.0));
    for (int k = 0; k < 3; ++k) t.set(kTGlow1 + k, static_cast<float>(glow_[static_cast<std::size_t>(k)]));
    t.set(kTDriveDb, static_cast<float>(20.0 * std::log10(G_)));
    // scope: the newest 512 samples, starting at a rising zero crossing when there is one (a still picture), every 2nd
    int start = (ringPos_ - 1024 + 1024) & 1023; // oldest
    for (int k = 0; k < 512; ++k) {
        const int a = (start + k) & 1023, b = (a + 1) & 1023;
        if (ring_[static_cast<std::size_t>(a)] <= 0.0f && ring_[static_cast<std::size_t>(b)] > 0.0f) { start = b; break; }
    }
    for (int k = 0; k < kScopeN; ++k) t.set(kTScope + k, ring_[static_cast<std::size_t>((start + 2 * k) & 1023)]);
}

} // namespace hem::tubesat
