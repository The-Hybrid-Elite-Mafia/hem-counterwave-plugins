// HEM Transient Shaper - engine: level-independent transient designer. Two pairs of envelope followers on the detector
// signal (fast vs slow attack = the front of each hit, fast vs slow release = its tail) turn into one gain that lifts or
// cuts the attack and the sustain; zero latency. Detector from the track or the side-chain, with an optional high-pass.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "TransientParams.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::trans {

class TransientEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 0.0; }
    void publish(hem::rack::Telemetry& t) override;
    double gainDb() const { return gDb_; }
private:
    void configure();
    double fs_ = 48000.0;
    double attack_ = 0.0, sustain_ = 0.0, sens_ = 0.5, width_ = 1.0, mix_ = 1.0, hpfHz_ = 80.0;
    int mode_ = kBoth, det_ = kInt;
    bool hpf_ = false, dirty_ = true;
    // detector
    std::array<dsp::Biquad, 2> hp_{};
    double pk_ = 0, fall_ = 0.999;
    int hold_ = 0, holdLen_ = 576;
    double fA_ = 0, sA_ = 0, fR_ = 0, sR_ = 0;
    double cFa_ = 0, cFr_ = 0, cSa_ = 0, cRr_ = 0, cSr_ = 0;
    double gDb_ = 0, gSm_ = 0;
    double attAmt_ = 0, susAmt_ = 0;
    bool extActive_ = false;
    int extHold_ = 0;
    // meters
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    double inMs_ = 0, outMs_ = 0, vuCoef_ = 0.0001;
    float gHold_ = 0;
    int gHoldLeft_ = 0;
};

} // namespace hem::trans
