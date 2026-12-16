// HEM Vocal Doubler - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VocalDoublerEngine.h"

#include "RackPlugin.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::vdoubler {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
// constant-power pan, p = -1 .. +1
inline void pan(double p, double& l, double& r) {
    const double a = (std::clamp(p, -1.0, 1.0) + 1.0) * kPi / 4.0;
    l = std::cos(a) * std::numbers::sqrt2;
    r = std::sin(a) * std::numbers::sqrt2;
}
} // namespace

void VocalDoublerEngine::prepare(double fs, int, int) {
    fs_ = fs;
    formant_.prepare();
    for (auto& s : shift_) s.prepare(kGrain);
    srcDry_.prepare(hem::voice::FormantShifter::kN + 4);
    voiceLine_.prepare(static_cast<int>(0.2 * fs));
    spreadL_.prepare(static_cast<int>(0.01 * fs));
    spreadR_.prepare(static_cast<int>(0.01 * fs));
    for (auto& d : dry_) d.prepare(kLatency + 4);
    for (auto* s : {&mix_, &g1_, &g2_}) s->setTime(20.0, fs);
    offS_.setTime(60.0, fs);
    mix_.snap(v_[kMix] / 100.0);
    offS_.snap(v_[kOffset]);
    vuC_ = coefFor(300.0, fs);
    reset();
}

void VocalDoublerEngine::reset() {
    formant_.reset();
    for (auto& s : shift_) s.reset();
    srcDry_.reset();
    voiceLine_.reset();
    spreadL_.reset();
    spreadR_.reset();
    for (auto& d : dry_) d.reset();
    lfo_ = 0.0;
    vu_.fill(0.0);
}

void VocalDoublerEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    if (i == kFormant) formant_.setShift(v);
    if (i == kMix) mix_.target = v / 100.0;
    if (i == kOffset) offS_.target = v;
}

void VocalDoublerEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const auto P = [this](int k) { return v_[static_cast<std::size_t>(k)]; };
    const int mode = static_cast<int>(std::lround(P(kMode)));
    const bool anySolo = P(kSolo1) > 0.5 || P(kSolo2) > 0.5;
    const double on1 = (P(kMute1) > 0.5 || (anySolo && P(kSolo1) < 0.5)) ? 0.0 : 1.0;
    const double on2 = (P(kMute2) > 0.5 || (anySolo && P(kSolo2) < 0.5)) ? 0.0 : 1.0;
    g1_.target = on1 * dbToLin(P(kVoice1)) * 0.7071;
    g2_.target = on2 * dbToLin(P(kVoice2)) * 0.7071;
    static constexpr double kSemi1[4] = {0.0, 0.0, -12.0, 4.0}, kSemi2[4] = {0.0, 0.0, 12.0, 7.0};
    const double det = P(kDetune);
    const double r1 = std::pow(2.0, (kSemi1[mode] * 100.0 + det) / 1200.0), r2 = std::pow(2.0, (kSemi2[mode] * 100.0 - det) / 1200.0);
    double p1l, p1r, p2l, p2r;
    pan(mode == kWide ? -1.0 : P(kPan1) / 100.0, p1l, p1r);
    pan(mode == kWide ? 1.0 : P(kPan2) / 100.0, p2l, p2r);
    const double width = P(kWidth) / 100.0, depth = P(kDepth) / 100.0 * 0.003 * fs_;
    const double inc = 2.0 * kPi * P(kRate) / fs_, blend = P(kBlend) / 100.0;
    const double pol = P(kPhase) > 0.5 ? -1.0 : 1.0;
    const bool spread = P(kSpread) > 0.5;
    const int sprD = static_cast<int>(0.007 * fs_);
    const int nch = std::clamp(channels, 1, 2);
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : xl;
        const double m = 0.5 * (xl + xr);
        // formant-shaped source, aligned with the plain one
        const double f = formant_.tick(m);
        srcDry_.push(static_cast<float>(m));
        const double plain = srcDry_.tap(hem::voice::FormantShifter::kN);
        const double src = plain + blend * (f - plain);
        voiceLine_.push(static_cast<float>(src));
        // two delayed, wobbling taps
        lfo_ += inc;
        if (lfo_ > 2.0 * kPi) lfo_ -= 2.0 * kPi;
        const double off = offS_.next() * 0.001 * fs_;
        const double d1 = off + depth * (1.0 + std::sin(lfo_));
        const double d2 = off * 1.5 + 0.004 * fs_ + (mode == kWide ? 0.012 * fs_ : 0.0) + depth * (1.0 + std::cos(lfo_));
        const double v1 = shift_[0].tick(voiceLine_.tapf(std::max(0.0, d1)), r1) * g1_.next() * pol;
        const double v2 = shift_[1].tick(voiceLine_.tapf(std::max(0.0, d2)), r2) * g2_.next() * pol;
        double wl = v1 * p1l + v2 * p2l, wr = v1 * p1r + v2 * p2r;
        if (spread) {
            spreadL_.push(static_cast<float>(wl));
            spreadR_.push(static_cast<float>(wr));
            const double sl = spreadR_.tap(sprD) * 0.5, sr = spreadL_.tap(sprD) * 0.5;
            wl += sl;
            wr += sr;
        }
        // width (mid / side) of the doubles
        const double mid = 0.5 * (wl + wr), side = 0.5 * (wl - wr) * width;
        wl = mid + side;
        wr = mid - side;
        // the lead, latency-aligned
        dry_[0].push(static_cast<float>(xl));
        dry_[1].push(static_cast<float>(xr));
        const double dl = dry_[0].tap(kLatency), dr = dry_[1].tap(kLatency);
        const double mx = mix_.next();
        const double ol = dl + mx * wl, orr = dr + mx * wr;
        out[0][i] = static_cast<float>(ol);
        if (nch > 1) out[1][i] = static_cast<float>(orr);
        vu_[0] += (std::max(xl * xl, xr * xr) - vu_[0]) * vuC_;
        vu_[1] += (std::max(ol * ol, orr * orr) - vu_[1]) * vuC_;
        accIn_ = std::max(accIn_, static_cast<float>(std::fabs(0.5 * (dl + dr))));
        accWet_ = std::max(accWet_, static_cast<float>(std::fabs(0.5 * mx * (wl + wr))));
        if (++waveCount_ >= static_cast<int>(fs_ / 64.0)) {
            waveCount_ = 0;
            waveIn_[static_cast<std::size_t>(wavePos_)] = accIn_;
            waveWet_[static_cast<std::size_t>(wavePos_)] = accWet_;
            wavePos_ = (wavePos_ + 1) % kWaveN;
            accIn_ = accWet_ = 0.0f;
        }
    }
}

void VocalDoublerEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTVuIn, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[0], 1e-12)) + 18.0));
    t.set(kTVuOut, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[1], 1e-12)) + 18.0));
    for (int k = 0; k < kWaveN; ++k) {
        const std::size_t s = static_cast<std::size_t>((wavePos_ + k) % kWaveN);
        t.set(kTWave + k, waveIn_[s]);
        t.set(kTWave + kWaveN + k, waveWet_[s]);
    }
}

} // namespace hem::vdoubler
