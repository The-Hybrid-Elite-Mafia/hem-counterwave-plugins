// HEM Parametric EQ - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ParamEqEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::peq {

using namespace hem::dsp;
namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kButter4[2] = {0.5411961001461970, 1.3065629648763766}; // 4th-order Butterworth section Qs

Proto bandProto(const Settings& s, int b) {
    const double g = s.g[static_cast<std::size_t>(b)], q = effectiveQ(s, b);
    switch (kBands[static_cast<std::size_t>(b)].type) {
    case kLowShelf: return proto::lowShelf(g, q);
    case kHighShelf: return proto::highShelf(g, q);
    default: return proto::peak(g, q);
    }
}
// 1st-order analog magnitude^2 at W (normalised)
double onePoleMag2(bool high, double W) { return high ? (W * W) / (1.0 + W * W) : 1.0 / (1.0 + W * W); }
} // namespace

double effectiveQ(const Settings& s, int b) {
    const double q = s.q[static_cast<std::size_t>(b)];
    if (s.mode != kAnalog) return q;
    // proportional Q: gentle moves are broad, big moves get narrower (console-style)
    const double k = std::clamp(0.45 + std::fabs(s.g[static_cast<std::size_t>(b)]) / 15.0, 0.45, 1.6);
    return q * k;
}

double targetDb(const Settings& s, double f) {
    double m2 = 1.0;
    for (int b = 0; b < 6; ++b) {
        if (std::fabs(s.g[static_cast<std::size_t>(b)]) < 0.01) continue;
        m2 *= bandProto(s, b).mag2(f / s.f[static_cast<std::size_t>(b)]);
    }
    if (s.hpSlope < 3) {
        const double W = f / s.hpF;
        if (s.hpSlope == 0) m2 *= onePoleMag2(true, W);
        else if (s.hpSlope == 1) m2 *= proto::highPass(std::numbers::sqrt2 / 2).mag2(W);
        else m2 *= proto::highPass(kButter4[0]).mag2(W) * proto::highPass(kButter4[1]).mag2(W);
    }
    if (s.lpSlope < 3) {
        const double W = f / s.lpF;
        if (s.lpSlope == 0) m2 *= onePoleMag2(false, W);
        else if (s.lpSlope == 1) m2 *= proto::lowPass(std::numbers::sqrt2 / 2).mag2(W);
        else m2 *= proto::lowPass(kButter4[0]).mag2(W) * proto::lowPass(kButter4[1]).mag2(W);
    }
    return 10.0 * std::log10(std::max(m2, 1e-30));
}

Chain buildChain(const Settings& s, double fs) {
    Chain ch;
    const auto w = [fs](double f) { return 2.0 * kPi * std::min(f, fs * 0.499) / fs; };
    // fixed slots: 6 bands (0 dB = pass-through, skipped), then high pass, then low pass
    for (int b = 0; b < 6; ++b) {
        const bool on = std::fabs(s.g[static_cast<std::size_t>(b)]) >= 0.01;
        ch.skip[static_cast<std::size_t>(ch.n)] = !on;
        ch.c[static_cast<std::size_t>(ch.n++)] = on ? matched(bandProto(s, b), w(s.f[static_cast<std::size_t>(b)])) : dsp::Coefs{};
    }
    if (s.hpSlope == 0) ch.c[static_cast<std::size_t>(ch.n++)] = onePole(true, w(s.hpF));
    else if (s.hpSlope == 1) ch.c[static_cast<std::size_t>(ch.n++)] = matched(proto::highPass(std::numbers::sqrt2 / 2), w(s.hpF));
    else if (s.hpSlope == 2)
        for (double q : kButter4) ch.c[static_cast<std::size_t>(ch.n++)] = matched(proto::highPass(q), w(s.hpF));
    if (s.lpSlope == 0) ch.c[static_cast<std::size_t>(ch.n++)] = onePole(false, w(s.lpF));
    else if (s.lpSlope == 1) ch.c[static_cast<std::size_t>(ch.n++)] = matched(proto::lowPass(std::numbers::sqrt2 / 2), w(s.lpF));
    else if (s.lpSlope == 2)
        for (double q : kButter4) ch.c[static_cast<std::size_t>(ch.n++)] = matched(proto::lowPass(q), w(s.lpF));
    return ch;
}

double responseDb(const Settings& s, double f, double fs) {
    if (s.mode == kLinearPhase || s.mode == kMinimumPhase) return targetDb(s, f);
    const Chain ch = buildChain(s, fs);
    const double w = 2.0 * kPi * f / fs;
    double m = 1.0;
    for (int i = 0; i < ch.n; ++i) m *= ch.c[static_cast<std::size_t>(i)].mag(w);
    return 20.0 * std::log10(std::max(m, 1e-15));
}

void ParamEqEngine::prepare(double fs, int maxBlock, int channels) {
    fs_ = fs;
    maxBlock_ = maxBlock;
    (void)channels;
    const int scale = fs > 100000.0 ? 4 : (fs > 50000.0 ? 2 : 1);
    firTaps_ = 4096 * scale;
    firBlock_ = 256 * scale;
    for (auto& c : lin_) c.prepare(firBlock_, firTaps_);
    for (auto& c : minp_) c.prepare(firBlock_, firTaps_);
    const std::size_t big = static_cast<std::size_t>(firTaps_ * 4);
    bigFft_.prepare(big);
    spec_.assign(big, {});
    cep_.assign(big, {});
    ir_.assign(static_cast<std::size_t>(firTaps_), 0.0);
    for (auto& d : dry_) d.prepare(firTaps_ / 2 + firBlock_ + 8);
    pre_.prepare(fs);
    post_.prepare(fs);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    sIn_.setTime(20.0, fs);
    sOut_.setTime(20.0, fs);
    sMix_.setTime(20.0, fs);
    sIn_.snap(inGain_);
    sOut_.snap(outGain_);
    sMix_.snap(mix_);
    cur_ = target_;
    iirDirty_ = firDirty_ = true;
    firHold_ = 0;
    reset();
}

void ParamEqEngine::reset() {
    for (auto& ch : bq_)
        for (auto& b : ch) b.reset();
    for (auto& s : sat_) s.reset();
    for (auto& c : lin_) c.reset();
    for (auto& c : minp_) c.reset();
    for (auto& d : dry_) d.reset();
}

void ParamEqEngine::setParam(int i, double v) {
    if (i == kMode) { target_.mode = static_cast<int>(v); iirDirty_ = firDirty_ = true; }
    else if (i == kAnalyzer) analyzer_ = static_cast<int>(v);
    else if (i == kView) {
        view_ = static_cast<int>(v);
        // REAL-TIME = fast analyser, SPECTRUM = slow average
        const double sm = view_ == 2 ? 0.92 : 0.55;
        pre_.setSmoothing(sm);
        post_.setSmoothing(sm);
    } else if (i >= kBand0 && i < kHpFreq) {
        const int b = (i - kBand0) / 3, k = (i - kBand0) % 3;
        auto& arr = k == 0 ? target_.f : (k == 1 ? target_.g : target_.q);
        arr[static_cast<std::size_t>(b)] = v;
        iirDirty_ = firDirty_ = true;
    } else if (i == kHpFreq) { target_.hpF = v; iirDirty_ = firDirty_ = true; }
    else if (i == kHpSlope) { target_.hpSlope = static_cast<int>(v); iirDirty_ = firDirty_ = true; }
    else if (i == kLpFreq) { target_.lpF = v; iirDirty_ = firDirty_ = true; }
    else if (i == kLpSlope) { target_.lpSlope = static_cast<int>(v); iirDirty_ = firDirty_ = true; }
    else if (i == kInGain) { inGain_ = dbToLin(v); sIn_.target = inGain_; }
    else if (i == kOutGain) { outGain_ = dbToLin(v); sOut_.target = outGain_; }
    else if (i == kMix) { mix_ = v / 100.0; sMix_.target = mix_; }
}

int ParamEqEngine::latencySamples() const {
    if (target_.mode == kLinearPhase) return firTaps_ / 2 + firBlock_;
    if (target_.mode == kMinimumPhase) return firBlock_;
    return 0;
}

// Smoothly glide the IIR settings toward the target (log frequency, linear gain / Q), recomputing coefficients
// every 32 samples while moving: no zipper noise when a knob is turned or automated.
void ParamEqEngine::updateIir() {
    bool moving = false;
    const double k = 0.25;
    for (int b = 0; b < 6; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        const double lf = std::log(cur_.f[i]), lt = std::log(target_.f[i]);
        if (std::fabs(lt - lf) > 1e-4) { cur_.f[i] = std::exp(lf + (lt - lf) * k); moving = true; } else cur_.f[i] = target_.f[i];
        if (std::fabs(target_.g[i] - cur_.g[i]) > 1e-3) { cur_.g[i] += (target_.g[i] - cur_.g[i]) * k; moving = true; } else cur_.g[i] = target_.g[i];
        if (std::fabs(target_.q[i] - cur_.q[i]) > 1e-4) { cur_.q[i] += (target_.q[i] - cur_.q[i]) * k; moving = true; } else cur_.q[i] = target_.q[i];
    }
    for (double* p : {&cur_.hpF, &cur_.lpF}) {
        const double t = p == &cur_.hpF ? target_.hpF : target_.lpF;
        const double lf = std::log(*p), lt = std::log(t);
        if (std::fabs(lt - lf) > 1e-4) { *p = std::exp(lf + (lt - lf) * k); moving = true; } else *p = t;
    }
    const bool topo = cur_.hpSlope != target_.hpSlope || cur_.lpSlope != target_.lpSlope || cur_.mode != target_.mode;
    cur_.hpSlope = target_.hpSlope;
    cur_.lpSlope = target_.lpSlope;
    cur_.mode = target_.mode;
    // a band crossing 0 dB enters / leaves the chain: keep filter states aligned by position only when the layout holds
    const Chain next = buildChain(cur_, fs_);
    if (topo)
        for (auto& ch : bq_)
            for (auto& b : ch) b.reset();
    else
        for (int i = 0; i < next.n; ++i)
            if (chain_.skip[static_cast<std::size_t>(i)] && !next.skip[static_cast<std::size_t>(i)])
                for (auto& ch : bq_) ch[static_cast<std::size_t>(i)].reset(); // band switching on: start from rest
    chain_ = next;
    for (auto& ch : bq_)
        for (int i = 0; i < chain_.n; ++i) ch[static_cast<std::size_t>(i)].c = chain_.c[static_cast<std::size_t>(i)];
    iirDirty_ = moving;
}

// FIR modes: sample the exact analog target on a fine grid, then
//   LINEAR PHASE: zero-phase -> centred, windowed (Blackman) impulse of firTaps_ (latency firTaps_/2)
//   MINIMUM PHASE: real-cepstrum folding (Oppenheim & Schafer) -> minimum-phase impulse with the same magnitude
void ParamEqEngine::designFir() {
    const int N = static_cast<int>(spec_.size());
    const int L = firTaps_;
    const bool minPhase = target_.mode == kMinimumPhase;
    for (int k = 0; k <= N / 2; ++k) {
        const double f = std::max(1.0, static_cast<double>(k) * fs_ / N);
        const double db = targetDb(target_, std::min(f, fs_ * 0.5));
        const double v = minPhase ? db * std::log(10.0) / 20.0 : std::pow(10.0, db / 20.0); // log|H| or |H|
        spec_[static_cast<std::size_t>(k)] = {v, 0.0};
        if (k > 0 && k < N / 2) spec_[static_cast<std::size_t>(N - k)] = {v, 0.0};
    }
    if (!minPhase) {
        bigFft_.inverse(spec_.data()); // real, even impulse centred at 0
        for (int n = 0; n < L; ++n) {
            const int m = n - L / 2;
            const double h = spec_[static_cast<std::size_t>((m + N) % N)].real();
            const double t = 2.0 * kPi * n / (L - 1);
            const double w = 0.42 - 0.5 * std::cos(t) + 0.08 * std::cos(2.0 * t);
            ir_[static_cast<std::size_t>(n)] = h * w;
        }
        for (auto& c : lin_) c.setIR(ir_.data(), L);
    } else {
        std::copy(spec_.begin(), spec_.end(), cep_.begin());
        bigFft_.inverse(cep_.data()); // real cepstrum
        for (int n = 1; n < N / 2; ++n) {
            cep_[static_cast<std::size_t>(n)] *= 2.0;
            cep_[static_cast<std::size_t>(N - n)] = 0.0;
        }
        bigFft_.forward(cep_.data());
        for (auto& z : cep_) z = std::exp(z);
        bigFft_.inverse(cep_.data());
        for (int n = 0; n < L; ++n) {
            // half window on the tail only (the minimum-phase impulse has its energy at the start)
            const double t = static_cast<double>(n) / (L - 1);
            const double w = t < 0.75 ? 1.0 : 0.5 + 0.5 * std::cos(kPi * (t - 0.75) / 0.25);
            ir_[static_cast<std::size_t>(n)] = cep_[static_cast<std::size_t>(n)].real() * w;
        }
        for (auto& c : minp_) c.setIR(ir_.data(), L);
    }
    firDirty_ = false;
}

void ParamEqEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const int mode = target_.mode;
    const bool fir = mode == kLinearPhase || mode == kMinimumPhase;
    if (mode != lastMode_) {
        // switching mode: start the new path clean
        for (auto& c : lin_) c.reset();
        for (auto& c : minp_) c.reset();
        for (auto& d : dry_) d.reset();
        if (fir) firDirty_ = true;
        lastMode_ = mode;
    }
    if (fir && firDirty_ && firHold_ <= 0) {
        designFir();
        firHold_ = static_cast<int>(fs_ * 0.03); // at most ~33 redesigns per second while a knob moves
    }
    firHold_ -= frames;
    const int lat = latencySamples();
    for (int i = 0; i < frames; ++i) {
        if (!fir && (i & 31) == 0 && iirDirty_) updateIir();
        const double gi = sIn_.next(), go = sOut_.next(), mx = sMix_.next();
        float preMono = 0.0f, postMono = 0.0f;
        for (int c = 0; c < channels; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = in[c][i] * gi;
            inM_[ci].push(static_cast<float>(x));
            preMono += static_cast<float>(x);
            double y = x;
            if (mode == kAnalog) y = sat_[ci].tick(x * 0.5) * 2.0; // console-style soft saturation (~0.7 dB at 0 dBFS)
            if (fir) y = mode == kLinearPhase ? lin_[ci].tick(y) : minp_[ci].tick(y);
            else
                for (int k = 0; k < chain_.n; ++k)
                    if (!chain_.skip[static_cast<std::size_t>(k)]) y = bq_[ci][static_cast<std::size_t>(k)].tick(y);
            dry_[ci].push(static_cast<float>(x));
            const double dry = lat > 0 ? dry_[ci].tap(lat) : x;
            const double o = (dry + (y - dry) * mx) * go;
            out[c][i] = static_cast<float>(o);
            outM_[ci].push(static_cast<float>(o));
            postMono += static_cast<float>(o);
        }
        const float n = 1.0f / static_cast<float>(channels);
        if (analyzer_ != 3) {
            if (analyzer_ == 0 || analyzer_ == 2) pre_.push(preMono * n);
            if (analyzer_ == 1 || analyzer_ == 2) post_.push(postMono * n);
        }
    }
    if (channels == 1) { inM_[1] = inM_[0]; outM_[1] = outM_[0]; }
}

void ParamEqEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTRate, static_cast<float>(fs_));
    for (int i = 0; i < dsp::Analyzer::kPoints; ++i) {
        t.set(kTPre + i, (analyzer_ == 0 || analyzer_ == 2) ? pre_.db(i) : -200.0f);
        t.set(kTPost + i, (analyzer_ == 1 || analyzer_ == 2) ? post_.db(i) : -200.0f);
    }
}

} // namespace hem::peq
