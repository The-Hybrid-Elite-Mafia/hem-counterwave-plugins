// HEM Elite Rack - shared compressor engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackComp.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::rackcomp {
using namespace hem::dsp;

void CompEngineBase::prepare(double fs, int, int) {
    fs_ = fs;
    core_.fs = fs;
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    for (auto& w : pre_) w.prepare(fs);
    for (auto& w : post_) w.prepare(fs);
    for (auto& d : dry_) d.prepare(64);
    for (auto& o : ovs_) o.setFactorLog2(1);
    byStep_ = 1.0 / (0.010 * fs);
    vuC_ = coefFor(300.0, fs);
    glowC_ = coefFor(250.0, fs);
    dirty_ = true;
    configure();
    reset();
}

void CompEngineBase::reset() {
    core_.reset();
    for (auto& b : hp_) b.reset();
    for (auto& w : pre_) w.reset();
    for (auto& w : post_) w.reset();
    for (auto& o : ovs_) o.reset();
    for (auto& d : dry_) d.reset();
    vu_.fill(0.0);
    grMax_ = glow_ = 0.0;
    byMix_ = bypass_ ? 1.0 : 0.0;
    extHold_ = 0;
}

void CompEngineBase::configure() {
    core_.model = model_;
    core_.feedback = character_ == Character::Vintage;
    core_.thrDb = thr_;
    core_.ratio = ratio_;
    // VINTAGE: a softer knee on top of the knob
    // SMOOTH: a softer knee too, and a 1.6x longer release (no pumping)
    core_.kneeDb = knee_ + (character_ == Character::Vintage || character_ == Character::Smooth ? 6.0 : 0.0);
    // PUNCH: the attack waits 3x longer so the hit gets through, the release lets go faster (0.6x) for the next one
    core_.attackMs = attackMs_ * (character_ == Character::Punch ? 3.0 : 1.0);
    core_.releaseMs = releaseMs_ * (character_ == Character::Punch ? 0.6 : character_ == Character::Smooth ? 1.6 : 1.0);
    core_.configure();
    const Coefs c = bilinear(proto::highPass(0.70710678118654752), 2.0 * std::numbers::pi * 100.0 / fs_);
    for (auto& b : hp_) b.c = c;
    for (auto& w : pre_) w.drive = drive_ * 2.2;
    const double col = color_ > 0.0 ? color_ : (character_ == Character::Vintage ? 0.6 : 0.0);
    for (auto& w : post_) { w.drive = col; w.bias = 0.15; }
    // AUTO GAIN: gives back exactly what a typical program level (-18 dBFS, 0 VU) loses, so the average loudness stays
    // where it was while the louder peaks still come down
    autoDb_ = autoGain_ ? core_.curve(-18.0 - thr_) : 0.0;
    makeup_ = dbToLin(makeupDb_ + autoDb_);
    mixG_ = std::clamp(mix_, 0.0, 1.0);
    inG_ = dbToLin(inDb_);
    outG_ = dbToLin(outDb_);
    dirty_ = false;
}

void CompEngineBase::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    if (side && sideCh > 0) {
        double e = 0.0;
        for (int i = 0; i < frames; ++i) e += static_cast<double>(side[0][i]) * side[0][i];
        if (e > 1e-9 * frames) extHold_ = static_cast<int>(fs_ * 0.5);
    }
    // EXT: the detector listens only to the side-chain bus (nothing routed there = no compression, like a hardware
    // key input); the KEY lamp shows when something is actually playing on it
    const bool useKey = sc_ == Sidechain::Ext && side && sideCh > 0;
    keyExt_ = useKey && extHold_ > 0;
    extHold_ = std::max(0, extHold_ - frames);
    const int lat = os_ ? ovs_[0].latency() : 0;
    grBlockMax_ = 0.0f;
    // switched off and fully faded out: pass the (latency-aligned) dry signal and keep the DSP idle
    if (bypass_ && byMix_ >= 1.0) {
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < 2; ++c) {
                const float x = in[c < nch ? c : 0][i];
                dry_[static_cast<std::size_t>(c)].push(x);
                const float y = dry_[static_cast<std::size_t>(c)].tap(lat);
                if (c < nch) out[c][i] = y;
                inM_[static_cast<std::size_t>(c)].push(x);
                outM_[static_cast<std::size_t>(c)].push(y);
            }
        core_.reset();
        grMax_ *= 0.97;
        glow_ *= 0.9;
        return;
    }
    for (int i = 0; i < frames; ++i) {
        double x[2] = {in[0][i], nch > 1 ? in[1][i] : in[0][i]};
        double w[2], dryv[2];
        for (int c = 0; c < 2; ++c) {
            inM_[static_cast<std::size_t>(c)].push(static_cast<float>(x[c]));
            vu_[static_cast<std::size_t>(c)] += (x[c] * x[c] - vu_[static_cast<std::size_t>(c)]) * vuC_;
            // dry, aligned with the oversampled path
            dry_[static_cast<std::size_t>(c)].push(static_cast<float>(x[c]));
            dryv[c] = dry_[static_cast<std::size_t>(c)].tap(lat);
            double v = x[c] * inG_;
            if (drive_ > 0.0) {
                auto& wa = pre_[static_cast<std::size_t>(c)];
                v = os_ ? ovs_[static_cast<std::size_t>(c)].tick(v, [&wa](double s) { return wa.tick(s); }) : wa.tick(v);
            } else if (os_) {
                v = ovs_[static_cast<std::size_t>(c)].tick(v, [](double s) { return s; });
            }
            w[c] = v;
        }
        // ---- detector: stereo-linked
        double dl = w[0], dr = w[1];
        if (useKey) {
            dl = side[0][i];
            dr = side[sideCh > 1 ? 1 : 0][i];
        }
        if (sc_ == Sidechain::Hpf) {
            dl = hp_[0].tick(dl);
            dr = hp_[1].tick(dr);
        }
        const double gr = active_ ? core_.tick(std::max(std::fabs(dl), std::fabs(dr))) : 0.0;
        grBlockMax_ = std::max(grBlockMax_, static_cast<float>(gr));
        const double g = dbToLin(-gr) * makeup_;
        glow_ += ((drive_ > 0.0 ? std::min(1.0, std::fabs(w[0]) * (0.4 + drive_)) : 0.0) - glow_) * glowC_;
        for (int c = 0; c < 2; ++c) {
            double y = w[c] * g;
            if (mixG_ < 1.0) y = dryv[c] * inG_ + mixG_ * (y - dryv[c] * inG_);
            y = post_[static_cast<std::size_t>(c)].tick(y) * outG_;
            byMix_ = c == 0 ? (bypass_ ? std::min(1.0, byMix_ + byStep_) : std::max(0.0, byMix_ - byStep_)) : byMix_;
            if (byMix_ > 0.0) y = byMix_ >= 1.0 ? dryv[c] : y + (dryv[c] - y) * byMix_;
            if (c < nch) out[c][i] = static_cast<float>(y);
            outM_[static_cast<std::size_t>(c)].push(static_cast<float>(y));
            vu_[static_cast<std::size_t>(2 + c)] += (y * y - vu_[static_cast<std::size_t>(2 + c)]) * vuC_;
        }
    }
    grMax_ = std::max(grMax_ * 0.97, static_cast<double>(grBlockMax_));
}

void CompEngineBase::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTGr, static_cast<float>(core_.gr));
    t.set(kTGrMax, static_cast<float>(grMax_));
    t.set(kTKeyExt, keyExt_ ? 1.0f : 0.0f);
    // opto cell light: how hard the lamp is driven (0..1 over 0..12 dB of reduction)
    t.set(kTCell, static_cast<float>(std::clamp(core_.gr / 12.0, 0.0, 1.0)));
    t.set(kTGlow, static_cast<float>(glow_));
    t.set(kTMemory, static_cast<float>(std::clamp(core_.grSlow / 8.0, 0.0, 1.0)));
    // VU: average power, 0 VU = a -18 dBFS sine (its mean square is half its peak squared)
    for (int k = 0; k < 4; ++k)
        t.set(kTVuInL + k, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_[static_cast<std::size_t>(k)], 1e-20)) + 18.0));
    for (int k = 0; k < 2; ++k)
        t.set(kTVuIn + k, static_cast<float>(10.0 * std::log10(std::max(2.0 * std::max(vu_[static_cast<std::size_t>(2 * k)], vu_[static_cast<std::size_t>(2 * k + 1)]), 1e-20)) + 18.0));
    t.set(kTAutoGain, static_cast<float>(autoDb_));
    t.set(kTLatency, static_cast<float>(latencySamples()));
}

} // namespace hem::rackcomp
