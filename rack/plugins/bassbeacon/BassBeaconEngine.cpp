// HEM BassBeacon - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BassBeaconEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::bassbeacon {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
double harmTarget(double db) { return db <= kIntensityOff + 1e-9 ? 0.0 : dbToLin(db) * kHarmCal; }
double outTarget(double db) { return db <= kOutputOff + 1e-9 ? 0.0 : dbToLin(db); }
} // namespace

void BassBeaconEngine::prepare(double fs, int, int) {
    fs_ = fs;
    harmG_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    envRel_ = std::exp(-1.0 / (0.050 * fs)); // 50 ms envelope for the odd-harmonic normaliser
    dirty_ = true;
    configure();
    harmG_.snap(harmTarget(P(kIntensity)));
    outG_.snap(outTarget(P(kOutput)));
    reset();
}

void BassBeaconEngine::reset() {
    for (auto* set : {&lp_, &hp_, &hHp_, &hLp_})
        for (auto& a : *set)
            for (auto& b : a) b.reset();
    env_ = {};
    dryPk_ = harmPk_ = hold_ = 0.0;
    clip_ = false;
}

void BassBeaconEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kIntensity) harmG_.target = harmTarget(v);
    else if (i == kOutput) outG_.target = outTarget(v);
    else if (i == kFrequency) dirty_ = true;
}

void BassBeaconEngine::configure() {
    dirty_ = false;
    const double f = std::clamp(P(kFrequency), 32.0, 256.0);
    const Coefs l = bilinear(proto::lowPass(0.7071), 2.0 * kPi * f / fs_);
    const Coefs h = bilinear(proto::highPass(0.7071), 2.0 * kPi * f / fs_);
    const Coefs top = bilinear(proto::lowPass(0.7071), 2.0 * kPi * std::min(5.0 * f, 0.45 * fs_) / fs_);
    for (int c = 0; c < 2; ++c)
        for (int s = 0; s < 2; ++s) {
            lp_[c][s].c = l;
            hp_[c][s].c = h;
            hHp_[c][s].c = h;
            hLp_[c][s].c = top;
        }
}

void BassBeaconEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool dryOut = std::lround(P(kDryBass)) == kDryOut;
    if (resetHold_) { hold_ = 0.0; clip_ = false; resetHold_ = false; }
    for (int i = 0; i < frames; ++i) {
        const double hg = harmG_.next(), og = outG_.next();
        for (int c = 0; c < nch; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = in[c][i];
            const double b = lp_[ci][1].tick(lp_[ci][0].tick(x));
            dryPk_ = std::max(dryPk_, std::fabs(b));
            const double a = std::fabs(b);
            env_[ci] = std::max(a, env_[ci] * envRel_);
            // level-linear generator: |b| (2nd, 4th..) + b|b|/env (3rd, 5th..)
            const double g = a + 0.6 * b * a / (env_[ci] + 1e-9);
            const double hm = hLp_[ci][1].tick(hLp_[ci][0].tick(hHp_[ci][1].tick(hHp_[ci][0].tick(g)))) * hg;
            harmPk_ = std::max(harmPk_, std::fabs(hm));
            const double dry = dryOut ? hp_[ci][1].tick(hp_[ci][0].tick(x)) : x;
            double y = (dry + hm) * og;
            if (bypass) y = x;
            const double ay = std::fabs(y);
            hold_ = std::max(hold_, ay);
            if (ay > 1.0) clip_ = true;
            out[c][i] = static_cast<float>(y);
        }
    }
}

void BassBeaconEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTDry, static_cast<float>(linToDb(dryPk_)));
    t.set(kTHarm, static_cast<float>(linToDb(harmPk_)));
    t.set(kTHold, static_cast<float>(linToDb(hold_)));
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    dryPk_ *= 0.8;
    harmPk_ *= 0.8;
}

} // namespace hem::bassbeacon
