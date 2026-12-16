// HEM Master Limiter - engine: true-peak-aware lookahead brickwall limiter with 1-8x oversampling, five characters,
// three modes, L/R - M/S - unlinked linking, adaptive release, TPDF dither.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "MasterLimiterParams.h"
#include "RackEngine.h"
#include "dsp/Lookahead.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::mlim {

class MasterLimiterEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return lookBase_ + 2 * os_[0].latency(); }
    int maxLatencySamples() const override { return lookBase_ + 112; }
    double tailSeconds() const override { return 0.05; }
    void publish(hem::rack::Telemetry& t) override;
    double lastGrDb() const { return grDb_; }
private:
    void configure();
    inline void colour(double& l, double& r);
    inline void frame(double& l, double& r);
    double fs_ = 48000.0;
    int osLog2_ = 2, osActive_ = -1, F_ = 1;
    double rate_ = 48000.0;
    // settings
    double drive_ = 1.0, ceil_ = 0.891, inGain_ = 1.0, outGain_ = 1.0, relMs_ = 200.0, lookMs_ = 5.0;
    int character_ = kClean, mode_ = kBrickwall, relMode_ = kAuto, link_ = kLinked, bits_ = 24;
    bool truePeak_ = true, isp_ = true, dither_ = false;
    bool dirty_ = true;
    // state
    std::array<dsp::Oversampler, 2> os_{}, osB_{};
    std::array<dsp::Delay, 2> dl_{};
    std::array<dsp::TruePeak, 2> detTp_{};
    std::array<dsp::LookaheadGain, 2> la_{};
    std::array<dsp::AdaaTanh, 2> sat_{};
    std::array<double, 2> g_{{1.0, 1.0}};
    int lookBase_ = 504;   // fixed lookahead (base-rate samples): 10 ms + true-peak detector delay
    int Dmax_ = 504, W_ = 240, d1_ = 264;
    double relCoef_ = 0.001, sustain_ = 0.0, susCoef_ = 0.0001;
    // meters (base rate)
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    std::array<dsp::TruePeak, 2> inTp_{}, outTp_{};
    std::array<double, 2> inMs_{}, outMs_{};
    double vuCoef_ = 0.0001;
    double grDb_ = 0.0, grHold_ = 0.0;
    float grMaxBlock_ = 0.0f;
    uint32_t rng_ = 0x12345678u;
};

} // namespace hem::mlim
