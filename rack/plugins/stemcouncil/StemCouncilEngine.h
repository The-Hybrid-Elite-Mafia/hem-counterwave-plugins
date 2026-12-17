// HEM StemCouncil - one console channel per instance, linked to every other StemCouncil in the session.
//   INPUT (LINE clean / MIC preamp colour / ANALOG transformer colour, TRIM, PAD -20, POLARITY, HUM filter 50/60 Hz with
//   two harmonics, HPF / LPF 12 dB/oct) > EQ (LF shelf/bell, LMF, HMF, HF shelf/bell; SOLO = hear only what the EQ
//   changes) > DYNAMICS (gate / expander / ducker with THRESH, RANGE, ATTACK, HOLD, RELEASE, then compressor
//   COMPRESSOR (VCA) / CONSOLE (vari-mu) / FAST (FET) with THRESHOLD, RATIO, RELEASE, MIX, FAST ATTACK; SIDECHAIN EQ
//   filters the keys, EXT SC keys from the side-chain input, GATE / COMP LISTEN play the key) > INSERT (TAPE, TUBE,
//   CLIPPER, EXCITER, DE-ESSER, TRANSIENT; AMOUNT 0 = untouched) > OUTPUT (WIDTH, MAX WIDTH, PROTECT LOWS, REVERSE, PAN,
//   L / R output faders) > FADER, MUTE, SOLO (solo-in-place across every linked instance) > MONITOR (stereo, mono, L, R,
//   M, S). The five chips switch whole stages out. STEREO / DUAL / M/S choose how dynamics are detected and applied.
//   Zero latency; MASTER BYPASS = the input untouched.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "StemCouncilParams.h"
#include "StemRegistry.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>
#include <cmath>
#include <utility>

namespace hem::stemcouncil {

enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTVu, kTPeakLamp, kTCompGr, kTGateGr, kTSlot, kTInsGr };

class StemCouncilEngine : public hem::rack::Engine {
public:
    StemCouncilEngine() = default;
    ~StemCouncilEngine() override;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    bool outputParam(int& index, double& plain) override;
    int slot() const { return slot_; }
    double compGr() const { return comp_[0].gr; }
    double gateGrDb() const { return -gateG_[0]; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    bool on(int k) const { return P(k) > 0.5; }
    void design();
    void sync();
    void push(int i, double v);
    double insert(int c, double x);
    struct Bq2 {
        hem::dsp::Biquad a, b;
    };
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    int slot_ = -1;
    // input
    std::array<hem::dsp::Biquad, 2> hp_{}, lp_{};
    std::array<std::array<hem::dsp::Biquad, 3>, 2> hum_{};
    std::array<hem::dsp::Warmth, 2> col_{};
    bool hpOn_ = false, lpOn_ = false;
    // eq
    std::array<std::array<hem::dsp::Biquad, 4>, 2> eq_{};
    std::array<bool, 4> eqOn_{};
    // dynamics
    std::array<hem::dsp::CompCore, 2> comp_{};
    std::array<hem::dsp::Biquad, 2> scComp_{}, scGateHp_{}, scGateLp_{};
    std::array<double, 2> gateEnv_{}, gateG_{};   // gate gain in dB
    std::array<int, 2> gateHold_{};
    double gAtt_ = 0.1, gRel_ = 0.001, envC_ = 0.01;
    // insert
    std::array<hem::dsp::Biquad, 2> insHp_{}, insLp_{};
    std::array<double, 2> insEnv_{}, insFast_{}, insSlow_{};
    double insC1_ = 0.1, insC2_ = 0.01, insC3_ = 0.001;
    double insGr_ = 0.0;
    // output
    hem::dsp::Biquad protLp_, protLp2_;
    std::array<hem::dsp::Biquad, 2> ds_{};
    std::array<double, 2> dsGr_{};
    double dsF_ = 6000.0;
    hem::dsp::Smooth faderS_, panS_, outLS_, outRS_, widthS_, muteS_;
    // meters
    double inPk_[2] = {0, 0}, outPk_[2] = {0, 0}, vu_ = 0.0, vuC_ = 0.001, mFall_ = 0.999;
    bool lamp_ = false;
    // linked instances
    int groupSeen_ = 0, lockSeen_ = 0, nameSeen_ = 0;
    std::array<std::pair<int, double>, 32> q_{};
    int qn_ = 0, qr_ = 0;
};

} // namespace hem::stemcouncil
