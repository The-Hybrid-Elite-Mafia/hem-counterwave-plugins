// HEM S.I.P.A - Stereo Image & Phase Architect. Works in mid (M = (L+R)/2) and side (S = (L-R)/2):
//   PHASE CONTROL  NORMAL / INVERT L / INVERT R / SWAP L/R (fixes the recording first)
//   PHASE ROTATE   rotates the right channel's phase against the left by -180..+180 degrees at every frequency
//                  (Hilbert all-pass pair; both channels share the same all-pass so only the difference moves)
//   WIDTH          side level 0-200 %          PAN LAW   mid level change as WIDTH moves: dB per 100 % of width
//                                                        (-3 = loudness held, 0 = none, + = centre pushed up)
//   CENTER FOCUS   takes the 200 Hz - 5 kHz part out of the side (lead vocal / snare stay centred), 0-100 %
//   DEPTH          a 12 ms echo of the side only (space in front-back, vanishes in mono), 0-100 %
//   MONO BASS      side high-passed (Linkwitz-Riley 24 dB) at this frequency; below 20 Hz = off
//   HARMONIC WIDTH upper harmonics of the mid's top end (above 1.5 kHz) placed in the side: width that is
//                  mono-safe (cancels in mono)
//   AIR ENHANCE    high shelf at 10 kHz: up to +6 dB on the side, +3 dB on the mid
//   HPF / LPF SIDE side-only filters (20 Hz / 20 kHz = off)
//   DYNAMIC WIDTH  pulls the side towards 10 dB under the mid: narrow parts open up, over-wide parts calm down
//                  (+-6 dB at 100 %)
//   STEREO MODES   STEREO, MID / SIDE (M on the left, S on the right), SIDE ONLY, MONO; MID / SIDE BALANCE
//                  -100 (mid only) .. +100 (side only)
//   MONO CHECK     listen in mono; OUTPUT and OUTPUT TRIM: level. BYPASS: the input.
// Zero latency.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "SipaParams.h"
#include "StereoTools.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::sipa {

enum : int { kTInPkL = 0, kTInPkR, kTOutPkL, kTOutPkR, kTCorr, kTWidthNow, kTPhaseDeg, kTSideDb, kTMidDb, kTGonL = 32, kTGonR = 32 + 256, kGonN = 256 };

// 90-degree phase-difference all-pass pair (4 second-order sections each), ~15 Hz - 20 kHz at 44.1-96 kHz
struct HilbertPair {
    std::array<double, 4> ca{}, cb{};
    std::array<std::array<double, 2>, 4> xa{}, ya{}, xb{}, yb{};
    double bDelay = 0.0;
    void init() {
        const double a[4] = {0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737};
        const double b[4] = {0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278};
        for (int k = 0; k < 4; ++k) { ca[static_cast<std::size_t>(k)] = a[k] * a[k]; cb[static_cast<std::size_t>(k)] = b[k] * b[k]; }
        reset();
    }
    void reset() {
        for (auto* v : {&xa, &ya, &xb, &yb})
            for (auto& s : *v) s = {0.0, 0.0};
        bDelay = 0.0;
    }
    static inline double chain(double x, const std::array<double, 4>& c, std::array<std::array<double, 2>, 4>& xs, std::array<std::array<double, 2>, 4>& ys) {
        for (std::size_t k = 0; k < 4; ++k) {
            const double y = c[k] * (x + ys[k][1]) - xs[k][1];
            xs[k][1] = xs[k][0];
            xs[k][0] = x;
            ys[k][1] = ys[k][0];
            ys[k][0] = y;
            x = y;
        }
        return x;
    }
    // re = the first branch (one sample later), im = the second branch, 90 degrees apart (Niemitalo's design)
    inline void tick(double x, double& re, double& im) {
        const double a = chain(x, ca, xa, ya);
        re = bDelay;
        bDelay = a;
        im = chain(x, cb, xb, yb);
    }
};

class SipaEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    double correlation() const { return corr_.value(); }
    double dynGainDb() const { return hem::dsp::linToDb(dynG_); }

private:
    double P(int k) const { return v_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> v_{};
    bool dirty_ = true;
    hem::dsp::Smooth width_, midG_, sideG_, outG_, rot_, focus_, depth_, harm_, rotMix_;
    HilbertPair hl_, hr_;
    hem::stereo::Lr4HighPass monoBass_;
    hem::dsp::Biquad focusBp_, harmHp_, sideHpf_, sideLpf_, airS_, airM_;
    hem::dsp::AdaaTanh harmSat_;
    hem::dsp::Delay depthLine_;
    int depthTap_ = 576;
    double sideEnv_ = 0.0, midEnv_ = 0.0, envK_ = 0.001, dynG_ = 1.0, dynK_ = 0.0001;
    bool mbOn_ = false, hpfOn_ = false, lpfOn_ = false, airOn_ = false;
    hem::stereo::Correlation corr_;
    std::array<hem::dsp::PeakMeter, 4> pk_{};
    hem::stereo::Rms midRms_, sideRms_;
    hem::stereo::PairBuffer<kGonN> gon_;
};

} // namespace hem::sipa
