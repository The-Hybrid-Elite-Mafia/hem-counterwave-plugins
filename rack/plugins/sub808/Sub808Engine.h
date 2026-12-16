// HEM Sub-Bass & 808 Architect - engine.
// Signal path (all at the oversampled rate): low-cut -> phase align (allpass rotation at the 808's note) / invert ->
// split into SUB band (4th-order low-pass, tracks the note) + the rest -> character EQ + sub drive (calibrated
// saturation) + octave-down (SUB BOOM) -> 808 punch / sustain tightness / kick duck gains -> harmonic exciter (2nd..5th
// harmonics from the sub band, for small speakers) -> recombine -> dry/wet -> mono-maker / mono-lock -> trim -> clip.
// A YIN pitch tracker (decimated, off the signal path) finds the 808's note; a decimated FFT feeds the sub analyser.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "Sub808Params.h"
#include "dsp/Biquad.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"
#include "RtFft.h"

#include <array>
#include <complex>
#include <vector>

namespace hem::sub808 {

class Sub808Engine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return os_[0].latency(); }
    int maxLatencySamples() const override { return 56; }
    double tailSeconds() const override { return 0.5; }
    void publish(hem::rack::Telemetry& t) override;

    // test access
    double trackedHz() const { return have_ ? f0s_ : 0.0; }
    double usedHz() const { return fUse_; }
    double splitHz() const { return split_; }
    double duckDb() const { return duckDb_; }
    bool sideActive() const { return sideActive_; }
    double correlation() const { return corr_; }
private:
    struct Ch {
        std::array<dsp::Biquad, 2> lc{}, split{}, splitHp{}, harmHp{}, octLp{};
        dsp::Biquad dryAp{};      // the dry path gets the crossover's allpass so DRY/WET never combs
        std::array<dsp::Biquad, 2> eq{};
        dsp::Biquad dc{};
        double ap = 0.0;          // first-order allpass state
        dsp::AdaaTanh sat{};
        double hEnv = 0.0, oEnv = 0.0;
        double flip = 1.0;        // octave divider
        bool armed = true;
    };
    void configure();
    void designSplit();
    inline double curve(Ch& c, double x);
    void runTracker();
    void runAnalyzer();
    static double curveStatic(int character, double x);

    // settings
    double fs_ = 48000.0, rate_ = 96000.0;
    int F_ = 2, osLog2_ = 1, osActive_ = -1, channels_ = 2, maxBlock_ = 4096;
    int view_ = 0, clip_ = kClipSoft, character_ = kClean808, trackMode_ = kAuto, quality_ = kNormal;
    double drive_ = 0.0, punch_ = 0.0, tight_ = 0.0, trim_ = 1.0;
    bool monoLock_ = false, duckOn_ = false, phaseOn_ = false, invert_ = false, link_ = true, trackOn_ = true;
    bool lowCutOn_ = true, mixOn_ = true;
    double duckAmt_ = 6.0, duckAtt_ = 5.0, duckRel_ = 120.0, duckFreq_ = 60.0, angle_ = 0.0, sens_ = 50.0, manual_ = 55.0;
    double lowCut_ = 20.0, harm2_ = 0.0, harmW_ = 0.0, mix_ = 1.0, monoMaker_ = 0.0, monoCut_ = 120.0;
    bool dirty_ = true;

    // derived
    double g_ = 1.0, k_ = 1.0, apA_ = 1.0, split_ = 150.0, splitDesigned_ = -1.0;
    double eFa_ = 0, eFr_ = 0, eSa_ = 0, eSr_ = 0, tFa_ = 0, tFr_ = 0, tSr_ = 0, hA_ = 0, hR_ = 0;
    double dA_ = 0, dR_ = 0;
    int splitTimer_ = 0;

    // mono stages: Linkwitz-Riley split of the side signal, the mid gets the matching allpass (image stays put)
    struct MonoStage {
        std::array<dsp::Biquad, 2> lp{}, hp{};
        dsp::Biquad apM{};
        void reset() { for (auto& b : lp) b.reset(); for (auto& b : hp) b.reset(); apM.reset(); }
        inline void tick(double& M, double& S, double amount) {
            const double lo = lp[1].tick(lp[0].tick(S)), hi = hp[1].tick(hp[0].tick(S));
            S = hi + (1.0 - amount) * lo;
            M = apM.tick(M);
        }
    };
    MonoStage mm_{}, ml_{};

    // state
    std::array<Ch, 2> ch_{};
    std::array<dsp::Oversampler, 2> os_{};
    double eF_ = 0, eS_ = 0, tF_ = 0, tS_ = 0, pk_ = 0, pkFall_ = 0.999;
    double gain_ = 1.0, gp_ = 0, gt_ = 0;
    dsp::Biquad keyBp_{};
    double keyEnv_ = 0.0, duckDb_ = 0.0;
    bool sideActive_ = false;
    int sideHold_ = 0;

    // pitch tracker / analyser (decimated to ~6 kHz)
    int D_ = 8, dcount_ = 0;
    double fd_ = 6000.0;
    std::array<dsp::Biquad, 2> trkLp_{}, anaLp_{}, subLp_{}, corrLp_{}, corrLpR_{};
    static constexpr int kRing = 2048, kFft = 2048;
    std::vector<float> dIn_, dOut_;
    int dPos_ = 0, hopCount_ = 0, anaCount_ = 0;
    std::vector<double> yinBuf_, yinD_;
    double f0s_ = 55.0, conf_ = 0.0, fUse_ = 55.0;
    bool have_ = false;
    int silentHops_ = 0;
    std::vector<float> pitchHist_;
    int pitchPos_ = 0;
    hem::rt::RtFft fft_;
    std::vector<double> win_;
    std::vector<std::complex<double>> fbuf_;
    std::vector<float> specOut_, specIn_, wave_, harmBars_;

    // meters
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    dsp::PeakMeter subM_{};
    double inMs_ = 0, outMs_ = 0, harmMs_ = 0, subMs_ = 0, msCoef_ = 0.001;
    double cLR_ = 0, cLL_ = 0, cRR_ = 0, corrCoef_ = 0.0001, corr_ = 1.0;
    float duckShow_ = 0, punchShow_ = 0, tightShow_ = 0;
};

} // namespace hem::sub808
