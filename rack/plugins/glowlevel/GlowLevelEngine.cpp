// HEM GlowLevel - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GlowLevelEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::glowlevel {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
int idx(double v) { return static_cast<int>(std::lround(v)); }
} // namespace

void GlowLevelEngine::prepare(double fs, int, int) {
    fs_ = fs;
    comp_.fs = fs;
    gain_.setTime(20.0, fs);
    mix_.setTime(20.0, fs);
    trim_.setTime(20.0, fs);
    gain_.snap(dbToLin(gainDb(P(kGain))));
    mix_.snap(P(kMix) / 100.0);
    trim_.snap(dbToLin(P(kTrim)));
    avgC_ = coefFor(2000.0, fs);
    vuC_ = coefFor(300.0, fs);
    humLp_.c = bilinear(proto::lowPass(0.7071), 2.0 * kPi * 400.0 / fs);
    dirty_ = true;
    configure();
    reset();
}

void GlowLevelEngine::reset() {
    comp_.reset();
    emph_[0].reset();
    emph_[1].reset();
    humLp_.reset();
    avgGr_ = autoMk_ = 0.0;
    vuIn_ = vuOut_ = 0.0;
    clip_ = false;
    humPh_ = 0.0;
}

void GlowLevelEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kGain) gain_.target = dbToLin(gainDb(v));
    else if (i == kMix) mix_.target = v / 100.0;
    else if (i == kTrim) trim_.target = dbToLin(v);
    else dirty_ = true;
}

void GlowLevelEngine::action(int id) {
    if (id == 1) clip_ = false;
}

void GlowLevelEngine::configure() {
    dirty_ = false;
    compOn_ = P(kCompression) > 0.0;
    const bool lim = idx(P(kMode)) == kLimiter;
    comp_.model = CompModel::Opto;
    comp_.thrDb = thresholdDb(P(kCompression));
    comp_.ratio = lim ? 20.0 : 3.0;
    comp_.kneeDb = lim ? 2.0 : 10.0;
    comp_.attackMs = lim ? 2.0 : 10.0;
    comp_.releaseMs = lim ? 60.0 : 100.0;
    comp_.configure();
    const double emph = (100.0 - P(kHiFreq)) / 100.0 * 12.0;
    emphOn_ = emph > 1e-6;
    if (emphOn_) emph_[0].c = emph_[1].c = bilinear(proto::highShelf(emph, 0.7071), 2.0 * kPi * 2000.0 / fs_);
}

void GlowLevelEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, autoMk = P(kAutoMakeup) > 0.5;
    const int noise = idx(P(kNoise));
    const double humF = noise == kHum50 ? 50.0 : 60.0, humLvl = dbToLin(-78.0), hissLvl = dbToLin(-92.0);
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        double g = 1.0;
        if (compOn_) {
            const double d0 = emphOn_ ? emph_[0].tick(x0) : x0, d1 = emphOn_ ? emph_[1].tick(x1) : x1;
            g = dbToLin(-comp_.tick(std::max(std::fabs(d0), std::fabs(d1))));
        } else comp_.gr = 0.0;
        avgGr_ += (comp_.gr - avgGr_) * avgC_;
        autoMk_ = autoMk ? 0.7 * avgGr_ : 0.0;
        const double gn = gain_.next() * (autoMk ? dbToLin(autoMk_) : 1.0), m = mix_.next(), tr = trim_.next();
        double y0 = x0 * g * gn, y1 = x1 * g * gn;
        if (m < 1.0) {
            y0 = x0 + (y0 - x0) * m;
            y1 = x1 + (y1 - x1) * m;
        }
        y0 *= tr;
        y1 *= tr;
        if (noise != kNoiseOff) {
            humPh_ += 2.0 * kPi * humF / fs_;
            if (humPh_ > 2.0 * kPi) humPh_ -= 2.0 * kPi;
            const double hum = humLp_.tick(std::sin(humPh_) + 0.5 * std::sin(2.0 * humPh_) + 0.35 * std::sin(3.0 * humPh_)) * humLvl;
            rng_ = rng_ * 1664525u + 1013904223u;
            const double h0 = (static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0) * 1.732 * hissLvl;
            rng_ = rng_ * 1664525u + 1013904223u;
            const double h1 = (static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0) * 1.732 * hissLvl;
            y0 += hum + h0;
            y1 += hum + h1;
        }
        if (bypass) { y0 = x0; y1 = x1; }
        out[0][i] = static_cast<float>(y0);
        if (nch > 1) out[1][i] = static_cast<float>(y1);
        if (std::max(std::fabs(y0), std::fabs(y1)) > 1.0) clip_ = true;
        vuIn_ += (0.5 * (x0 * x0 + x1 * x1) - vuIn_) * vuC_;
        vuOut_ += (0.5 * (y0 * y0 + y1 * y1) - vuOut_) * vuC_;
    }
}

void GlowLevelEngine::publish(hem::rack::Telemetry& t) {
    const int m = idx(P(kMeter));
    const double v = m == kMeterGr ? -comp_.gr : 10.0 * std::log10(std::max(2.0 * (m == kMeterIn ? vuIn_ : vuOut_), 1e-20)) + 18.0;
    t.set(kTVu, static_cast<float>(v));
    t.set(kTGr, static_cast<float>(comp_.gr));
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    t.set(kTMakeup, static_cast<float>(autoMk_));
}

} // namespace hem::glowlevel
