// HEM Stereo Delay - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StereoDelayEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::stereodelay {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kApMs[4] = {3.1, 5.3, 7.9, 11.3};
constexpr double kModMs = 3.0, kWideMs = 12.0;
} // namespace

void StereoDelayEngine::prepare(double fs, int, int) {
    fs_ = fs;
    // longest echo + WIDE offset + modulation + interpolation margin
    len_ = static_cast<int>(std::ceil((kMaxSeconds + (kWideMs + kModMs + 2.0) / 1000.0) * fs)) + 8;
    for (auto& l : line_) l.assign(static_cast<std::size_t>(len_), 0.0f);
    for (auto& side : ap_)
        for (int k = 0; k < 4; ++k) {
            auto& a = side[static_cast<std::size_t>(k)];
            a.len = std::max(1, static_cast<int>(kApMs[k] * 0.001 * fs));
            a.buf.assign(static_cast<std::size_t>(a.len), 0.0f);
        }
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    smC_ = coefFor(60.0, fs);
    echoC_ = coefFor(80.0, fs);
    dirty_ = true;
    configure();
    reset();
}

void StereoDelayEngine::reset() {
    for (auto& l : line_) std::fill(l.begin(), l.end(), 0.0f);
    for (auto& side : ap_)
        for (auto& a : side) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    for (auto& b : hp_) b.reset();
    for (auto& b : lp_) b.reset();
    dampZ_.fill(0.0);
    echo_.fill(0.0);
    wpos_ = 0;
    lfo_ = 0.0;
    configure();
    cur_[0] = target_[0];
    cur_[1] = target_[1];
}

void StereoDelayEngine::setParam(int i, double v) {
    const int n = static_cast<int>(std::lround(v));
    switch (i) {
    case kTimeL: div_[0] = std::clamp(n, 0, kNumDivs - 1); break;
    case kTimeR: div_[1] = std::clamp(n, 0, kNumDivs - 1); break;
    case kFeedbackL: fb_[0] = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kFeedbackR: fb_[1] = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kRouting: routing_ = std::clamp(n, 0, 1); break;
    case kMode: mode_ = std::clamp(n, 0, 3); break;
    case kSync: sync_ = v >= 0.5; break;
    case kBpm: bpm_ = std::clamp(v, 40.0, 300.0); break;
    case kHpf: hpf_ = v; break;
    case kLpf: lpf_ = v; break;
    case kMix: mix_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kWidth: width_ = std::clamp(v, 0.0, 200.0) / 100.0; break;
    case kModDepth: depth_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kModRate: rate_ = std::clamp(v, 0.01, 5.0); break;
    case kDiffusion: diff_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    case kDamping: damp_ = std::clamp(v, 0.0, 100.0) / 100.0; break;
    default: return;
    }
    dirty_ = true;
}

void StereoDelayEngine::setHostTempo(double b) {
    if (std::fabs(b - hostBpm_) > 1e-6) {
        hostBpm_ = b;
        dirty_ = true;
    }
}

double StereoDelayEngine::bpm() const { return sync_ && hostBpm_ > 0.0 ? std::clamp(hostBpm_, 20.0, 400.0) : bpm_; }

double StereoDelayEngine::delaySeconds(int side) const {
    const double s = kDivWhole[div_[side]] * 4.0 * 60.0 / bpm();
    return std::min(s, kMaxSeconds);
}

void StereoDelayEngine::configure() {
    for (int c = 0; c < 2; ++c) target_[c] = delaySeconds(c) * fs_ + (c == 1 && mode_ == kWide ? kWideMs * 0.001 * fs_ : 0.0);
    // MIX: dry full up to 50 %, then fades; echoes reach full level at 50 %
    dryG_ = std::min(1.0, 2.0 * (1.0 - mix_));
    wetG_ = std::min(1.0, 2.0 * mix_);
    hpOn_ = hpf_ > kHpfOff * 1.01;
    lpOn_ = lpf_ < kLpfOff * 0.99;
    const Coefs hc = bilinear(proto::highPass(0.70710678118654752), 2.0 * kPi * std::min(hpf_, 0.45 * fs_) / fs_);
    const Coefs lc = bilinear(proto::lowPass(0.70710678118654752), 2.0 * kPi * std::min(lpf_, 0.45 * fs_) / fs_);
    for (int c = 0; c < 2; ++c) {
        hp_[static_cast<std::size_t>(c)].c = hc;
        lp_[static_cast<std::size_t>(c)].c = lc;
    }
    // DAMPING: one-pole low-pass in the loop, 20 kHz (0 %) down to 1.2 kHz (100 %), log sweep
    const double fc = 20000.0 * std::pow(1200.0 / 20000.0, damp_);
    dampC_ = damp_ <= 0.0 ? 1.0 : 1.0 - std::exp(-2.0 * kPi * std::min(fc, 0.45 * fs_) / fs_);
    apG_ = 0.7 * diff_;
    lfoInc_ = rate_ / fs_;
    modAmp_ = depth_ * kModMs * 0.001 * fs_;
    dirty_ = false;
}

// 4-point Hermite read `d` samples behind the write position
inline double StereoDelayEngine::read(int c, double d) const {
    const auto& l = line_[static_cast<std::size_t>(c)];
    double rp = wpos_ - d;
    while (rp < 0.0) rp += len_;
    const int i1 = static_cast<int>(rp);
    const double f = rp - i1;
    const auto at = [&](int k) { int j = i1 + k; if (j < 0) j += len_; else if (j >= len_) j -= len_; return static_cast<double>(l[static_cast<std::size_t>(j)]); };
    const double xm1 = at(-1), x0 = at(0), x1 = at(1), x2 = at(2);
    const double c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

void StereoDelayEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool cross = routing_ == kPingPong || mode_ == kModePingPong;
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : in[0][i];
        inM_[0].push(static_cast<float>(xl));
        inM_[1].push(static_cast<float>(xr));
        // LFO (L and R 90 degrees apart; WIDE flips the right one)
        lfo_ += lfoInc_;
        if (lfo_ >= 1.0) lfo_ -= 1.0;
        const double ml = std::sin(2.0 * kPi * lfo_), mr = std::cos(2.0 * kPi * lfo_) * (mode_ == kWide ? -1.0 : 1.0);
        double y[2];
        for (int c = 0; c < 2; ++c) {
            cur_[c] += (target_[c] - cur_[c]) * smC_;
            const double d = std::clamp(cur_[c] + modAmp_ * (1.0 + (c == 0 ? ml : mr)), 1.0, static_cast<double>(len_ - 4));
            double v = read(c, d);
            // the repeat's sound: filters, damping, diffusion
            const auto cc = static_cast<std::size_t>(c);
            if (hpOn_) v = hp_[cc].tick(v);
            if (lpOn_) v = lp_[cc].tick(v);
            if (dampC_ < 1.0) { dampZ_[cc] += (v - dampZ_[cc]) * dampC_; v = dampZ_[cc]; }
            if (apG_ > 0.0)
                for (auto& a : ap_[cc]) v = a.tick(v, apG_);
            y[c] = v;
        }
        // what goes into each line: the input (per DELAY MODE) + the feedback (per ROUTING)
        double inL, inR;
        switch (mode_) {
        case kModePingPong: inL = 0.5 * (xl + xr); inR = 0.0; break;
        case kDual: inL = inR = 0.5 * (xl + xr); break;
        default: inL = xl; inR = xr; break;
        }
        const double fl = cross ? y[1] : y[0], fr = cross ? y[0] : y[1];
        // soft limit at the line input: FEEDBACK 100 % holds, never runs away (transparent below about -6 dBFS)
        const auto lim = [](double s) { const double a = std::fabs(s); return a < 0.5 ? s : std::copysign(0.5 + 0.5 * std::tanh((a - 0.5) / 0.5), s); };
        line_[0][static_cast<std::size_t>(wpos_)] = static_cast<float>(lim(inL + fb_[0] * fl));
        line_[1][static_cast<std::size_t>(wpos_)] = static_cast<float>(lim(inR + fb_[1] * fr));
        if (++wpos_ >= len_) wpos_ = 0;
        // echoes out: width (M / S), mix
        const double m = 0.5 * (y[0] + y[1]), s = 0.5 * (y[0] - y[1]) * width_;
        const double wl = (m + s) * wetG_, wr = (m - s) * wetG_;
        const double ol = xl * dryG_ + wl, orr = xr * dryG_ + wr;
        out[0][i] = static_cast<float>(ol);
        if (nch > 1) out[1][i] = static_cast<float>(orr);
        outM_[0].push(static_cast<float>(ol));
        outM_[1].push(static_cast<float>(nch > 1 ? orr : ol));
        echo_[0] += (std::fabs(y[0]) - echo_[0]) * echoC_;
        echo_[1] += (std::fabs(y[1]) - echo_[1]) * echoC_;
    }
}

void StereoDelayEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTMsL, static_cast<float>(target_[0] / fs_ * 1000.0));
    t.set(kTMsR, static_cast<float>(target_[1] / fs_ * 1000.0));
    t.set(kTBpm, static_cast<float>(bpm()));
    t.set(kTHostBpm, static_cast<float>(hostBpm_));
    t.set(kTEchoL, static_cast<float>(std::min(1.0, echo_[0] * 4.0)));
    t.set(kTEchoR, static_cast<float>(std::min(1.0, echo_[1] * 4.0)));
}

} // namespace hem::stereodelay
