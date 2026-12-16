// HEM Vocal Doubler - engine. Written from scratch for the rack (voice tools: plugins/voiceshared).
//   source  = the vocal (L + R) / 2 -> FORMANT shifter (spectral envelope warp, +-12 st), BLEND = how much of the
//             re-shaped voice the doubles use (0 = the singer's own throat)
//   VOICE 1 / VOICE 2: each a delayed copy (OFFSET, voice 2 at 1.5 x OFFSET + 4 ms so the two never line up) with a
//             slow wobble (RATE, DEPTH: up to +-3 ms of delay sway, the two voices in quadrature) and a pitch offset
//             (DETUNE: voice 1 up, voice 2 down, in cents; MODE adds semitones), level +-12 dB, SOLO / MUTE, PAN
//   MODE    NATURAL as set; WIDE: hard left / right, +12 ms on voice 2; OCTAVE: voice 1 an octave down, voice 2 up;
//           HARMONY: voice 1 a major third up, voice 2 a fifth up
//   SPREAD  each voice also sounds on the other side 7 ms later at -6 dB (a bigger, softer image)
//   PHASE   flips the doubles' polarity against the lead
//   WIDTH   mid / side width of the doubles (0 mono .. 200 %)
//   out     = lead + MIX x doubles: MIX 0 is the dry lead (latency-aligned)
// Latency 1536 samples (formant frame 1024 + pitch grain 512): the host lines everything up.
// Meters: VU in / out, the waveform screen (lead cyan, doubles amber).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "FormantShifter.h"
#include "GrainShifter.h"
#include "RackEngine.h"
#include "VocalDoublerParams.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::vdoubler {

enum : int { kTVuIn = 0, kTVuOut, kTWave = 16, kWaveN = 128 };

class VocalDoublerEngine : public hem::rack::Engine {
public:
    static constexpr int kGrain = 1024;
    static constexpr int kLatency = hem::voice::FormantShifter::kN + kGrain / 2;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return kLatency; }
    double tailSeconds() const override { return 0.2; }
    void publish(hem::rack::Telemetry& t) override;

private:
    double fs_ = 48000.0;
    std::array<double, kNumParams> v_{};
    hem::voice::FormantShifter formant_;
    std::array<hem::voice::GrainShifter, 2> shift_{};
    hem::dsp::Delay srcDry_, voiceLine_, spreadL_, spreadR_;
    std::array<hem::dsp::Delay, 2> dry_{};
    hem::dsp::Smooth mix_, g1_, g2_, offS_;
    double lfo_ = 0.0;
    std::array<double, 2> vu_{};
    double vuC_ = 0.001;
    std::array<float, kWaveN> waveIn_{}, waveWet_{};
    int wavePos_ = 0, waveCount_ = 0;
    float accIn_ = 0, accWet_ = 0;
};

} // namespace hem::vdoubler
