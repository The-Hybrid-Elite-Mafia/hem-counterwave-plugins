// HEM PeakCitadel - broadband & multiband look-ahead limiter. Written from scratch for the rack.
//   THRESHOLD drives the signal into the limiter (0 .. +60 dB of gain as it goes down; +12 = 12 dB quieter in),
//   OUTPUT CEILING is the highest any sample (or, in TRUE PEAK, any inter-sample peak) can reach.
//   Stage 1 (5 ms delay):
//     BASIC     one broadband look-ahead limiter.
//     ADVANCED  broadband limiter whose DETECTOR hears the 5 bands through their GAINs (e.g. lower BAND 1 gain = the
//               limiter reacts less to the bass), while the audio stays broadband (no band artefacts).
//     MULTIBAND 5 bands (Linkwitz-Riley 24 dB/oct crossovers with all-pass phase matching: the bands sum flat). The
//               reduction the sum needs is shared out: each band takes a part set by its SHARE and its energy
//               (higher SHARE = that band gives way more); ISOLATION 0 = every band takes the same (broadband feel),
//               100 = fully per band. Each band has GAIN, RELEASE (LINK = use MASTER RELEASE) and IN / GR / OUT meters.
//   Stage 2 (1 ms look-ahead): a brick-wall safety limiter at the ceiling. DOMAIN DIGITAL = sample peaks, TRUE PEAK =
//     4x-interpolated inter-sample peaks, ANALOG = a soft saturating knee (from 3 dB under the ceiling) before it.
//   Look-ahead gain: the required gain is pre-delayed, held by a sliding minimum and ramped by a moving average, so
//     the gain is fully down exactly when the peak arrives (no overshoot). PROFILE sets the attack ramp: TRANSPARENT
//     5 ms, PUNCH 1.5 ms (transients keep their front), AGGRESSIVE 0.5 ms + a soft clipper 1 dB over the ceiling in front.
//   RELEASE BEHAVIOR: MANUAL = the set times; AUTO = short peaks recover 5x faster, held reduction at the set time;
//     AUTO 2 = deeper reduction releases slower (0.3x .. 2x).
//   DITHER NONE / TYPE A (TPDF) / TYPE B (high-pass TPDF), QUANTIZE 16 / 20 / 24-bit, NOISE SHAPING error feedback
//     NONE / LIGHT / MEDIUM / STRONG (3rd order).
//   Latency 5 ms + 1 ms + 4 samples, constant; MASTER BYPASS = the input delayed by the same amount (exact).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "PeakCitadelParams.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace hem::peakcitadel {

enum : int {
    kTSpec = 0,                                   // input spectrum, Analyzer::kPoints values
    kTBand = hem::dsp::Analyzer::kPoints,         // per band: IN dB, GR dB, OUT dB, GR HOLD dB
    kTFinalGr = kTBand + 4 * kBands, kTIn, kTOut, kTInHold, kTOutHold
};

// look-ahead gain: pre-delay (delay - attack), sliding minimum over attack + 1, moving average over attack, release
class LaGain {
public:
    void prepare(int maxLen);
    void configure(int attack, int delay);
    void reset();
    double tick(double req, double relC);
    double gain() const { return g_; }
    int heldSamples() const { return held_; }

private:
    std::vector<double> pre_, avg_, dqV_;
    std::vector<long long> dqI_;
    int preLen_ = 0, prePos_ = 0, a_ = 1, avgPos_ = 0, cap_ = 1, head_ = 0, size_ = 0;
    long long n_ = 0;
    double sum_ = 1.0, g_ = 1.0;
    int held_ = 0;
};

class PeakCitadelEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    int latencySamples() const override { return lat_; }
    double bandGr(int b) const { return -20.0 * std::log10(std::max(1e-9, bandG_[static_cast<std::size_t>(b)])); }
    double finalGr() const { return -20.0 * std::log10(std::max(1e-9, fin_.gain())); }
    double xover(int i) const { return xf_[static_cast<std::size_t>(i)]; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    void configure();
    double relCoef(const LaGain& g, double ms) const;
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    int D_ = 240, Af_ = 48, lat_ = 292;
    // crossovers: [ch] LR4 low/high at each of the 4 points, plus all-pass matches
    struct Lr4 {
        hem::dsp::Biquad a, b;
        inline double tick(double x) { return b.tick(a.tick(x)); }
        void reset() { a.reset(); b.reset(); }
    };
    std::array<std::array<Lr4, 4>, 2> lp_{}, hp_{};
    std::array<std::array<hem::dsp::Biquad, 6>, 2> ap_{}; // band0: ap2 ap3 ap4, band1: ap3 ap4, band2: ap4
    std::array<double, 4> xf_{80, 320, 1600, 6500};
    // stage 1
    std::array<LaGain, kBands> bandLa_{};
    LaGain mainLa_;
    std::array<std::array<hem::dsp::Delay, 2>, kBands> bandDl_{};
    std::array<hem::dsp::Delay, 2> mainDl_{};
    std::array<double, kBands> bandG_{}, bandE_{}, bandHold_{}, bandIn_{}, bandOut_{}, bandGain_{};
    std::array<hem::dsp::Smooth, kBands> bgS_{};
    hem::dsp::Smooth drive_;
    double eC_ = 0.001;
    // stage 2
    LaGain fin_;
    std::array<hem::dsp::Delay, 2> finDl_{};
    std::array<std::array<double, 8>, 2> tpHist_{};
    std::array<std::array<double, 8>, 3> tpH_{};
    int tpPos_ = 0;
    // bypass + dither
    std::array<hem::dsp::Delay, 2> dry_{};
    std::array<std::array<double, 3>, 2> err_{};
    double prevU_[2] = {0, 0};
    uint32_t rng_ = 24601u;
    // meters
    hem::dsp::Analyzer an_;
    double inPk_ = 0, outPk_ = 0, inHold_ = 0, outHold_ = 0, mFall_ = 0.999, holdFall_ = 0.9999;
};

} // namespace hem::peakcitadel
