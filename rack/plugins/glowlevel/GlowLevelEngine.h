// HEM GlowLevel - optical-style leveler. Written from scratch for the rack on the framework's CompCore (Opto model:
// light-dependent attack, two-stage release with memory).
//   COMPRESSION sets how far the signal is pulled down (threshold 0 .. -40 dBFS; 0 = off), MODE COMPRESS = 3:1 soft,
//   LIMITER = 20:1. GAIN = makeup 0 .. +30 dB; AUTO MAKEUP adds back ~70 % of the average reduction (slow, 2 s).
//   HI FREQ: detector emphasis; 100 = FLAT, lower = the detector hears the highs louder (up to +12 dB above 2 kHz)
//   so sibilant / bright parts get pulled down more. MIX blends with the dry, POST-MIX TRIM after the blend.
//   ANALOG NOISE adds mains hum (50 / 60 Hz + harmonics, -78 dBFS) and hiss (-92 dBFS).
//   VU: IN / GR / OUT (0 VU = a sine peaking at -18 dBFS). CLIP lamp over 0 dBFS, RESET. Zero latency. BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "GlowLevelParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::glowlevel {

enum : int { kTVu = 0, kTGr, kTClip, kTMakeup };

class GlowLevelEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    double gr() const { return comp_.gr; }
    double autoMakeup() const { return autoMk_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, compOn_ = false, emphOn_ = false;
    hem::dsp::CompCore comp_;
    std::array<hem::dsp::Biquad, 2> emph_{};
    hem::dsp::Smooth gain_, mix_, trim_;
    double avgGr_ = 0.0, avgC_ = 0.0, autoMk_ = 0.0;
    double vuIn_ = 0.0, vuOut_ = 0.0, vuC_ = 0.001;
    bool clip_ = false;
    hem::dsp::Biquad humLp_;
    double humPh_ = 0.0;
    uint32_t rng_ = 777u;
};

} // namespace hem::glowlevel
