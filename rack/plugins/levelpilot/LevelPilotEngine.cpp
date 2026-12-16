// HEM LevelPilot - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LevelPilotEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::levelpilot {
using namespace hem::dsp;

void LevelPilotEngine::prepare(double fs, int, int) {
    fs_ = fs;
    look_ = static_cast<int>(std::lround(kLookaheadMs * 0.001 * fs));
    dlen_ = look_ + 2;
    for (auto& d : dl_) d.assign(static_cast<std::size_t>(dlen_), 0.0f);
    musicCoef_ = coefFor(400.0, fs);
    restCoef_ = coefFor(150.0, fs);
    readCoef_ = coefFor(5.0, fs);
    byStep_ = 1.0 / (0.010 * fs);
    dirty_ = true;
    configure();
    reset();
}

void LevelPilotEngine::reset() {
    for (auto& b : hp_) b.reset();
    for (auto& b : voice_) b.reset();
    for (auto& d : dl_) std::fill(d.begin(), d.end(), 0.0f);
    dpos_ = 0;
    ms_ = gateMs_ = musicMs_ = 0.0;
    levelDb_ = musicLvl_ = -120.0;
    gateOpen_ = false;
    gateHold_ = sideHold_ = 0;
    rideDb_ = auto_ == kAutoRead ? rideParam_ : idleG_;
    byMix_ = bypass_ ? 1.0 : 0.0;
    clipHold_ = 0;
    lastWritten_ = 1e9;
}

void LevelPilotEngine::setParam(int i, double v) {
    switch (i) {
    case kTarget: target_ = v; break;
    case kVoiceDetect: voiceDb_ = v; break;
    case kMusicDetect: musicDb_ = v; break;
    case kSpeed: speed_ = std::clamp(static_cast<int>(std::lround(v)), 0, 1); break;
    case kMaxGain: maxG_ = v; break;
    case kMinGain: minG_ = v; break;
    case kIdleGain: idleG_ = v; break;
    case kOutTrim: trim_ = dbToLin(v); break;
    case kLowLatency: lowLat_ = v >= 0.5; break;
    case kBleedGuard: bleed_ = v; break;
    case kAutomation: auto_ = std::clamp(static_cast<int>(std::lround(v)), 0, 2); break;
    case kRide: rideParam_ = v; return; // read each sample in READ mode, nothing to redesign
    case kBypass: bypass_ = v >= 0.5; break;
    default: return;
    }
    dirty_ = true;
}

void LevelPilotEngine::configure() {
    const double w = 2.0 * std::numbers::pi / fs_;
    const Coefs hp = bilinear(proto::highPass(0.70710678118654752), w * 100.0);
    // VOICE DETECT: how much the detector leans on the voice's presence band (1.5 kHz, about 400 Hz - 5 kHz)
    const Coefs vc = bilinear(proto::peak(voiceDb_, 0.6), w * 1500.0);
    for (auto& b : hp_) b.c = hp;
    for (auto& b : voice_) b.c = vc;
    const bool fast = speed_ == kFast;
    msCoef_ = coefFor(fast ? 50.0 : 200.0, fs_);  // RMS window
    gateCoef_ = coefFor(fast ? 20.0 : 40.0, fs_); // the bleed guard listens faster, so it closes right after a phrase
    smooth_ = coefFor(fast ? 40.0 : 150.0, fs_);  // gain glide
    slew_ = (fast ? 60.0 : 20.0) / fs_;           // max dB per sample
    dirty_ = false;
}

void LevelPilotEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    if (side && sideCh > 0) {
        double e = 0.0;
        for (int i = 0; i < frames; ++i) e += static_cast<double>(side[0][i]) * side[0][i];
        if (e > 1e-9 * frames) sideHold_ = static_cast<int>(fs_ * 0.5);
    }
    sidePresent_ = side && sideHold_ > 0;
    sideHold_ = std::max(0, sideHold_ - frames);
    const int holdLen = static_cast<int>((speed_ == kFast ? 0.2 : 0.4) * fs_);
    const double lo = std::min(minG_, maxG_), hi = std::max(minG_, maxG_);
    const int L = lowLat_ ? 0 : look_;
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : xl;
        // ---- detector on the undelayed input (= 20 ms ahead of what we play)
        const double dl = voice_[0].tick(hp_[0].tick(xl)), dr = voice_[1].tick(hp_[1].tick(xr));
        ms_ += (0.5 * (dl * dl + dr * dr) - ms_) * msCoef_;
        levelDb_ = 10.0 * std::log10(ms_ + 1e-14);
        gateMs_ += (0.5 * (dl * dl + dr * dr) - gateMs_) * gateCoef_;
        const double gateDb = 10.0 * std::log10(gateMs_ + 1e-14);
        if (sidePresent_) {
            const double sl = side[0][i], sr = side[sideCh > 1 ? 1 : 0][i];
            musicMs_ += (0.5 * (sl * sl + sr * sr) - musicMs_) * musicCoef_;
            musicLvl_ = 10.0 * std::log10(musicMs_ + 1e-14);
        } else {
            musicMs_ = 0.0;
            musicLvl_ = -120.0;
        }
        // MUSIC DETECT: keep the vocal at least this many dB relative to the music's level
        const double musicWants = musicLvl_ + musicDb_;
        musicInf_ = sidePresent_ && musicWants > target_;
        targetEff_ = musicInf_ ? musicWants : target_;
        // BLEED GUARD: below it the input is bleed / room / silence: rest at IDLE GAIN (3 dB hysteresis + hold)
        if (gateDb > bleed_) {
            gateOpen_ = true;
            gateHold_ = holdLen;
        } else if (gateDb < bleed_ - 3.0 && gateHold_ > 0) {
            if (--gateHold_ == 0) gateOpen_ = false;
        }
        // ---- ride
        if (auto_ == kAutoRead) {
            rideDb_ += (rideParam_ - rideDb_) * readCoef_;
        } else if (gateOpen_) {
            const double want = std::clamp(targetEff_ - levelDb_, lo, hi);
            const double step = std::clamp((want - rideDb_) * smooth_, -slew_, slew_);
            rideDb_ += step;
        } else {
            rideDb_ += (std::clamp(idleG_, -12.0, 12.0) - rideDb_) * restCoef_;
        }
        // ---- play the delayed signal with the ride
        dl_[0][static_cast<std::size_t>(dpos_)] = static_cast<float>(xl);
        dl_[1][static_cast<std::size_t>(dpos_)] = static_cast<float>(xr);
        int rp = dpos_ - L;
        if (rp < 0) rp += dlen_;
        dpos_ = dpos_ + 1 >= dlen_ ? 0 : dpos_ + 1;
        const double pl = dl_[0][static_cast<std::size_t>(rp)], pr = dl_[1][static_cast<std::size_t>(rp)];
        const double g = dbToLin(rideDb_) * trim_;
        double yl = pl * g, yr = pr * g;
        byMix_ = bypass_ ? std::min(1.0, byMix_ + byStep_) : std::max(0.0, byMix_ - byStep_);
        if (byMix_ > 0.0) {
            yl = byMix_ >= 1.0 ? pl : yl + (pl - yl) * byMix_;
            yr = byMix_ >= 1.0 ? pr : yr + (pr - yr) * byMix_;
        }
        out[0][i] = static_cast<float>(yl);
        if (nch > 1) out[1][i] = static_cast<float>(yr);
        const float a = static_cast<float>(std::max(std::fabs(yl), nch > 1 ? std::fabs(yr) : 0.0));
        outPk_ = std::max(outPk_ * 0.9999f, a);
        if (a > 1.0f) clipHold_ = static_cast<int>(fs_);
        else if (clipHold_ > 0) --clipHold_;
    }
    if (auto_ == kAutoWrite && std::fabs(rideDb_ - lastWritten_) >= 0.01) writePending_ = true;
}

bool LevelPilotEngine::outputParam(int& index, double& plain) {
    if (auto_ != kAutoWrite || !writePending_) return false;
    writePending_ = false;
    lastWritten_ = rideDb_;
    index = kRide;
    plain = std::clamp(rideDb_, -12.0, 12.0);
    rideParam_ = plain;
    return true;
}

void LevelPilotEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRide, static_cast<float>(rideDb_));
    t.set(kTLevel, static_cast<float>(levelDb_));
    t.set(kTTargetEff, static_cast<float>(targetEff_));
    t.set(kTMusic, static_cast<float>(musicLvl_));
    t.set(kTSide, sidePresent_ ? 1.0f : 0.0f);
    t.set(kTMusicInf, musicInf_ ? 1.0f : 0.0f);
    t.set(kTRiding, gateOpen_ && auto_ != kAutoRead ? 1.0f : 0.0f);
    t.set(kTResting, !gateOpen_ && auto_ != kAutoRead ? 1.0f : 0.0f);
    t.set(kTClip, clipHold_ > 0 ? 1.0f : 0.0f);
    t.set(kTOutPk, 20.0f * std::log10(std::max(outPk_, 1e-6f)));
}

} // namespace hem::levelpilot
