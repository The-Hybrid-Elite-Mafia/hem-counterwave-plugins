// HEM HitContour - transient shaper. Written from scratch for the rack.
//   ATTACK: a fast peak follower against a slower one whose rise time is DURATION; the gap between them (dB) is the
//   start of every hit. SENSITIVITY sets how loud a hit must be (-30 .. -80 dBFS) and how strongly a small jump counts;
//   SHAPE bends the gap: NEEDLE = thin sharp spike, NAIL = straight, BLUNT = wide and round. AMOUNT +-100 = +-18 dB.
//   SUSTAIN: a slow follower that lets go over DURATION against a fast one; the gap is the tail of every hit. SHAPE
//   LINEAR / NONLINEAR (only the deep tail) / SOFT LINEAR (eased). AMOUNT +-100 = +-18 dB.
//   MIX blends with the dry signal, OUTPUT sets the level, GUARD protects the output: CLIP = soft clip from -1 dBFS
//   to a 0 dBFS ceiling, LIMIT = zero-latency peak limiter at -0.3 dBFS. OVER counts input-side overs the guard caught;
//   REDUCTION shows the guard's largest reduction. The scrolling screen shows input, output and the gain change.
//   Zero latency. MASTER BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HitContourParams.h"
#include "RackEngine.h"
#include "dsp/Util.h"

#include <array>

namespace hem::hitcontour {

enum : int {
    kTInDb = 0, kTOutDb, kTGainDb, kTGuardRed, kTOvers, kTMaxRed,
    kTHist = 16, kHistN = 320, // input / output / gain change columns (5 ms each, 1.6 s)
};
constexpr int kTHistIn = kTHist, kTHistOut = kTHist + kHistN, kTHistGain = kTHist + 2 * kHistN;

class HitContourEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    double lastGainDb() const { return gSm_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    // followers (linear)
    double aFast_ = 0.0, aSlow_ = 0.0, sFast_ = 0.0, sSlow_ = 0.0;
    double cPeakA_ = 1.0, cAtkRel_ = 0.0, cAtkSlow_ = 0.0, cSusFastRel_ = 0.0, cSusSlowAtk_ = 0.0, cSusSlowRel_ = 0.0, cGain_ = 1.0;
    double gSm_ = 0.0;
    hem::dsp::Smooth mix_, out_;
    // guard
    double limG_ = 1.0, limRel_ = 0.0;
    double guardRed_ = 0.0, maxRed_ = 0.0;
    int overs_ = 0, overHold_ = 0, overHoldLen_ = 2400;
    // meters + history
    double inPk_ = 0.0, outPk_ = 0.0, pkFall_ = 0.999;
    int colLen_ = 240, colPos_ = 0, histPos_ = 0;
    double colIn_ = 0.0, colOut_ = 0.0, colGain_ = 0.0;
    std::array<float, kHistN> hIn_{}, hOut_{}, hGain_{};
};

} // namespace hem::hitcontour
