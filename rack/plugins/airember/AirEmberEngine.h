// HEM AirEmber - harmonic presence enhancer (an "exciter"). Written from scratch for the rack.
//   INPUT -> the top of the signal (a high-pass side branch) is driven through a soft harmonic generator; only the
//   NEW harmonics it makes (cleaned below the corner) are added back by EXCITATION MIX (0-10, up to +12 dB of them),
//   so existing tones keep their level -> OUTPUT. Zero latency.
//   ROUTING MODE  TONE PASS  side branch above 3 kHz, even + odd harmonics, added to the full dry signal
//                 BLEND A    above 1.5 kHz, warm (mostly even, tube-like) harmonics: smoother, lower presence
//                 BLEND B    above 5 kHz, bright (odd) harmonics: air and sparkle
//                 EFFECT ONLY the excitation alone (for an aux / send return: blend it in on the mixer)
//   NOISE         ON + NOISE LEVEL: vintage tape hiss (0 = none, 5 = -60 dBFS, 10 = -40 dBFS)
//   HUM           50 / 60 Hz mains hum with its odd harmonics at NOISE LEVEL (6 dB under the hiss scale)
//   VU            0 VU = -18 dBFS + CALIBRATION. The OUTPUT meter shows VU SOURCE (input, the excitation alone, or the
//                 output). CLIP lights when the output passes 0 dBFS; CLIP RESET clears it.
//   MASTER BYPASS the dry input.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "AirEmberParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::airember {

enum : int { kTVuIn = 0, kTVuSrc, kTClip, kTExcDb, kTOutPk };

class AirEmberEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override { if (id == 1) clipReset_ = true; } // CLIP RESET
    bool clipped() const { return clip_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, clip_ = false;
    bool clipReset_ = false;
    hem::dsp::Smooth inG_, outG_, amt_;
    std::array<std::array<hem::dsp::Biquad, 2>, 2> hp_{}, post_{};
    double drive_ = 4.0, bias_ = 0.0, oddMix_ = 1.0;
    uint32_t rng_ = 0x9E3779B9u;
    std::array<double, 2> hissLp_{}, hissHp_{};
    double humPh_ = 0.0;
    std::array<double, 3> vu_{};
    double vuC_ = 0.001, excPk_ = 0.0, outPk_ = 0.0;
};

} // namespace hem::airember
