// HEM BusFoundry - flexible bus compressor. Written from scratch for the rack on the shared CompCore (VCA-style
// detector + quadratic soft-knee gain computer).
//   THRESHOLD -40..+10 dB, RATIO 1.5..INF, ATTACK 0.03..30 ms, RELEASE 0.05..2 s or VAR (the VARIABLE RELEASE knob),
//   KNEE HARD 0 / MEDIUM 6 / SOFT 12 dB.
//   DETECTOR WEIGHT  NORMAL = RMS (smooth, follows loudness), MEDIUM = half RMS half peak, STRONG = peak (grabs hits)
//   TOPOLOGY         FEEDBACK (the detector hears the compressed output: smoother, "breathing") or FEEDFORWARD
//   STEREO LINK      IND (each side on its own) .. 100 % (both sides get the larger reduction: the image never shifts)
//   LINK FILTER      what the detector hears: OFF, HP (150 Hz: kick / 808 don't pump the bus), LP (2 kHz: only the
//                    body drives it), BP (1 kHz band: the midrange)
//   EXT SIDECHAIN    ON = the side-chain input drives the reduction. A key from another track can only be heard
//                    feed-forward, so ON always runs FEEDFORWARD ("FEEDFORWARD ONLY" on the plate)
//   AUTO MAKEUP      AUTO adds back what the curve takes from a -6 dBFS peak; OUTPUT MAKEUP +-24 dB on top
//   ANALOG           ON = warm transformer-style saturation after the gain cell (level held)
//   COMP IN          OUT = no gain reduction (makeup and ANALOG stay), to compare level-matched
//   VU (L / R)       IN, GR or OUT (0 VU = -18 dBFS; in GR the needle falls from 0 by the reduction).
//   CLIP             lights when the output passes 0 dBFS; RESET clears it. Zero latency. MASTER BYPASS = the input.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "BusFoundryParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>

namespace hem::busfoundry {

enum : int { kTVuL = 0, kTVuR, kTClip, kTGrL, kTGrR, kTAutoMk };

class BusFoundryEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override { if (id == 1) clipReset_ = true; }
    double grDb(int c) const { return gr_[static_cast<std::size_t>(c)]; }
    double autoMakeupDb() const { return autoMk_; }
    bool clipped() const { return clip_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, clip_ = false, clipReset_ = false;
    std::array<hem::dsp::CompCore, 2> core_{};
    std::array<std::array<hem::dsp::Biquad, 2>, 2> lf_{};
    std::array<hem::dsp::Warmth, 2> warm_{};
    std::array<double, 2> ms_{}, gr_{}, vuIn_{}, vuOut_{};
    double msC_ = 0.01, vuC_ = 0.001, autoMk_ = 0.0;
    hem::dsp::Smooth mk_;
};

} // namespace hem::busfoundry
