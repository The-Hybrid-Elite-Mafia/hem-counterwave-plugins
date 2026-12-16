// HEM EQ 6-Band - engine. Written from scratch for the rack (band design: plugins/eqshared/EqDesign.h).
//   6 bands (BELL / LOW SHELF / HIGH SHELF / NOTCH, FREQ range per band as on the plate, GAIN +-18 dB, Q 0.1-10)
//   + HPF and LPF (each ON/OFF, 6 / 12 / 18 / 24 dB per octave Butterworth). SLOPE = the shelves' steepness.
//   MODE  PARAMETRIC  analog-matched IIR, Q exactly as set
//         GRAPHIC     proportional Q: small moves are broad, big moves narrow (the console / graphic-EQ feel)
//         DYNAMIC     each band acts in proportion to the level in its own range: nothing below -50 dBFS, the full
//                     GAIN from -20 dBFS up (a cut only bites when that range gets loud; a boost lifts only what plays)
//         LINEAR      the same curve as a linear-phase FIR (no phase shift; latency 2304 samples at 48 kHz)
//   Settings glide (log FREQ, linear GAIN / Q, every 32 samples): no zipper noise. EQ power off = the input, delayed
//   by the current latency.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EqDesign.h"
#include "Eq6BandParams.h"
#include "LinearEq.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Util.h"

#include <array>

namespace hem::eq6 {

enum : int { kTRate = 0, kTEff0 = 1, kTSpec = 16 };

struct Settings {
    std::array<int, 6> type{};
    std::array<double, 6> f{}, g{}, q{};
    bool hpOn = false, lpOn = false;
    double hpF = 20.0, lpF = 20000.0;
    int hpSlope = 3, lpSlope = 3, mode = kParametric, shelf = 1;
};
// the 8 filter blocks (6 bands, HPF, LPF) for a setting; eff = each band's gain right now (DYNAMIC mode scales it)
std::array<hem::eqs::BandSpec, 8> specs(const Settings& s, const std::array<double, 6>& eff);
double effectiveQ(const Settings& s, int b, double gain);

class Eq6BandEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return target_.mode == kLinear ? lin_.latency() : 0; }
    int maxLatencySamples() const override { return lin_.latency(); }
    double tailSeconds() const override { return 0.2; }
    void publish(hem::rack::Telemetry& t) override;
    double effGain(int b) const { return eff_[static_cast<std::size_t>(b)]; }

private:
    void glide();
    void redesign();
    void designFir();
    double fs_ = 48000.0;
    Settings target_, cur_;
    bool power_ = true, moving_ = true, firDirty_ = true;
    int firHold_ = 0, lastMode_ = -1;
    std::array<double, 6> eff_{}, env_{};
    std::array<hem::dsp::Biquad, 6> det_{};
    double envC_ = 0.01;
    std::array<hem::eqs::BandChain<8>, 2> chain_{};
    hem::eqs::LinearEq lin_;
    std::array<hem::dsp::Delay, 2> dry_{};
    hem::dsp::Analyzer an_;
    unsigned count_ = 0;
};

} // namespace hem::eq6
