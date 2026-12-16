// HEM AirEmber - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AirEmberEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::airember {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
}

void AirEmberEngine::prepare(double fs, int, int) {
    fs_ = fs;
    inG_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    amt_.setTime(30.0, fs);
    vuC_ = coefFor(300.0, fs);
    dirty_ = true;
    configure();
    inG_.snap(dbToLin(P(kInput)));
    outG_.snap(dbToLin(P(kOutput)));
    amt_.snap(P(kAmount) / 10.0);
    reset();
}

void AirEmberEngine::reset() {
    for (auto& a : hp_)
        for (auto& b : a) b.reset();
    for (auto& a : post_)
        for (auto& b : a) b.reset();
    hissLp_ = {};
    hissHp_ = {};
    humPh_ = 0.0;
    vu_ = {};
    clip_ = false;
}

void AirEmberEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kInput) inG_.target = dbToLin(v);
    else if (i == kOutput) outG_.target = dbToLin(v);
    else if (i == kAmount) amt_.target = v / 10.0;
    dirty_ = true;
}

void AirEmberEngine::configure() {
    dirty_ = false;
    const int r = static_cast<int>(std::lround(P(kRouting)));
    const double fc = r == kBlendA ? 1500.0 : r == kBlendB ? 5000.0 : 3000.0;
    // BLEND A: biased (even, tube-like); BLEND B: symmetric (odd, bright); TONE PASS: a mix of both
    bias_ = r == kBlendA ? 0.5 : r == kBlendB ? 0.0 : 0.25;
    drive_ = r == kBlendB ? 6.0 : 4.0;
    const Coefs h = bilinear(proto::highPass(0.7071), 2.0 * kPi * fc / fs_);
    for (auto& a : hp_)
        for (auto& b : a) b.c = h;
    // the generator's own low products (and the bias' DC) are removed an octave under the corner
    const Coefs ph = bilinear(proto::highPass(0.7071), 2.0 * kPi * fc * 0.5 / fs_);
    for (auto& a : post_)
        for (auto& b : a) b.c = ph;
}

void AirEmberEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool effectOnly = std::lround(P(kRouting)) == kEffectOnly;
    const double lvl = P(kNoiseLevel) / 10.0;
    const bool hiss = P(kNoiseOn) > 0.5 && lvl > 0.0;
    const int hum = static_cast<int>(std::lround(P(kHum)));
    const double hissG = dbToLin(-80.0 + 40.0 * lvl), humG = dbToLin(-86.0 + 40.0 * lvl);
    const double humHz = hum == kHum50 ? 50.0 : 60.0;
    const double tb = std::tanh(bias_);
    const double hissLpC = 1.0 - std::exp(-2.0 * kPi * 9000.0 / fs_), hissHpC = 1.0 - std::exp(-2.0 * kPi * 200.0 / fs_);
    if (clipReset_) { clip_ = false; clipReset_ = false; }
    for (int i = 0; i < frames; ++i) {
        const double ig = inG_.next(), og = outG_.next(), a = amt_.next();
        double hm = 0.0;
        if (hum != kHumOff && lvl > 0.0) {
            humPh_ += humHz / fs_;
            if (humPh_ >= 1.0) humPh_ -= 1.0;
            const double w = 2.0 * kPi * humPh_;
            hm = humG * (std::sin(w) + 0.5 * std::sin(3.0 * w) + 0.25 * std::sin(5.0 * w));
        }
        double yy[2] = {0.0, 0.0}, xx[2] = {0.0, 0.0}, ee[2] = {0.0, 0.0};
        for (int c = 0; c < nch; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = in[c][i] * ig;
            xx[c] = x;
            const double h = hp_[ci][1].tick(hp_[ci][0].tick(x));
            // soft generator, normalised so a small signal passes at unity; the straight part is taken away so only the
            // NEW harmonics are added (no phase fight with the dry tone), +12 dB at full AMOUNT, cleaned below the corner
            const double g = (std::tanh(drive_ * h + bias_) - tb) / (drive_ * (1.0 - tb * tb)) - h;
            const double e = post_[ci][1].tick(post_[ci][0].tick(g)) * a * 4.0;
            ee[c] = e;
            double y = effectOnly ? e : x + e;
            if (hiss) {
                rng_ = rng_ * 1664525u + 1013904223u;
                const double n = static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0;
                hissLp_[ci] += (n - hissLp_[ci]) * hissLpC;
                hissHp_[ci] += (hissLp_[ci] - hissHp_[ci]) * hissHpC;
                y += hissG * 1.7 * (hissLp_[ci] - hissHp_[ci]);
            }
            y += hm;
            y *= og;
            if (bypass) y = in[c][i];
            out[c][i] = static_cast<float>(y);
            yy[c] = y;
        }
        if (nch == 1) { xx[1] = xx[0]; yy[1] = yy[0]; ee[1] = ee[0]; }
        const double src = std::lround(P(kVuSource)) == kVuInput ? std::max(xx[0] * xx[0], xx[1] * xx[1])
                         : std::lround(P(kVuSource)) == kVuExcitation ? std::max(ee[0] * ee[0], ee[1] * ee[1])
                                                                      : std::max(yy[0] * yy[0], yy[1] * yy[1]);
        vu_[0] += (std::max(xx[0] * xx[0], xx[1] * xx[1]) - vu_[0]) * vuC_;
        vu_[1] += (src - vu_[1]) * vuC_;
        const double pk = std::max(std::fabs(yy[0]), std::fabs(yy[1]));
        outPk_ = std::max(outPk_, pk);
        excPk_ = std::max(excPk_, std::max(std::fabs(ee[0]), std::fabs(ee[1])));
        if (pk > 1.0) clip_ = true;
    }
}

void AirEmberEngine::publish(hem::rack::Telemetry& t) {
    const double cal = 18.0 - P(kCalibration);
    t.set(kTVuIn, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[0], 1e-20)) + cal));
    t.set(kTVuSrc, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[1], 1e-20)) + cal));
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    t.set(kTExcDb, static_cast<float>(linToDb(excPk_)));
    t.set(kTOutPk, static_cast<float>(linToDb(outPk_)));
    excPk_ *= 0.7;
    outPk_ *= 0.7;
}

} // namespace hem::airember
