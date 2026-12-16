// HEM Stereo Phase Lab - width, mono bass, balance and phase fixes with a goniometer and correlation meter.
//   INVERT L / INVERT R flip a side's polarity, SWAP L/R exchanges them (done first: they fix the recording).
//   WIDTH 0-200 % scales the side (difference) signal: 0 = mono, 100 = as it is, 200 = twice as wide.
//   MONO BASS ENABLE + MONO BASS: the side signal is high-passed (4th-order Linkwitz-Riley) at that frequency, so
//   everything below it sits dead centre (808s and kicks stay mono-safe).
//   MONO sums to mono (a mono check). BALANCE: constant-power left / right. OUTPUT: level.
// Zero latency. Meters: input and output peak + RMS (300 ms), correlation (300 ms), goniometer of the output.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "PhaseLabParams.h"
#include "RackEngine.h"
#include "StereoTools.h"
#include "dsp/Util.h"

#include <array>

namespace hem::phaselab {

enum : int { kTInPkL = 0, kTInPkR, kTInRmsL, kTInRmsR, kTOutPkL, kTOutPkR, kTOutRmsL, kTOutRmsR, kTCorr, kTGonL = 32, kTGonR = 32 + 256, kGonN = 256 };

class PhaseLabEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    double correlation() const { return corr_.value(); }

private:
    double P(int k) const { return v_[static_cast<std::size_t>(k)]; }
    double fs_ = 48000.0;
    std::array<double, kNumParams> v_{};
    bool dirty_ = true;
    hem::dsp::Smooth width_, gl_, gr_;
    std::array<hem::stereo::Lr4HighPass, 1> sideHp_{};
    hem::stereo::Correlation corr_;
    std::array<hem::stereo::Rms, 4> rms_{};
    std::array<hem::dsp::PeakMeter, 4> pk_{};
    hem::stereo::PairBuffer<kGonN> gon_;
};

} // namespace hem::phaselab
