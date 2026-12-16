// HEM Reverb - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ReverbEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::reverb {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
// tank line lengths (ms) at SIZE 2, per algorithm (mutually prime-ish spreads)
constexpr double kLineMs[4][8] = {
    {43.1, 47.9, 53.3, 59.5, 66.1, 71.3, 79.7, 87.1},   // HALL
    {13.1, 17.3, 19.9, 23.7, 29.1, 31.3, 37.1, 41.9},   // PLATE
    {9.1, 11.3, 13.7, 15.1, 17.9, 19.3, 22.7, 25.1},    // ROOM
    {23.3, 27.1, 31.9, 35.3, 39.7, 43.1, 47.9, 53.3}};  // CHAMBER
// early reflections (ms, gain) at SIZE 2, per algorithm; the right side is 7 % later
constexpr double kErMs[5][8] = {
    {11, 17, 23, 31, 41, 52, 61, 73},
    {0.7, 1.3, 1.9, 2.6, 3.4, 4.1, 5.2, 6.3},
    {2.5, 4.3, 6.1, 8.2, 10.4, 12.9, 15.3, 18.1},
    {7, 11, 14, 19, 25, 31, 37, 44},
    {3.1, 5.9, 8.3, 11.7, 14.2, 17.9, 21.3, 25.7}};
constexpr double kErGain[5][8] = {
    {0.70, 0.55, 0.50, 0.42, 0.36, 0.30, 0.26, 0.20},
    {0.60, 0.55, 0.50, 0.45, 0.40, 0.35, 0.30, 0.25},
    {0.85, 0.70, 0.60, 0.50, 0.42, 0.35, 0.28, 0.22},
    {0.75, 0.60, 0.55, 0.45, 0.38, 0.30, 0.25, 0.20},
    {0.50, 0.42, 0.36, 0.30, 0.25, 0.21, 0.17, 0.14}};
constexpr double kDiffMs[4] = {4.7, 3.6, 12.7, 9.3};
constexpr double kSpringMs = 37.0;     // spring loop at SIZE 2
constexpr double kModMs = 0.6;         // tank wobble depth
constexpr double kMaxSizeF = 5.0;      // SIZE 10 / 2
} // namespace

void ReverbEngine::prepare(double fs, int, int) {
    fs_ = fs;
    const auto ms = [fs](double m) { return static_cast<int>(std::ceil(m * 0.001 * fs)); };
    for (auto& r : inBuf_) r.prepare(ms(200.0 + 73.0 * 1.07 * kMaxSizeF + 5.0));
    for (auto& side : diffAp_)
        for (int k = 0; k < 4; ++k) {
            auto& a = side[static_cast<std::size_t>(k)];
            a.d = std::max(1, ms(kDiffMs[k]) + (&side == &diffAp_[1] ? 7 : 0));
            a.r.prepare(a.d + 1);
        }
    for (auto& l : line_) l.prepare(ms(87.1 * kMaxSizeF + kModMs + 2.0) + 4);
    for (auto& s : spring_) s.prepare(ms(kSpringMs * kMaxSizeF * 1.05 + 2.0) + 4);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    byStep_ = 1.0 / (0.010 * fs);
    vuC_ = coefFor(300.0, fs);
    dirty_ = true;
    configure();
    reset();
}

void ReverbEngine::reset() {
    for (auto& r : inBuf_) r.clear();
    for (auto& side : diffAp_)
        for (auto& a : side) a.r.clear();
    for (auto& l : line_) l.clear();
    for (auto& s : spring_) s.clear();
    for (auto& c : chirpX_) c.fill(0.0);
    for (auto& c : chirpY_) c.fill(0.0);
    springLp_.fill(0.0);
    lp_.fill(0.0);
    for (auto& b : lc_) b.reset();
    for (auto& b : hc_) b.reset();
    vu_.fill(0.0);
    lfo_ = 0.0;
    byMix_ = bypass_ ? 1.0 : 0.0;
}

void ReverbEngine::setParam(int i, double v) {
    switch (i) {
    case kPreDelay: pre_ = std::clamp(v, 0.0, 200.0); break;
    case kSize: size_ = std::clamp(v, 0.5, 10.0); break;
    case kDecay: decay_ = std::clamp(v, 0.2, 10.0); break;
    case kDamping: damp_ = std::clamp(v, 1000.0, 20000.0); break;
    case kDiffusion: diff_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kEarly: early_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kModulation: modHz_ = std::clamp(v, 0.0, 2.0); break;
    case kMix: mix_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kOutput: outDb_ = v; break;
    case kAlgorithm: algo_ = std::clamp(static_cast<int>(std::lround(v)), 0, 4); break;
    case kLowCut: lowCut_ = v; break;
    case kHighCut: highCut_ = v; break;
    case kWidth: width_ = std::clamp(v, 0.0, 200.0) / 100.0; break;
    case kFreeze: freeze_ = v >= 0.5; break;
    case kBypass: bypass_ = v >= 0.5; break;
    default: return;
    }
    dirty_ = true;
}

void ReverbEngine::configure() {
    const double sf = size_ / 2.0;
    const double rt = decay_;
    if (algo_ != kSpring) {
        for (int k = 0; k < kLines; ++k) {
            len_[static_cast<std::size_t>(k)] = std::round(kLineMs[algo_][k] * sf * 0.001 * fs_); // whole samples: an interpolated read would dull every pass
            g_[static_cast<std::size_t>(k)] = freeze_ ? 1.0 : std::pow(10.0, -3.0 * len_[static_cast<std::size_t>(k)] / (rt * fs_));
        }
    }
    for (int s = 0; s < 2; ++s)
        for (int k = 0; k < 8; ++k) {
            erT_[static_cast<std::size_t>(s)][static_cast<std::size_t>(k)] = kErMs[algo_][k] * sf * (s ? 1.07 : 1.0) * 0.001 * fs_;
            erG_[static_cast<std::size_t>(s)][static_cast<std::size_t>(k)] = kErGain[algo_][k] * ((k + s) % 2 ? -1.0 : 1.0);
        }
    springLen_ = std::round(kSpringMs * sf * 0.001 * fs_);
    springG_ = freeze_ ? 1.0 : std::pow(10.0, -3.0 * springLen_ / (rt * fs_));
    springC_ = 1.0 - std::exp(-2.0 * kPi * std::min(damp_, 5000.0) / fs_);      // springs are dark: 5 kHz top
    dampC_ = freeze_ || damp_ >= 19999.0 ? 1.0 : 1.0 - std::exp(-2.0 * kPi * std::min(damp_, 0.45 * fs_) / fs_);
    preS_ = pre_ * 0.001 * fs_;
    // PLATE: the plate's own dense onset needs more input diffusion
    apG_ = std::min(0.8, 0.75 * diff_ * (algo_ == kPlate ? 1.1 : 1.0));
    modInc_ = modHz_ / fs_;
    modAmp_ = modHz_ > 0.0 ? kModMs * 0.001 * fs_ : 0.0;
    dryG_ = std::min(1.0, 2.0 * (1.0 - mix_));
    wetG_ = std::min(1.0, 2.0 * mix_);
    outG_ = dbToLin(outDb_);
    lcOn_ = lowCut_ > kLowCutOff * 1.01;
    hcOn_ = highCut_ < kHighCutOff * 0.99;
    const Coefs lc = bilinear(proto::highPass(0.70710678118654752), 2.0 * kPi * std::min(lowCut_, 0.45 * fs_) / fs_);
    const Coefs hc = bilinear(proto::lowPass(0.70710678118654752), 2.0 * kPi * std::min(highCut_, 0.45 * fs_) / fs_);
    for (int c = 0; c < 2; ++c) {
        lc_[static_cast<std::size_t>(c)].c = lc;
        hc_[static_cast<std::size_t>(c)].c = hc;
    }
    dirty_ = false;
}

void ReverbEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const double inv8 = 1.0 / std::sqrt(8.0);
    for (int i = 0; i < frames; ++i) {
        const double x[2] = {in[0][i], nch > 1 ? in[1][i] : in[0][i]};
        inM_[0].push(static_cast<float>(x[0]));
        inM_[1].push(static_cast<float>(x[1]));
        vu_[0] += (std::max(x[0] * x[0], x[1] * x[1]) - vu_[0]) * vuC_;
        double wet[2] = {0.0, 0.0};
        double tank[2];
        for (int c = 0; c < 2; ++c) {
            const auto cc = static_cast<std::size_t>(c);
            inBuf_[cc].push(freeze_ ? 0.0 : x[c]);
            const double pd = inBuf_[cc].tapf(preS_);
            // early reflections
            if (early_ > 0.0) {
                double e = 0.0;
                for (int k = 0; k < 8; ++k) e += erG_[cc][static_cast<std::size_t>(k)] * inBuf_[cc].tapf(preS_ + erT_[cc][static_cast<std::size_t>(k)]);
                wet[c] += early_ * e * 0.8;
            }
            // input diffusion
            double v = pd;
            if (apG_ > 0.0)
                for (auto& a : diffAp_[cc]) v = a.tick(v, apG_);
            tank[c] = v;
        }
        if (algo_ != kSpring) {
            // 8-line FDN
            lfo_ += modInc_;
            if (lfo_ >= 1.0) lfo_ -= 1.0;
            double o[kLines];
            for (int k = 0; k < kLines; ++k) {
                const auto kk = static_cast<std::size_t>(k);
                double d = len_[kk];
                if (modAmp_ > 0.0 && (k & 1) == 0) d += modAmp_ * (1.0 + std::sin(2.0 * kPi * (lfo_ + 0.25 * (k >> 1))));
                double y = line_[kk].tapf(std::max(1.0, d - 1.0));
                if (dampC_ < 1.0) { lp_[kk] += (y - lp_[kk]) * dampC_; y = lp_[kk]; }
                o[k] = y * g_[kk];
            }
            // Hadamard 8 (fast, in place), normalised: lossless mixing
            double h[kLines];
            for (int k = 0; k < kLines; ++k) h[k] = o[k];
            for (int s = 1; s < kLines; s <<= 1)
                for (int k = 0; k < kLines; k += 2 * s)
                    for (int j = k; j < k + s; ++j) {
                        const double a = h[j], b = h[j + s];
                        h[j] = a + b;
                        h[j + s] = a - b;
                    }
            for (int k = 0; k < kLines; ++k) {
                const double inj = (k & 1) ? tank[1] : tank[0];
                line_[static_cast<std::size_t>(k)].push(h[k] * inv8 + inj * 0.5);
            }
            double l = 0.0, r = 0.0;
            for (int k = 0; k < kLines; ++k) {
                const double sg = (k & 2) ? -1.0 : 1.0;
                if (k & 1) r += sg * o[k];
                else l += sg * o[k];
            }
            wet[0] += l * 0.5;
            wet[1] += r * 0.5;
        } else {
            // spring: dispersive chain inside a feedback loop, per side
            for (int c = 0; c < 2; ++c) {
                const auto cc = static_cast<std::size_t>(c);
                const double fb = spring_[cc].tapf(std::max(1.0, std::round(springLen_ * (c ? 1.05 : 1.0)) - 1.0));
                double v = tank[c] * 0.5 + fb * springG_;
                // 64 first-order allpasses: low frequencies arrive later than highs (the chirp)
                const double a = -0.62;
                auto& X = chirpX_[cc];
                auto& Y = chirpY_[cc];
                for (int k = 0; k < 64; ++k) {
                    const double y = a * v + X[static_cast<std::size_t>(k)] - a * Y[static_cast<std::size_t>(k)];
                    X[static_cast<std::size_t>(k)] = v;
                    Y[static_cast<std::size_t>(k)] = y;
                    v = y;
                }
                if (!freeze_) { springLp_[cc] += (v - springLp_[cc]) * springC_; v = springLp_[cc]; }
                spring_[cc].push(v);
                wet[c] += v;
            }
        }
        // wet: cuts, width
        for (int c = 0; c < 2; ++c) {
            const auto cc = static_cast<std::size_t>(c);
            if (lcOn_) wet[c] = lc_[cc].tick(wet[c]);
            if (hcOn_) wet[c] = hc_[cc].tick(wet[c]);
        }
        const double m = 0.5 * (wet[0] + wet[1]), s = 0.5 * (wet[0] - wet[1]) * width_;
        vu_[2] += (m * m + s * s - vu_[2]) * vuC_;
        double y[2] = {(x[0] * dryG_ + (m + s) * wetG_) * outG_, (x[1] * dryG_ + (m - s) * wetG_) * outG_};
        byMix_ = bypass_ ? std::min(1.0, byMix_ + byStep_) : std::max(0.0, byMix_ - byStep_);
        for (int c = 0; c < 2; ++c) {
            if (byMix_ > 0.0) y[c] = byMix_ >= 1.0 ? x[c] : y[c] + (x[c] - y[c]) * byMix_;
            if (c < nch) out[c][i] = static_cast<float>(y[c]);
            outM_[static_cast<std::size_t>(c)].push(static_cast<float>(y[c]));
        }
        vu_[1] += (std::max(y[0] * y[0], y[1] * y[1]) - vu_[1]) * vuC_;
    }
}

void ReverbEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTVuIn, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[0], 1e-20)) + 18.0));
    t.set(kTVuOut, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[1], 1e-20)) + 18.0));
    t.set(kTTail, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[2], 1e-20))));
    t.set(kTRt60, static_cast<float>(freeze_ ? 999.0 : decay_));
}

} // namespace hem::reverb
