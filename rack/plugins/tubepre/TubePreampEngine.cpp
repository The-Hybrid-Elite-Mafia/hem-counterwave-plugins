// HEM Tube Preamp - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TubePreampEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::tubepre {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kBias[3] = {0.25, 0.15, 0.0};
constexpr double kCharBias[3] = {0.0, 0.15, 0.30};
} // namespace

void TubePreampEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& o : ovs_) o.setFactorLog2(2);
    for (auto& d : lin_) d.prepare(kLatency + 4);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    vuC_ = coefFor(300.0, fs);
    gC_ = coefFor(120.0, fs);
    dcR_ = std::exp(-2.0 * kPi * 3.0 / fs);
    dirty_ = true;
    configure();
    reset();
}

void TubePreampEngine::reset() {
    for (auto& o : ovs_) o.reset();
    for (auto& d : lin_) d.reset();
    for (auto& ch : f_)
        for (auto& q : ch) q.reset();
    dcX_.fill(0.0);
    dcY_.fill(0.0);
    vu_ = 0.0;
    glow_.fill(0.0);
}

void TubePreampEngine::setParam(int i, double v) {
    const int n = static_cast<int>(std::lround(v));
    switch (i) {
    case kGain: gainDb_ = v; break;
    case kBass: bass_ = v; break;
    case kBassFreq: bassF_ = v; break;
    case kMid: mid_ = v; break;
    case kMidFreq: midF_ = v; break;
    case kTreble: treble_ = v; break;
    case kTrebleFreq: trebleF_ = v; break;
    case kOutput: outDb_ = v; break;
    case kTube: tube_ = std::clamp(n, 0, 2); break;
    case kDrive: drive_ = std::clamp(v, 0.0, 10.0); break;
    case kCharacter: char_ = std::clamp(n, 0, 2); break;
    case kPresence: presence_ = std::clamp(v, 0.0, 10.0); break;
    case kHpf: hpf_ = v; break;
    case kLpf: lpf_ = v; break;
    default: return;
    }
    dirty_ = true;
}

double TubePreampEngine::curve(double u) const {
    double y;
    switch (tube_) {
    case k12AU7: y = u / std::sqrt(1.0 + u * u); break;
    case k6L6: y = 1.4 * std::tanh(u / 1.4); break;
    default: y = std::tanh(u); break;
    }
    // VINTAGE: grid current squashes the positive swing a little more
    if (squash_ > 0.0 && y > 0.0) y /= 1.0 + squash_ * y;
    return y;
}

double TubePreampEngine::stage(double x) const { return active_ ? (curve(G_ * x + b_) - fb_) * norm_ : x; }

void TubePreampEngine::configure() {
    G_ = 1.5 * dbToLin(drive_ * 3.0);
    b_ = kBias[tube_] + kCharBias[char_];
    squash_ = char_ == kVintage ? 0.15 : 0.0;
    fb_ = curve(b_);
    // level-matched at the studio's nominal level: a -18 dBFS RMS sine (peak 0.178) keeps its fundamental's level at
    // every DRIVE (Fourier sine coefficient of one period through the curve); quieter parts come up, louder parts
    // squash, like a real preamp
    const double A = 0.178;
    double a1 = 0.0;
    constexpr int kN = 256;
    for (int k = 0; k < kN; ++k) {
        const double s = std::sin(2.0 * kPi * (k + 0.5) / kN);
        a1 += (curve(G_ * A * s + b_) - fb_) * s;
    }
    a1 *= 2.0 / kN;
    norm_ = A / std::max(1e-9, a1);
    active_ = drive_ > 0.0 || char_ != kClean;
    const auto w = [this](double f) { return 2.0 * kPi * std::min(f, 0.45 * fs_) / fs_; };
    std::array<Coefs, 8> c{};
    c[0] = matched(proto::highPass(std::numbers::sqrt2 / 2), w(hpf_));
    c[1] = matched(proto::lowShelf(bass_, 0.7), w(bassF_));
    c[2] = matched(proto::peak(mid_, 0.8), w(midF_));
    c[3] = matched(proto::highShelf(treble_, 0.7), w(trebleF_));
    c[4] = matched(proto::peak(presence_ * 0.8, 0.7), w(4500.0));
    c[5] = matched(proto::lowPass(std::numbers::sqrt2 / 2), w(lpf_));
    c[6] = onePole(false, w(char_ == kVintage ? 7000.0 : 10000.0));
    c[7] = matched(proto::peak(1.5, 0.9), w(80.0));
    on_ = {hpf_ > kHpfOff * 1.01, std::fabs(bass_) > 0.01, std::fabs(mid_) > 0.01, std::fabs(treble_) > 0.01, presence_ > 0.01,
           lpf_ < kLpfOff * 0.99, char_ != kClean, char_ == kVintage};
    for (auto& ch : f_)
        for (std::size_t k = 0; k < 8; ++k) ch[k].c = c[k];
    inG_ = dbToLin(gainDb_);
    outG_ = dbToLin(outDb_);
    dirty_ = false;
}

void TubePreampEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    for (int i = 0; i < frames; ++i) {
        double peakIn = 0.0;
        for (int c = 0; c < nch; ++c) {
            const auto cc = static_cast<std::size_t>(c);
            auto& f = f_[cc];
            const float xin = in[c][i];
            inM_[cc].push(xin);
            double v = xin * inG_;
            if (on_[0]) v = f[0].tick(v);
            peakIn = std::max(peakIn, v * v);
            double y;
            if (active_) {
                y = ovs_[cc].tick(v, [this](double s) { return stage(s); });
                const double o = y - dcX_[cc] + dcR_ * dcY_[cc];
                dcX_[cc] = y;
                dcY_[cc] = o;
                y = o;
            } else {
                lin_[cc].push(static_cast<float>(v));
                y = lin_[cc].tap(kLatency);
            }
            for (std::size_t k = 1; k < 8; ++k)
                if (on_[k]) y = f[k].tick(y);
            y *= outG_;
            out[c][i] = static_cast<float>(y);
            outM_[cc].push(static_cast<float>(y));
            if (c == 0) {
                glow_[0] += (std::min(1.0, std::fabs(v) * G_ * 0.6) * (active_ ? 1.0 : 0.2) - glow_[0]) * gC_;
                glow_[1] += (std::min(1.0, std::fabs(y) * 1.5) * (active_ ? 1.0 : 0.2) - glow_[1]) * gC_;
            }
        }
        vu_ += (peakIn - vu_) * vuC_;
    }
    if (nch == 1) {
        inM_[1] = inM_[0];
        outM_[1] = outM_[0];
    }
}

void TubePreampEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    // VU: mean square of the louder side x 2 (a sine reads as its peak), 0 VU = -18 dBFS
    t.set(kTVuDrive, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_, 1e-12)) + 18.0));
    t.set(kTGlow1, static_cast<float>(glow_[0]));
    t.set(kTGlow2, static_cast<float>(glow_[1]));
}

} // namespace hem::tubepre
