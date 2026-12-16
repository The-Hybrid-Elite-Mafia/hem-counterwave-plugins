// HEM Reverb - engine. Written from scratch for the rack.
//   input -> PRE-DELAY -> EARLY REFLECTIONS (8 taps per side, pattern per ALGORITHM, spaced by SIZE)
//                      -> DIFFUSION (4 input allpasses) -> tank
//   tank, HALL / PLATE / ROOM / CHAMBER: 8-line feedback delay network, Hadamard mixing (lossless), line lengths per
//        algorithm x SIZE, each line's gain from DECAY (RT60: g = 10^(-3 d / (RT fs))), a one-pole low-pass at DAMPING
//        in every line (highs die sooner), MODULATION = 0..2 Hz wobble of four lines (0 = still)
//   tank, SPRING: 64-stage dispersive allpass chain (the "boing" chirp) inside a single feedback loop, low-passed
//   FREEZE: lines lossless, no damping, no new input: the tail holds
//   wet -> LOW CUT / HIGH CUT -> WIDTH (mid / side) -> MIX (dry full up to 50 %) -> OUTPUT -> BYPASS crossfade
// Meters: IN / OUT peak + hold, VU in / out (0 VU = -18 dBFS), tail level.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "ReverbParams.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::reverb {

enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTVuIn, kTVuOut, kTTail, kTRt60 };

class ReverbEngine : public hem::rack::Engine {
public:
    static constexpr int kLines = 8;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 12.0; }
    void publish(hem::rack::Telemetry& t) override;

private:
    struct Ring {
        std::vector<float> b;
        int w = 0, n = 1;
        void prepare(int len) { n = std::max(2, len); b.assign(static_cast<std::size_t>(n), 0.0f); w = 0; }
        void clear() { std::fill(b.begin(), b.end(), 0.0f); w = 0; }
        inline void push(double x) { b[static_cast<std::size_t>(w)] = static_cast<float>(x); if (++w >= n) w = 0; }
        inline double tap(int d) const { int i = w - 1 - d; while (i < 0) i += n; return b[static_cast<std::size_t>(i)]; }
        inline double tapf(double d) const {
            const int i = static_cast<int>(d);
            const double f = d - i;
            return tap(i) * (1.0 - f) + tap(i + 1) * f;
        }
    };
    struct Ap {
        Ring r;
        int d = 1;
        inline double tick(double x, double g) {
            const double z = r.tap(d - 1);
            const double v = x + g * z;
            r.push(v);
            return z - g * v;
        }
    };
    void configure();

    double fs_ = 48000.0;
    // settings
    double pre_ = 0.0, size_ = 2.0, decay_ = 2.0, damp_ = 20000.0, diff_ = 0.7, early_ = 0.0, modHz_ = 0.0, mix_ = 0.0, outDb_ = 0.0;
    double lowCut_ = kLowCutOff, highCut_ = kHighCutOff, width_ = 1.0;
    int algo_ = kHall;
    bool freeze_ = false, bypass_ = false, dirty_ = true;
    // derived
    std::array<double, kLines> len_{}, g_{};
    double dampC_ = 1.0, preS_ = 0.0, dryG_ = 1.0, wetG_ = 0.0, outG_ = 1.0, apG_ = 0.0, modInc_ = 0.0, modAmp_ = 0.0;
    std::array<std::array<double, 8>, 2> erT_{}, erG_{};
    double springLen_ = 1.0, springG_ = 0.0, springC_ = 1.0;
    bool lcOn_ = false, hcOn_ = false;
    // state
    std::array<Ring, 2> inBuf_{};
    std::array<std::array<Ap, 4>, 2> diffAp_{};
    std::array<Ring, kLines> line_{};
    std::array<double, kLines> lp_{};
    std::array<Ring, 2> spring_{};
    std::array<std::array<double, 64>, 2> chirpX_{}, chirpY_{};
    std::array<double, 2> springLp_{};
    std::array<dsp::Biquad, 2> lc_{}, hc_{};
    double lfo_ = 0.0, byMix_ = 0.0, byStep_ = 0.001;
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    std::array<double, 3> vu_{};
    double vuC_ = 0.001;
};

} // namespace hem::reverb
