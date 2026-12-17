// HEM SilkContour - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SilkContourEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::silkcontour {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
template <std::size_t N> double pick(const std::array<double, N>& a, int i) { return a[static_cast<std::size_t>(std::clamp(i, 0, static_cast<int>(N) - 1))]; }
} // namespace

double SilkContourEngine::freqOf(int b) const {
    switch (b) {
    case kBLowBoost: return pick(kLowFreqs, I(kLowFreq));
    case kBLowAtten: return 0.7 * pick(kLowFreqs, I(kLowFreq));
    case kBHighBoost: return pick(kHighFreqs, I(kHighFreq));
    case kBHighAtten: return pick(kAttenFreqs, I(kAttenFreq));
    case kBLm: return pick(kLmFreqs, I(kLmFreq));
    case kBDip: return pick(kMidFreqs, I(kMidFreq));
    default: return pick(kHmFreqs, I(kHmFreq));
    }
}

Proto SilkContourEngine::protoOf(int b, double db) const {
    switch (b) {
    case kBLowBoost: return proto::lowShelf(db, 1.2);
    case kBLowAtten: return proto::lowShelf(db, 0.35);
    case kBHighBoost: return proto::peak(db, bandwidthQ(I(kBandwidth)));
    case kBHighAtten: return proto::highShelf(db, 0.6);
    case kBLm: return proto::peak(db, 0.9);
    case kBDip: return proto::peak(db, 1.0);
    default: return proto::peak(db, 1.1);
    }
}

namespace {
double targetDb(int b, const std::array<double, kNumParams>& p) {
    switch (b) {
    case kBLowBoost: return lowBoostDb(p[kLowBoost]);
    case kBLowAtten: return lowAttenDb(p[kLowAtten]);
    case kBHighBoost: return highBoostDb(p[kHighBoost]);
    case kBHighAtten: return highAttenDb(p[kHighAtten]);
    case kBLm: return lmBoostDb(p[kLmBoost]);
    case kBDip: return midDipDb(p[kMidDip]);
    default: return hmBoostDb(p[kHmBoost]);
    }
}
} // namespace

double SilkContourEngine::sectionDb(int section, double f) const {
    double m2 = 1.0;
    const int b0 = section == 0 ? kBLowBoost : kBLm, b1 = section == 0 ? kBHighAtten : kBHm;
    for (int b = b0; b <= b1; ++b) {
        const double db = targetDb(b, p_);
        if (std::fabs(db) < 1e-9) continue;
        m2 *= protoOf(b, db).mag2(f / freqOf(b));
    }
    return 10.0 * std::log10(m2);
}

void SilkContourEngine::design(int b, double db) {
    // a filter coming back into the path starts from rest (its state is stale from before it was skipped)
    if (shown_[static_cast<std::size_t>(b)] == 0.0 && db != 0.0) for (auto& q : f_[static_cast<std::size_t>(b)]) q.reset();
    shown_[static_cast<std::size_t>(b)] = db;
    const double f = std::min(freqOf(b), 0.49 * fs_);
    const Coefs c = matched(protoOf(b, db), 2.0 * kPi * f / fs_);
    for (auto& q : f_[static_cast<std::size_t>(b)]) q.c = c;
}

void SilkContourEngine::noise(int s) {
    const int n = I(s == 0 ? kBbNoise : kMrNoise);
    humOn_[static_cast<std::size_t>(s)] = n;
    if (n == kNoiseOff) return;
    const double f0 = n == kHum50 ? 50.0 : 60.0;
    for (int h = 0; h < 3; ++h) {
        const Coefs c = bilinear(proto::notch(12.0), 2.0 * kPi * f0 * (h + 1) / fs_);
        for (auto& q : hum_[static_cast<std::size_t>(s)][static_cast<std::size_t>(h)]) q.c = c;
    }
}

void SilkContourEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (int b = 0; b < kNumBands; ++b) {
        auto& g = g_[static_cast<std::size_t>(b)];
        g.setTime(20.0, fs);
        g.snap(targetDb(b, p_));
        shown_[static_cast<std::size_t>(b)] = 0.0;
        design(b, g.target);
    }
    for (int s = 0; s < 2; ++s) {
        trim_[static_cast<std::size_t>(s)].setTime(20.0, fs);
        trim_[static_cast<std::size_t>(s)].snap(dbToLin(P(s == 0 ? kBbTrim : kMrTrim)));
        noise(s);
    }
    vuC_ = coefFor(300.0, fs);
    redesign_ = false;
    reset();
}

void SilkContourEngine::reset() {
    for (auto& b : f_) for (auto& q : b) q.reset();
    for (auto& s : hum_) for (auto& h : s) for (auto& q : h) q.reset();
    vu_[0] = vu_[1] = 0.0;
    clip_[0] = clip_[1] = false;
}

void SilkContourEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kBbTrim) trim_[0].target = dbToLin(v);
    else if (i == kMrTrim) trim_[1].target = dbToLin(v);
    else if (i == kBbNoise) noise(0);
    else if (i == kMrNoise) noise(1);
    else {
        for (int b = 0; b < kNumBands; ++b) g_[static_cast<std::size_t>(b)].target = targetDb(b, p_);
        redesign_ = true; // frequency / bandwidth switches redesign at once, gains glide
    }
}

void SilkContourEngine::action(int id) {
    if (id == 1) clip_[0] = false;
    if (id == 2) clip_[1] = false;
}

void SilkContourEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const int nch = std::clamp(channels, 1, 2);
    const bool on[2] = {P(kBbIn) > 0.5, P(kMrIn) > 0.5}, byp[2] = {P(kBbBypass) > 0.5, P(kMrBypass) > 0.5};
    for (int i = 0; i < frames; ++i) {
        // gains glide; coefficients follow every 16 samples while anything moves (and at once after a switch)
        for (auto& g : g_)
            if (g.y != g.target) {
                g.next();
                if (std::fabs(g.y - g.target) < 1e-6) g.y = g.target;
            }
        if (redesign_ || (++tick_ & 15) == 0) {
            for (int b = 0; b < kNumBands; ++b) {
                const double v = g_[static_cast<std::size_t>(b)].y;
                if (redesign_ || v != shown_[static_cast<std::size_t>(b)]) design(b, v);
            }
            redesign_ = false;
        }
        double v[2] = {in[0][i], in[nch > 1 ? 1 : 0][i]};
        for (int s = 0; s < 2; ++s) {
            const double tr = trim_[static_cast<std::size_t>(s)].next();
            if (byp[s]) continue;
            double y[2] = {v[0], v[1]};
            if (on[s]) {
                const int b0 = s == 0 ? kBLowBoost : kBLm, b1 = s == 0 ? kBHighAtten : kBHm;
                for (int b = b0; b <= b1; ++b) {
                    if (shown_[static_cast<std::size_t>(b)] == 0.0) continue; // knob at 0: out of the path
                    auto& q = f_[static_cast<std::size_t>(b)];
                    y[0] = q[0].tick(y[0]);
                    y[1] = q[1].tick(y[1]);
                }
            }
            if (humOn_[static_cast<std::size_t>(s)] != kNoiseOff)
                for (auto& h : hum_[static_cast<std::size_t>(s)]) {
                    y[0] = h[0].tick(y[0]);
                    y[1] = h[1].tick(y[1]);
                }
            y[0] *= tr;
            y[1] *= tr;
            v[0] = y[0];
            v[1] = y[1];
            vu_[s] += (0.5 * (y[0] * y[0] + y[1] * y[1]) - vu_[s]) * vuC_;
            if (std::max(std::fabs(y[0]), std::fabs(y[1])) > 1.0) clip_[s] = true;
        }
        out[0][i] = static_cast<float>(v[0]);
        if (nch > 1) out[1][i] = static_cast<float>(v[1]);
    }
}

void SilkContourEngine::publish(hem::rack::Telemetry& t) {
    for (int s = 0; s < 2; ++s) {
        t.set(s == 0 ? kTVuBb : kTVuMr, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[s], 1e-20)) + 18.0));
        t.set(s == 0 ? kTClipBb : kTClipMr, clip_[s] ? 1.0f : 0.0f);
    }
}

} // namespace hem::silkcontour
