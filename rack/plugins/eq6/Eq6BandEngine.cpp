// HEM EQ 6-Band - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Eq6BandEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::eq6 {
using namespace hem::eqs;

double effectiveQ(const Settings& s, int b, double gain) {
    const double q = s.q[static_cast<std::size_t>(b)];
    if (s.mode != kGraphic) return q;
    return q * std::clamp(0.45 + std::fabs(gain) / 12.0, 0.45, 1.6);
}

std::array<BandSpec, 8> specs(const Settings& s, const std::array<double, 6>& eff) {
    std::array<BandSpec, 8> o{};
    static constexpr int kShape[4] = {kBell, kLowShelf, kHighShelf, kNotch};
    for (int b = 0; b < 6; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        BandSpec& x = o[i];
        x.shape = kShape[std::clamp(s.type[i], 0, 3)];
        x.f = s.f[i];
        x.g = eff[i];
        x.q = effectiveQ(s, b, eff[i]);
        x.order = s.shelf + 1;
        x.on = true;
    }
    o[6].shape = kLowCut;
    o[6].f = s.hpF;
    o[6].order = s.hpSlope + 1;
    o[6].on = s.hpOn;
    o[7].shape = kHighCut;
    o[7].f = s.lpF;
    o[7].order = s.lpSlope + 1;
    o[7].on = s.lpOn;
    return o;
}

void Eq6BandEngine::prepare(double fs, int, int) {
    fs_ = fs;
    const int scale = fs > 100000.0 ? 4 : (fs > 50000.0 ? 2 : 1);
    lin_.prepare(fs, 4096 * scale, 256 * scale);
    for (auto& d : dry_) d.prepare(lin_.latency() + 8);
    an_.prepare(fs);
    an_.setSmoothing(0.6);
    envC_ = hem::dsp::coefFor(30.0, fs);
    cur_ = target_;
    moving_ = firDirty_ = true;
    firHold_ = 0;
    reset();
}

void Eq6BandEngine::reset() {
    for (auto& c : chain_) c.reset();
    for (auto& d : det_) d.reset();
    lin_.reset();
    for (auto& d : dry_) d.reset();
    env_.fill(0.0);
    count_ = 0;
}

void Eq6BandEngine::setParam(int i, double v) {
    const int n = static_cast<int>(std::lround(v));
    if (i == kPower) power_ = v >= 0.5;
    else if (i >= kBand0 && i < kHpOn) {
        const int b = (i - kBand0) / 4, k = (i - kBand0) % 4;
        const std::size_t bi = static_cast<std::size_t>(b);
        if (k == 0) target_.type[bi] = n;
        else if (k == 1) target_.f[bi] = v;
        else if (k == 2) target_.g[bi] = v;
        else target_.q[bi] = v;
    } else if (i == kHpOn) target_.hpOn = v >= 0.5;
    else if (i == kHpFreq) target_.hpF = v;
    else if (i == kHpSlope) target_.hpSlope = n;
    else if (i == kLpOn) target_.lpOn = v >= 0.5;
    else if (i == kLpFreq) target_.lpF = v;
    else if (i == kLpSlope) target_.lpSlope = n;
    else if (i == kMode) target_.mode = n;
    else if (i == kShelfSlope) target_.shelf = n;
    moving_ = firDirty_ = true;
}

// glide the running settings toward the target (log FREQ, linear GAIN / Q); switches jump at once
void Eq6BandEngine::glide() {
    bool mv = false;
    const double k = 0.25;
    const auto logStep = [&](double& c, double t) {
        const double lc = std::log(c), lt = std::log(t);
        if (std::fabs(lt - lc) > 1e-4) { c = std::exp(lc + (lt - lc) * k); mv = true; } else c = t;
    };
    const auto linStep = [&](double& c, double t, double eps) {
        if (std::fabs(t - c) > eps) { c += (t - c) * k; mv = true; } else c = t;
    };
    for (std::size_t b = 0; b < 6; ++b) {
        logStep(cur_.f[b], target_.f[b]);
        linStep(cur_.g[b], target_.g[b], 1e-3);
        linStep(cur_.q[b], target_.q[b], 1e-4);
    }
    logStep(cur_.hpF, target_.hpF);
    logStep(cur_.lpF, target_.lpF);
    cur_.type = target_.type;
    cur_.hpOn = target_.hpOn;
    cur_.lpOn = target_.lpOn;
    cur_.hpSlope = target_.hpSlope;
    cur_.lpSlope = target_.lpSlope;
    cur_.mode = target_.mode;
    cur_.shelf = target_.shelf;
    moving_ = mv;
}

void Eq6BandEngine::redesign() {
    for (std::size_t b = 0; b < 6; ++b) {
        if (cur_.mode == kDynamic) {
            // detector follows the band: band-pass at FREQ / Q
            det_[b].c = hem::dsp::matched(hem::dsp::proto::bandPass(std::max(0.3, cur_.q[b])), 2.0 * std::numbers::pi * std::min(cur_.f[b], fs_ * 0.49) / fs_);
            const double lv = 10.0 * std::log10(std::max(2.0 * env_[b], 1e-18));
            eff_[b] = cur_.g[b] * std::clamp((lv + 50.0) / 30.0, 0.0, 1.0);
        } else {
            eff_[b] = cur_.g[b];
        }
    }
    const auto sp = specs(cur_, eff_);
    for (int k = 0; k < 8; ++k) {
        const BandCoefs c = design(sp[static_cast<std::size_t>(k)], fs_);
        chain_[0].set(k, c);
        chain_[1].set(k, c);
    }
}

void Eq6BandEngine::designFir() {
    const std::array<double, 6> eff = target_.g;
    const auto sp = specs(target_, eff);
    std::array<BandCoefs, 8> cs{};
    for (std::size_t k = 0; k < 8; ++k) cs[k] = design(sp[k], fs_);
    lin_.design([&](double f) {
        double db = 0.0;
        for (const auto& c : cs) db += bandDb(c, f, fs_);
        return std::pow(10.0, db / 20.0);
    });
    firDirty_ = false;
}

void Eq6BandEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const bool fir = target_.mode == kLinear;
    if (target_.mode != lastMode_) {
        lin_.reset();
        for (auto& c : chain_) c.reset();
        lastMode_ = target_.mode;
        moving_ = firDirty_ = true;
    }
    if (fir && (firDirty_ || !lin_.designed()) && firHold_ <= 0) {
        designFir();
        firHold_ = static_cast<int>(fs_ * 0.03);
    }
    firHold_ -= frames;
    const int lat = latencySamples();
    for (int i = 0; i < frames; ++i) {
        if (!fir && (count_++ & 31) == 0 && (moving_ || cur_.mode == kDynamic)) {
            if (moving_) glide();
            redesign();
        }
        double mono = 0.0;
        if (!fir && cur_.mode == kDynamic) {
            double x = 0.0;
            for (int c = 0; c < channels; ++c) x += in[c][i];
            x /= channels;
            for (std::size_t b = 0; b < 6; ++b) {
                const double y = det_[b].tick(x);
                env_[b] += (y * y - env_[b]) * envC_;
            }
        }
        for (int c = 0; c < channels; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = in[c][i];
            dry_[ci].push(static_cast<float>(x));
            double y;
            if (!power_) y = lat > 0 ? dry_[ci].tap(lat) : x;
            else if (fir) y = lin_.tick(c, x);
            else y = chain_[ci].tick(x, 8);
            out[c][i] = static_cast<float>(y);
            mono += y;
        }
        an_.push(static_cast<float>(mono / channels));
    }
}

void Eq6BandEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    for (int b = 0; b < 6; ++b) t.set(kTEff0 + b, static_cast<float>(target_.mode == kDynamic ? eff_[static_cast<std::size_t>(b)] : target_.g[static_cast<std::size_t>(b)]));
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
}

} // namespace hem::eq6
