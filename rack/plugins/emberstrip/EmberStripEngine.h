// HEM EmberStrip - saturating channel processor. Written from scratch for the rack on the framework's shared
// dynamics / saturation cores (CompCore, Warmth = ADAA tanh).
//   POLARITY -> HP 60 / 110 (12 dB/oct) -> SENSITIVITY (how hard the input hits the saturation) -> DRIVE (harmonic
//   saturation, level-held: it changes colour, not volume) -> EQ (BASS 100 Hz shelf / bell, MID bell at MID FREQ,
//   HIGH 10 kHz shelf / bell) and DYNAMICS in the SIGNAL PATH order -> OUTPUT.
//   EXPAND: one knob sets threshold (-75 .. -30 dBFS) and depth; EXPAND mode = 1:2 down to -20 dB, GATE = 1:10 down
//   to -80 dB with 50 ms hold. COMPRESS: one knob sets threshold (0 .. -30 dBFS) and ratio (2:1 .. 4:1, AGGRESSIVE
//   4:1 .. 8:1 with faster attack / release), with half the static reduction made up automatically.
//   VU: 0 VU = a sine peaking at CALIBRATION dBFS. CLIP lamp over 0 dBFS, RESET. Zero latency. BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EmberStripParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>

namespace hem::emberstrip {

enum : int { kTVu = 0, kTExp, kTComp, kTClip, kTOutPk };

class EmberStripEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    double expanderThreshold() const { return -75.0 + 0.45 * P(kExpand); }
    double compThreshold() const { return -0.3 * P(kCompress); }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    std::array<std::array<hem::dsp::Biquad, 4>, 2> eq_{}; // hp, bass, mid, high
    std::array<hem::dsp::Warmth, 2> warm_{};
    hem::dsp::CompCore comp_;
    double makeup_ = 1.0;
    // expander
    double expEnv_ = 0.0, expGr_ = 0.0, hold_ = 0.0;
    double expA_ = 1.0, expR_ = 1.0, expFall_ = 0.99;
    hem::dsp::Smooth sens_, outG_;
    double vu_ = 0.0, vuC_ = 0.001, outPk_ = 0.0;
    bool clip_ = false, hpOn_ = false;
};

} // namespace hem::emberstrip
