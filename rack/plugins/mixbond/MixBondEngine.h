// HEM MixBond - engine: stereo-linked feed-forward VCA bus compressor in the classic console style (stepped attack /
// release / ratio, program-dependent AUTO release), side-chain high-pass, external key, parallel mix, gentle analog
// stage, output trim, timed auto-fade and a click-free master bypass. Zero latency.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "MixBondParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::mixbond {

class MixBondEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 1.5; }
    void publish(hem::rack::Telemetry& t) override;
    double grDb() const { return gr_; }
    double fadeGain() const { return fadeG_; }
private:
    void configure();
    double fs_ = 48000.0;
    double thr_ = -15.0, makeup_ = 1.0, ratio_ = 4.0, hpHz_ = 100.0, fadeT_ = 10.0, mix_ = 1.0, trim_ = 1.0;
    int attack_ = 3, release_ = kRelAuto;
    bool scHp_ = false, ext_ = false, fade_ = false, analog_ = false, compIn_ = true, bypass_ = false, dirty_ = true;
    std::array<dsp::Biquad, 2> hp_{};
    double aC_ = 0, rC_ = 0, rFast_ = 0, rSlow_ = 0, aSlow_ = 0;
    // detector peak rider: holds each peak 10 ms so a steady tone reads as a flat level (no half-cycle ripple)
    double pk_ = 0, pkFall_ = 0.99;
    int pkHold_ = 0, pkHoldLen_ = 480;
    double gr_ = 0, grF_ = 0, grSlow_ = 0, grMax_ = 0;
    std::array<dsp::AdaaTanh, 2> sat_{};
    std::array<double, 2> dcX_{}, dcY_{};
    double dcR_ = 0.9997;
    double fadeP_ = 1.0, fadeG_ = 1.0, byMix_ = 0.0, byStep_ = 0.001;
    bool keyExt_ = false;
    int extHold_ = 0;
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    float grMaxBlock_ = 0.0f;
};

} // namespace hem::mixbond
