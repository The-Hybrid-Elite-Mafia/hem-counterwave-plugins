// HEM StrikeClamp - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StrikeClampEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::strikeclamp {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
int idx(double v) { return static_cast<int>(std::lround(v)); }
} // namespace

double StrikeClampEngine::staticGr(double over, int ratio, int model) {
    CompCore c;
    c.model = CompModel::Fet;
    c.ratio = ratioOf(ratio);
    c.kneeDb = kneeOf(ratio, model);
    // `over` counts from the start of the knee (the knee sits fully above the threshold)
    double g = c.curve(over - c.kneeDb / 2);
    // all buttons in: beyond 6 dB over, the reduction keeps growing faster than the level (output dips, up to +30 %)
    if (ratio == kRMax && over > 6.0) g += 0.3 * (over - 6.0);
    return g;
}

void StrikeClampEngine::prepare(double fs, int, int) {
    fs_ = fs;
    comp_.fs = fs;
    for (auto* s : {&in_, &out_, &mix_, &trim_}) s->setTime(20.0, fs);
    col_.setTime(30.0, fs);
    in_.snap(dbToLin(P(kInput)));
    out_.snap(dbToLin(P(kOutput)));
    mix_.snap(P(kMix) / 100.0);
    trim_.snap(dbToLin(P(kTrim)));
    col_.snap(0.0);
    for (auto& w : warm_) w.prepare(fs);
    avgC_ = coefFor(2000.0, fs);
    vuC_ = coefFor(300.0, fs);
    humLp_.c = bilinear(proto::lowPass(0.7071), 2.0 * kPi * 400.0 / fs);
    dirty_ = true;
    configure();
    reset();
}

void StrikeClampEngine::reset() {
    comp_.reset();
    for (auto& w : warm_) w.reset();
    humLp_.reset();
    avgGr_ = autoMk_ = grOut_ = 0.0;
    vuIn_ = vuOut_ = 0.0;
    clip_ = false;
    humPh_ = 0.0;
    col_.snap(0.0);
}

void StrikeClampEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kInput) in_.target = dbToLin(v);
    else if (i == kOutput) out_.target = dbToLin(v);
    else if (i == kMix) mix_.target = v / 100.0;
    else if (i == kTrim) trim_.target = dbToLin(v);
    else dirty_ = true;
}

void StrikeClampEngine::action(int id) {
    if (id == 1) clip_ = false;
}

void StrikeClampEngine::configure() {
    dirty_ = false;
    const int r = idx(P(kRatio)), m = idx(P(kModel));
    comp_.model = CompModel::Fet;
    comp_.ratio = ratioOf(r);
    comp_.kneeDb = kneeOf(r, m);
    comp_.thrDb = kThresholdDb + comp_.kneeDb / 2; // the knee starts at the threshold
    comp_.attackMs = attackMs(P(kAttack));
    comp_.releaseMs = releaseMs(P(kRelease)) * (r == kRMax ? 1.5 : 1.0);
    comp_.configure();
    const double drive = m == kModeA ? 1.6 : 0.5;
    colourMax_ = r == kRMax ? drive * 1.6 : drive;
    for (auto& w : warm_) {
        w.drive = colourMax_;
        w.bias = m == kModeA ? 0.18 : 0.06;
    }
}

void StrikeClampEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, autoMk = P(kAutoMakeup) > 0.5, compOn = P(kCompression) > 0.5;
    const bool maxMode = idx(P(kRatio)) == kRMax;
    const int noise = idx(P(kNoise));
    const double humF = noise == kHum50 ? 50.0 : 60.0, humLvl = dbToLin(-78.0), hissLvl = dbToLin(-92.0);
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        const double gi = in_.next();
        double a0 = x0 * gi, a1 = x1 * gi;
        double grDb = 0.0;
        if (compOn) {
            grDb = comp_.tick(std::max(std::fabs(a0), std::fabs(a1)));
            // MAX: over-compression on top of the static curve (follows the same ballistics through the detector level)
            if (maxMode) grDb += 0.3 * std::max(0.0, comp_.lastIn - kThresholdDb - 6.0) * std::min(1.0, grDb / 6.0);
            const double g = dbToLin(-grDb);
            a0 *= g;
            a1 *= g;
            // colour grows with the reduction; none at all without reduction (exact pass-through)
            col_.target = std::min(1.0, grDb / 10.0);
            const double k = col_.next();
            if (k > 1e-9) {
                a0 += (warm_[0].tick(a0) - a0) * k;
                a1 += (warm_[1].tick(a1) - a1) * k;
            } else {
                warm_[0].reset();
                warm_[1].reset();
            }
        } else {
            comp_.gr = 0.0;
            col_.snap(0.0);
        }
        grOut_ = grDb;
        avgGr_ += (grDb - avgGr_) * avgC_;
        autoMk_ = autoMk ? 0.7 * avgGr_ - 20.0 * std::log10(std::max(gi, 1e-9)) : 0.0;
        const double go = out_.next() * (autoMk ? dbToLin(autoMk_) : 1.0), m = mix_.next(), tr = trim_.next();
        double y0 = a0 * go, y1 = a1 * go;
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

void StrikeClampEngine::publish(hem::rack::Telemetry& t) {
    const int m = idx(P(kMeter));
    const double v = m == kMeterGr ? -grOut_ : 10.0 * std::log10(std::max(2.0 * (m == kMeterIn ? vuIn_ : vuOut_), 1e-20)) + 18.0;
    t.set(kTVu, static_cast<float>(v));
    t.set(kTGr, static_cast<float>(grOut_));
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    t.set(kTMakeup, static_cast<float>(autoMk_));
}

} // namespace hem::strikeclamp
