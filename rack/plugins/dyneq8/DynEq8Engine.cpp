// HEM Dynamic EQ 8 - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DynEq8Engine.h"

#include <algorithm>
#include <cmath>

namespace hem::dyneq8 {

void DynEq8Engine::prepare(double fs, int, int) {
    fs_ = fs;
    core_.bands = 8;
    core_.prepare(fs);
    in_.setTime(20.0, fs);
    out_.setTime(20.0, fs);
    in_.snap(in_.target);
    out_.snap(out_.target);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    an_.prepare(fs);
    reset();
}

void DynEq8Engine::reset() { core_.reset(); }

void DynEq8Engine::setParam(int i, double v) {
    const int n = static_cast<int>(std::lround(v));
    switch (i) {
    case kInput: in_.target = hem::dsp::dbToLin(v); return;
    case kOutput: out_.target = hem::dsp::dbToLin(v); return;
    case kActive: core_.dynOn = v >= 0.5; return;
    case kBypass: bypass_ = v >= 0.5; return;
    case kMode:
        for (auto& d : core_.band) d.upward = n == kUpward;
        return;
    case kDetect: core_.detect = std::clamp(n, 0, 2); return;
    case kAttack: core_.attackMs = v; core_.configure(); return;
    case kRelease: core_.releaseMs = v; core_.configure(); return;
    case kKnee: core_.kneeDb = v; return;
    default: break;
    }
    if (i >= kBand0 && i < kNumParams) {
        const int b = (i - kBand0) / 6, k = (i - kBand0) % 6;
        auto& d = core_.band[static_cast<std::size_t>(b)];
        switch (k) {
        case 0: d.on = v >= 0.5; break;
        case 1: d.f = v; break;
        case 2: d.g = v; break;
        case 3: d.q = v; break;
        case 4: d.thr = v; break;
        default: d.ratio = v; break;
        }
        core_.touch(b);
    }
}

void DynEq8Engine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    double keyPk = 0.0;
    for (int i = 0; i < frames; ++i) {
        const double gi = in_.next(), go = out_.next();
        double l = in[0][i] * gi, r = (channels > 1 ? in[1][i] : in[0][i]) * gi;
        inM_[0].push(static_cast<float>(l));
        inM_[1].push(static_cast<float>(r));
        double kl = 0.0, kr = 0.0;
        if (side && sideCh > 0) {
            kl = side[0][i];
            kr = sideCh > 1 ? side[1][i] : kl;
            keyPk = std::max(keyPk, std::max(std::fabs(kl), std::fabs(kr)));
        }
        if (bypass_) {
            l = in[0][i];
            r = channels > 1 ? in[1][i] : l;
        } else {
            core_.tick(l, r, channels, kl, kr);
            l *= go;
            r *= go;
        }
        outM_[0].push(static_cast<float>(l));
        outM_[1].push(static_cast<float>(r));
        out[0][i] = static_cast<float>(l);
        if (channels > 1) out[1][i] = static_cast<float>(r);
        an_.push(static_cast<float>(channels > 1 ? 0.5 * (l + r) : l));
    }
    key_ = keyPk;
    if (channels == 1) {
        inM_[1] = inM_[0];
        outM_[1] = outM_[0];
    }
}

void DynEq8Engine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTKey, key_ > 1e-4 ? 1.0f : 0.0f);
    for (int b = 0; b < 8; ++b) t.set(kTDyn0 + b, static_cast<float>(core_.dynOn ? core_.dynDb(b) : 0.0));
    for (int k = 0; k < hem::dsp::Analyzer::kPoints; ++k) t.set(kTSpec + k, an_.db(k));
}

} // namespace hem::dyneq8
