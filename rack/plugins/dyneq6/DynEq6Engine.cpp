// HEM Dynamic EQ 6-Band - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq6Engine.h"

#include <algorithm>
#include <cmath>

namespace hem::dyneq6 {
using namespace hem::eqs;

void DynEq6Engine::prepare(double fs, int, int) {
    fs_ = fs;
    core_.bands = 6;
    core_.prepare(fs);
    in_.setTime(20.0, fs);
    out_.setTime(20.0, fs);
    in_.snap(in_.target);
    out_.snap(out_.target);
    vuC_ = hem::dsp::coefFor(300.0, fs);
    an_.prepare(fs);
    reset();
}

void DynEq6Engine::reset() {
    core_.reset();
    vu_.fill(0.0);
}

void DynEq6Engine::shapes() {
    for (int b = 0; b < 6; ++b) {
        auto& d = core_.band[static_cast<std::size_t>(b)];
        d.shape = kBell;
        d.q = q_[static_cast<std::size_t>(b)];
        if (mode_ == kShelf && b == 0) d.shape = kLowShelf;
        if (mode_ == kShelf && b == 5) d.shape = kHighShelf;
        if (mode_ == kNotch) d.q = std::min(40.0, d.q * 4.0);
        core_.touch(b);
    }
}

void DynEq6Engine::setParam(int i, double v) {
    switch (i) {
    case kInput: in_.target = hem::dsp::dbToLin(v); return;
    case kOutput: out_.target = hem::dsp::dbToLin(v); return;
    case kDyn: core_.dynOn = v >= 0.5; return;
    case kEq: core_.eqOn = v >= 0.5; return;
    case kBypass: bypass_ = v >= 0.5; return;
    case kMode: mode_ = static_cast<int>(std::lround(v)); shapes(); return;
    case kThreshold:
        for (auto& d : core_.band) d.thr = v;
        return;
    case kRatio:
        for (auto& d : core_.band) d.ratio = v;
        return;
    case kAttack: core_.attackMs = v; core_.configure(); return;
    case kRelease: core_.releaseMs = v; core_.configure(); return;
    default: break;
    }
    if (i >= kBand0 && i < kThreshold) {
        const int b = (i - kBand0) / 6, k = (i - kBand0) % 6;
        auto& d = core_.band[static_cast<std::size_t>(b)];
        switch (k) {
        case 0: d.on = v >= 0.5; break;
        case 1: d.solo = v >= 0.5; break;
        case 2: d.upward = v >= 0.5; break;
        case 3: d.f = v; break;
        case 4: d.g = v; break;
        default: q_[static_cast<std::size_t>(b)] = v; shapes(); break;
        }
        core_.touch(b);
    }
}

void DynEq6Engine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    for (int i = 0; i < frames; ++i) {
        const double gi = in_.next(), go = out_.next();
        double l = in[0][i] * gi, r = (channels > 1 ? in[1][i] : in[0][i]) * gi;
        vu_[0] += (std::max(l * l, r * r) - vu_[0]) * vuC_;
        if (bypass_) {
            l = in[0][i];
            r = channels > 1 ? in[1][i] : l;
        } else {
            core_.tick(l, r, channels, 0.0, 0.0);
            l *= go;
            r *= go;
        }
        vu_[1] += (std::max(l * l, r * r) - vu_[1]) * vuC_;
        out[0][i] = static_cast<float>(l);
        if (channels > 1) out[1][i] = static_cast<float>(r);
        an_.push(static_cast<float>(channels > 1 ? 0.5 * (l + r) : l));
    }
}

void DynEq6Engine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    // VU: 0 VU = -18 dBFS sine (RMS x sqrt 2)
    t.set(kTVuIn, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[0], 1e-12)) + 18.0));
    t.set(kTVuOut, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[1], 1e-12)) + 18.0));
    for (int b = 0; b < 6; ++b) {
        t.set(kTDyn0 + b, static_cast<float>(core_.dynOn ? core_.dynDb(b) : 0.0));
        t.set(kTLvl0 + b, static_cast<float>(core_.levelDb(b)));
    }
    for (int k = 0; k < hem::dsp::Analyzer::kPoints; ++k) t.set(kTSpec + k, an_.db(k));
}

} // namespace hem::dyneq6
