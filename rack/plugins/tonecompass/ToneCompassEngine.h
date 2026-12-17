// HEM ToneCompass - intelligent tonal shaping. Written from scratch for the rack.
//   Analysis: 16 constant-Q band-pass detectors (25 Hz .. 16 kHz, 0.62 octave apart; pink noise reads equal in every
//   band). Each band's level blends a FAST detector (ATTACK / RELEASE) and a 3 s average: DYNAMIC (0 %) follows the
//   music moment to moment, STATIC (100 %) applies one long-term curve.
//   Target: INSTRUMENT shape + CATEGORY flavour (built in), or a learned TARGET 1-5 (LEARN on, play a reference,
//   LEARN off = its long-term shape is stored in the selected slot, saved with the session; RESET CURVE forgets it;
//   LOCK TARGET protects it).
//   Correction: only the SHAPE is matched (levels are normalised over the bands that carry signal; bands 45 dB under
//   the loudest are left alone, so nothing is boosted out of the noise). correction = AMOUNT x (target - input shape),
//   smoothed across bands by DETAIL (100 = every band on its own, 0 = broad strokes), limited by CUT / BOOST and the
//   four zone limits (LOW < 250 Hz, LOW-MID < 2 kHz, HIGH-MID < 6 kHz, HIGH). MIX AWARE ducks bands where the
//   side-chain (the rest of the mix) is above LEVEL and competes with this track. TILT (around PIVOT, FULL / TOP /
//   BOTTOM / FLAT) and OFFSET are added on top. LOCK freezes the curve.
//   Applied by 16 matched peaking bells whose gains are solved for the wanted curve (their overlap is accounted for).
//   Before them: HIGH PASS / LOW PASS (6-48 dB/oct) and 8 hand-set nodes (LOW SHELF / BELL / PEAKING (Q narrows as the
//   gain grows) / HIGH SHELF). STEREO: LINKED (one curve), SPLIT L/R or M/S (two curves).
//   HEAR CHANGE (CUT / BOOST) plays only what the automatic cuts / boosts remove / add; SOLO plays the selected node's
//   band; LISTEN plays the side-chain. AUTO MAKEUP matches the long-term level to the input; LIMITER = zero-latency
//   peak limiter at -0.3 dBFS; POLARITY, WET / DRY, IN / OUT GAIN, BALANCE. Zero latency; MASTER BYPASS = the input.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "ToneCompassParams.h"
#include "dsp/Analyzer.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace hem::tonecompass {

enum : int {
    kTSpec = 0,                                    // input spectrum, Analyzer::kPoints
    kTInBand = hem::dsp::Analyzer::kPoints,        // 16 detected band levels (dB, curve 1)
    kTTarget = kTInBand + kBands,                  // 16 target levels, placed at the input's average level
    kTGainA = kTTarget + kBands,                   // 16 applied correction gains, curve 1 (L / M)
    kTGainB = kTGainA + kBands,                    // curve 2 (R / S)
    kTInL = kTGainB + kBands, kTInR, kTOutL, kTOutR, kTLearnSec, kTSide, kTMakeup, kTLimGr
};

class ToneCompassEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    bool outputParam(int& index, double& plain) override;
    // for tests
    double bellGain(int set, int b) const { return bellG_[static_cast<std::size_t>(set)][static_cast<std::size_t>(b)]; }
    double correction(int set, int b) const { return corr_[static_cast<std::size_t>(set)][static_cast<std::size_t>(b)]; }
    std::array<double, kBands> target() const;

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    void designStatic();
    void control(bool sideOn);
    void push(int i, double v);
    struct Chan {
        std::array<hem::dsp::Biquad, 4> hp, lp;
        std::array<hem::dsp::Biquad, kNodes> node;
        std::array<hem::dsp::Biquad, kBands> bell;
        hem::dsp::Biquad solo;
        void reset();
    };
    struct Det {
        std::array<hem::dsp::Biquad, kBands> bp;
        std::array<double, kBands> fast{}, slow{};
        void reset();
    };
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    std::array<Chan, 2> ch_{};
    std::array<Det, 2> det_{};
    Det side_;
    int hpN_ = 0, lpN_ = 0;
    std::array<bool, kNodes> nodeOn_{};
    std::array<std::array<double, kBands>, kBands> M_{};      // bell k's dB at band b per dB of gain
    std::array<std::array<double, kBands>, 2> corr_{}, bellG_{}, want_{};
    std::array<std::array<bool, kBands>, 2> bellOn_{};
    std::array<double, kBands> lev0_{};
    double aC_ = 0.01, rC_ = 0.001, sC_ = 1e-5, gC_ = 0.1, mkC_ = 1e-5;
    int tick_ = 0;
    // learn
    std::array<double, kBands> learnSum_{};
    long long learnN_ = 0;
    bool learnFinish_ = false;
    // makeup / limiter / meters
    double pin_ = 1e-12, pout_ = 1e-12, mk_ = 1.0, lim_ = 1.0, limRel_ = 0.001;
    hem::dsp::Smooth inG_, outG_, mixS_;
    double pk_[4] = {0, 0, 0, 0}, mFall_ = 0.999;
    bool sidePresent_ = false;
    hem::dsp::Analyzer an_;
    // parameter writes (learned slots, DELETE)
    std::array<std::pair<int, double>, 48> q_{};
    int qn_ = 0, qr_ = 0;
};

} // namespace hem::tonecompass
