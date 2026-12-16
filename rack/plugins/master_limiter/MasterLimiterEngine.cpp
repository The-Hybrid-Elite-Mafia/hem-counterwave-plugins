// HEM Master Limiter - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterLimiterEngine.h"

#include <algorithm>
#include <cmath>

namespace hem::mlim {
using namespace hem::dsp;

void MasterLimiterEngine::prepare(double fs, int, int) {
    fs_ = fs;
    lookBase_ = static_cast<int>(std::ceil(0.010 * fs)) + dsp::TruePeak::kDelay;
    for (int c = 0; c < 2; ++c) {
        dl_[static_cast<std::size_t>(c)].prepare(lookBase_ * 8 + 8);
        la_[static_cast<std::size_t>(c)].prepare(lookBase_ * 8 + 8);
        inM_[static_cast<std::size_t>(c)].prepare(fs);
        outM_[static_cast<std::size_t>(c)].prepare(fs);
    }
    vuCoef_ = coefFor(300.0, fs);
    osActive_ = -1;
    dirty_ = true;
    configure();
    reset();
}

void MasterLimiterEngine::reset() {
    for (int c = 0; c < 2; ++c) {
        const std::size_t i = static_cast<std::size_t>(c);
        os_[i].reset();
        osB_[i].reset();
        dl_[i].reset();
        detTp_[i].reset();
        la_[i].reset();
        sat_[i].reset();
        inTp_[i].reset();
        outTp_[i].reset();
        g_[i] = 1.0;
        inMs_[i] = outMs_[i] = 0.0;
    }
    sustain_ = 0.0;
}

void MasterLimiterEngine::setParam(int i, double v) {
    switch (i) {
    case kThreshold: drive_ = dbToLin(-v); break;
    case kCeiling: ceil_ = dbToLin(v); break;
    case kRelease: relMs_ = v; break;
    case kLookahead: lookMs_ = v; break;
    case kCharacter: character_ = static_cast<int>(v); break;
    case kInGain: inGain_ = dbToLin(v); break;
    case kOutGain: outGain_ = dbToLin(v); break;
    case kTruePeak: truePeak_ = v >= 0.5; break;
    case kIsp: isp_ = v >= 0.5; break;
    case kDither: dither_ = v >= 0.5; break;
    case kBitDepth: bits_ = v < 0.5 ? 16 : (v < 1.5 ? 20 : 24); break;
    case kMode: mode_ = static_cast<int>(v); break;
    case kOversampling: osLog2_ = static_cast<int>(v); break;
    case kReleaseMode: relMode_ = static_cast<int>(v); break;
    case kLink: link_ = static_cast<int>(v); break;
    default: break;
    }
    dirty_ = true;
}

void MasterLimiterEngine::configure() {
    if (osLog2_ != osActive_) {
        for (auto& o : os_) { o.setFactorLog2(osLog2_); o.reset(); }
        for (auto& o : osB_) { o.setFactorLog2(osLog2_); o.reset(); }
        for (auto& d : dl_) d.reset();
        for (auto& l : la_) l.reset();
        for (auto& t : detTp_) t.reset();
        osActive_ = osLog2_;
    }
    F_ = 1 << osLog2_;
    rate_ = fs_ * F_;
    Dmax_ = lookBase_ * F_;
    const int tpDelay = dsp::TruePeak::kDelay * F_;
    W_ = std::clamp(static_cast<int>(std::lround(lookMs_ * 0.001 * rate_)), 1, Dmax_ - tpDelay);
    d1_ = Dmax_ - W_ + 1;
    // average length: PUNCH attacks 4x faster (transient fronts survive), TRANSPARENT uses the whole window
    const int B = character_ == kPunch ? std::max(1, W_ / 4) : W_;
    for (auto& l : la_) l.setWindow(W_, B);
    double rel = relMs_;
    if (relMode_ == kFast) rel *= 0.35;
    else if (relMode_ == kSlow) rel *= 3.0;
    if (mode_ == kTransparent) rel *= 1.4;
    else if (mode_ == kLoud) rel *= 0.6;
    relCoef_ = coefFor(rel, rate_);
    susCoef_ = coefFor(500.0, rate_);
    dirty_ = false;
}

// stage 1 (oversampled on its own): drive into the character / LOUD clipper. Its harmonics are filtered out before
// the limiter sees the signal, so the limiter works on a band-limited waveform and its output does not overshoot.
inline void MasterLimiterEngine::colour(double& l, double& r) {
    const double c = ceil_;
    double x[2] = {l * drive_, r * drive_};
    for (int ch = 0; ch < 2; ++ch) {
        double& v = x[ch];
        switch (character_) {
        case kAnalog: v = c * sat_[static_cast<std::size_t>(ch)].tick(0.6 * v / c) / 0.6; break; // tube-ish soft knee
        case kModern: { // soft clip above 80 % of the ceiling, flat to 1.05x
            const double k = 0.8 * c, a = std::fabs(v);
            if (a > k) {
                const double t = std::min((a - k) / (0.5 * c), 1.0);
                v = std::copysign(k + (0.25 * c) * (2.0 * t - t * t), v);
            }
            break;
        }
        case kAggressive: v = std::clamp(v, -1.122 * c, 1.122 * c); break; // hard clip 1 dB over: the limiter takes the rest
        default: break;
        }
        if (mode_ == kLoud) v = 1.26 * c * std::tanh(v / (1.26 * c)); // LOUD: soft pre-clip of the top 2 dB
    }
    l = x[0];
    r = x[1];
}

// stage 2 (oversampled on its own): the lookahead limiter
inline void MasterLimiterEngine::frame(double& l, double& r) {
    const double c = ceil_;
    dl_[0].push(static_cast<float>(l));
    dl_[1].push(static_cast<float>(r));
    // detector: the sample d1 pushes ago (true-peak estimate when asked for and not already oversampled 4x+)
    const bool tp = truePeak_ && F_ < 4;
    const int tap = tp ? d1_ - dsp::TruePeak::kDelay * F_ : d1_;
    double a = dl_[0].tap(tap), b = dl_[1].tap(tap);
    if (link_ == kMid) { const double m = 0.5 * (a + b), s = 0.5 * (a - b); a = m; b = s; }
    double pa = tp ? detTp_[0].tick(a) : std::fabs(a);
    double pb = tp ? detTp_[1].tick(b) : std::fabs(b);
    double ra = 1.0, rb = 1.0;
    if (link_ == kLinked) {
        const double p = std::max(pa, pb);
        ra = rb = p > c ? c / p : 1.0;
    } else if (link_ == kSide) {
        ra = pa > c ? c / pa : 1.0;
        rb = pb > c ? c / pb : 1.0;
    } else { // M/S: reduce the mid first so |gm*M| + |S| <= ceiling; only touch the side if it alone is over
        if (pa + pb > c) {
            if (pb < c * 0.98) { ra = std::max(0.0, (c - pb) / std::max(pa, 1e-12)); rb = 1.0; }
            else ra = rb = c / (pa + pb);
        }
    }
    const double ga = la_[0].push(ra), gb = link_ == kLinked ? ga : la_[1].push(rb);
    // release: follow down at once (the lookahead already ramped it), recover with the release time.
    // AUTO: sustained limiting releases up to 2x slower, a lone peak recovers about 3x faster (adaptive).
    double coef = relCoef_;
    if (relMode_ == kAuto) {
        sustain_ += ((g_[0] < 0.89 ? 1.0 : 0.0) - sustain_) * susCoef_;
        coef = std::min(1.0, relCoef_ / (0.35 + 1.65 * sustain_));
    }
    for (int k = 0; k < 2; ++k) {
        const double t = k == 0 ? ga : gb;
        double& g = g_[static_cast<std::size_t>(k)];
        g = t < g ? t : g + (t - g) * coef;
    }
    const double dA = dl_[0].tap(Dmax_), dB = dl_[1].tap(Dmax_);
    if (link_ == kMid) {
        const double m = 0.5 * (dA + dB) * g_[0], s = 0.5 * (dA - dB) * g_[1];
        l = m + s;
        r = m - s;
    } else {
        l = dA * g_[0];
        r = dB * (link_ == kLinked ? g_[0] : g_[1]);
    }
}

void MasterLimiterEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const double lsb = std::ldexp(1.0, -(bits_ - 1));
    float grMax = 0.0f;
    for (int i = 0; i < frames; ++i) {
        double x[2];
        for (int c = 0; c < 2; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            x[c] = in[std::min(c, channels - 1)][i] * inGain_;
            const double pk = isp_ ? inTp_[ci].tick(x[c]) : std::fabs(x[c]);
            inM_[ci].push(static_cast<float>(pk));
            inMs_[ci] += (x[c] * x[c] - inMs_[ci]) * vuCoef_;
        }
        double uL[8], uR[8];
        os_[0].up(x[0], uL);
        os_[1].up(x[1], uR);
        for (int k = 0; k < F_; ++k) colour(uL[k], uR[k]);
        x[0] = os_[0].down(uL);
        x[1] = os_[1].down(uR);
        osB_[0].up(x[0], uL);
        osB_[1].up(x[1], uR);
        for (int k = 0; k < F_; ++k) frame(uL[k], uR[k]);
        double y[2] = {osB_[0].down(uL), osB_[1].down(uR)};
        for (int c = 0; c < 2; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            double v = y[c];
            if (mode_ == kBrickwall) v = std::clamp(v, -ceil_, ceil_); // last-sample safety: never over the ceiling
            v *= outGain_;
            if (dither_) { // TPDF dither at the chosen word length, then quantise
                rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
                const double r1 = (rng_ & 0xFFFF) / 65536.0, r2 = (rng_ >> 16) / 65536.0;
                v = std::round((v + (r1 - r2) * lsb) / lsb) * lsb;
            }
            v = std::clamp(v, -1.0, 1.0); // never past digital full scale
            if (c < channels) out[c][i] = static_cast<float>(v);
            const double pk = isp_ ? outTp_[ci].tick(v) : std::fabs(v);
            outM_[ci].push(static_cast<float>(pk));
            outMs_[ci] += (v * v - outMs_[ci]) * vuCoef_;
        }
        grMax = std::max(grMax, static_cast<float>(-linToDb(std::min(g_[0], g_[1]))));
    }
    grDb_ = grMax;
    grMaxBlock_ = std::max(grMaxBlock_, grMax);
}

void MasterLimiterEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInVu, static_cast<float>(10.0 * std::log10(0.5 * (inMs_[0] + inMs_[1]) + 1e-20) + 3.0));  // sine RMS reads as its peak
    t.set(kTOutVu, static_cast<float>(10.0 * std::log10(0.5 * (outMs_[0] + outMs_[1]) + 1e-20) + 3.0));
    t.set(kTGr, static_cast<float>(grDb_));
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTGrMax, grMaxBlock_);
    grMaxBlock_ = 0.0f;
}

} // namespace hem::mlim
