// HEM StrikeClamp - fast FET-style character compressor. Written from scratch for the rack on the framework's CompCore
// (Fet model: instant peak detector, no hold).
//   INPUT drives the signal into a fixed 0 dBFS threshold (the soft knee starts there; more INPUT = more compression), OUTPUT sets the level after
//   it (+-24 dB). ATTACK 1..7 = 800 us .. 20 us, RELEASE 1..7 = 1.1 s .. 50 ms (7 = fastest, like the classic dials).
//   RATIO 4 / 8 / 12 / 20 (knee 6 / 4 / 3 / 2 dB) and MAX = "all buttons in": infinite ratio that over-compresses
//   (loud peaks come out LOWER than the threshold, up to 30 %), slower release and much more grit.
//   MODEL: MODE A = the gritty revision (biased tanh colour that grows with the reduction, up to drive 1.6),
//   MODE B = the cleaner, smoother revision (knee +4 dB, colour drive up to 0.5). No reduction = no colour (exact).
//   COMPRESSION OFF = the gain cell is out (INPUT/OUTPUT/MIX/TRIM still work). AUTO MAKEUP: cancels INPUT and adds
//   back ~70 % of the average reduction (slow, 2 s) so the level stays roughly put while you drive.
//   MIX blends with the dry input, POST-MIX TRIM after. ANALOG NOISE: mains hum (-78 dBFS) + hiss (-92 dBFS).
//   VU IN / GR / OUT (0 VU = -18 dBFS sine). CLIP lamp over 0 dBFS + RESET. Zero latency. BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "StrikeClampParams.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::strikeclamp {

enum : int { kTVu = 0, kTGr, kTClip, kTMakeup };

class StrikeClampEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    double gr() const { return grOut_; }
    double autoMakeup() const { return autoMk_; }
    // static reduction (dB) for a level `over` dB above the threshold, with the MAX over-compression
    static double staticGr(double over, int ratio, int model);

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    hem::dsp::CompCore comp_;
    std::array<hem::dsp::Warmth, 2> warm_{};
    hem::dsp::Smooth in_, out_, mix_, trim_, col_;
    double colourMax_ = 1.0, grOut_ = 0.0;
    double avgGr_ = 0.0, avgC_ = 0.0, autoMk_ = 0.0;
    double vuIn_ = 0.0, vuOut_ = 0.0, vuC_ = 0.001;
    bool clip_ = false;
    hem::dsp::Biquad humLp_;
    double humPh_ = 0.0;
    uint32_t rng_ = 4242u;
};

} // namespace hem::strikeclamp
