// HEM BandMotion - six-band dynamic EQ with high / low pass. Written from scratch for the rack on the shared band
// design (eqshared/EqDesign.h).
//   Each band (BELL / LOW SHELF / HIGH SHELF at FREQUENCY and Q) has a static GAIN (+-18 dB) and moves by up to RANGE
//   (0 .. -24 dB) while the level its detector finds is over THRESHOLD (4:1 above the threshold with a 6 dB soft knee,
//   ATTACK / RELEASE ballistics; RELEASE MODE AUTO lets go faster after short peaks and slower after long loud parts).
//   CHANNEL MODE per band (and for HP / LP): STEREO (left and right), MID (the centre only) or SIDE (the width only).
//   DETECTOR  BAND ONLY = a band-pass at the band's FREQUENCY / Q feeds its detector; FULL RANGE = the whole signal.
//   SOURCE    INTERNAL = the input, EXTERNAL = the side-chain input (e.g. the kick ducks the bass band).
//   SC SOLO   hear what the selected band's detector hears; HP / LP SOLO hear what that filter takes away (the
//             mirror filter at the same frequency and slope).
//   HP / LP   Butterworth 6 / 12 / 18 / 24 dB per octave. MIX dry / processed; OUTPUT. Zero latency, BYPASS exact.
//   Analyzer  source PRE / POST / SC / OFF, channel L / R / MID / SIDES, PEAK (held, falls 20 dB/s) or RMS, AVERAGE /
//             MOVING AVG / MAX HOLD, PINK (+3 dB/oct tilt, pink noise reads flat) / WHITE / BANDS (the band curves).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "BandMotionParams.h"
#include "EqDesign.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::bandmotion {

enum : int { kTDyn0 = 0, kTLvl0 = 8, kTSc = 16, kTOutL, kTOutR, kTSpec = 32 };

class BandMotionEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    double dynDb(int b) const { return dyn_[static_cast<std::size_t>(b)]; }
    // the curve the faceplate draws: every band's gain (+ the dynamic part when `dyn` is given) and HP / LP, dB at f
    static double curveDb(const std::vector<double>& plain, const double* dyn, double f, double fs);

private:
    struct Sec {
        hem::eqs::BandCoefs c;
        std::array<std::array<hem::dsp::Biquad, 2>, 2> s{}; // [channel][section]
        void set(const hem::eqs::BandCoefs& n) {
            if (n.n != c.n)
                for (auto& ch : s)
                    for (auto& q : ch) q.reset();
            c = n;
            for (auto& ch : s)
                for (int k = 0; k < n.n; ++k) ch[static_cast<std::size_t>(k)].c = n.c[static_cast<std::size_t>(k)];
        }
        void reset() {
            for (auto& ch : s)
                for (auto& q : ch) q.reset();
        }
        inline double run(int ch, double x) {
            for (int k = 0; k < c.n; ++k) x = s[static_cast<std::size_t>(ch)][static_cast<std::size_t>(k)].tick(x);
            return x;
        }
        // in place on L / R in the given channel mode
        inline void apply(int mode, double& l, double& r, int nch) {
            if (c.n == 0) return;
            if (mode == kStereo || nch < 2) {
                l = run(0, l);
                if (nch > 1) r = run(1, r);
                return;
            }
            double m = 0.5 * (l + r), sd = 0.5 * (l - r);
            if (mode == kMid) m = run(0, m);
            else sd = run(0, sd);
            l = m + sd;
            r = m - sd;
        }
    };
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    double B(int b, int k) const { return P(bp(b, k)); }
    void configure();
    void design(int b);
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    std::array<bool, kBands> bandDirty_{};
    std::array<Sec, kBands> band_{};
    Sec hp_, lp_, hpSolo_, lpSolo_; // solo = the mirror filter at the same frequency / slope: what the filter takes away
    std::array<std::array<hem::dsp::Biquad, 2>, kBands> det_{}; // [band][channel] detector band-pass
    std::array<double, kBands> env_{}, dyn_{}, lvl_{}, designed_{}, over_{}, aC_{}, rC_{};
    unsigned count_ = 0;
    double fall_ = 0.99;
    hem::dsp::Smooth mix_, outG_;
    hem::dsp::Analyzer an_;
    std::array<float, hem::dsp::Analyzer::kPoints> held_{};
    int heldMode_ = -1;
    double scPk_ = 0.0;
    std::array<double, 2> outPk_{};
};

} // namespace hem::bandmotion
