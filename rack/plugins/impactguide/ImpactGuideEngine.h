// HEM ImpactGuide - adaptive spectral dynamics (a resonance tamer). Written from scratch for the rack.
//   Short-time Fourier transform (Hann, 75 % overlap; QUALITY 2048 points, LOW LATENCY 512). Every frame the stereo-linked
//   spectrum is compared with its own smoothed outline (about half an octave wide): a bin that sticks up above the
//   outline is a resonance / harsh peak, and it is turned down by (how far it sticks up) - with the KNEE (HARD 0 /
//   MED 6 / SOFT 12 dB) - never deeper than THRESHOLD (0 = NO PROCESSING .. -36 dB). The FOCUS BAND (bell / shelves,
//   +-12 dB) makes a region more (+) or less (-) sensitive; TILT moves the outline so it is looser on the highs
//   (BRIGHT) or the lows (DARK), +-3 dB / octave around 1 kHz. SPEED = how fast each bin's reduction follows
//   (SLOW 500 ms .. FAST 5 ms; attack 4x faster). WET / DRY blends with the time-aligned dry, AUTO GAIN puts back the
//   lost power (slow, +-12 dB), LEVEL MATCH sets OUTPUT GAIN once so output and input match, OUTPUT GAIN last.
//   Latency = the FFT size (2048 / 512). THRESHOLD 0 passes the time-aligned dry exactly.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ImpactGuideParams.h"
#include "RackEngine.h"
#include "RtFft.h"
#include "dsp/Analyzer.h"
#include "dsp/Util.h"

#include <array>
#include <atomic>
#include <complex>
#include <vector>

namespace hem::impactguide {

enum : int {
    kTVuIn = 0, kTVuOut, kTPkIn, kTPkOut, kTClipIn, kTClipOut, kTAuto, kTMaxGr,
    kTSpec = 16,                                     // input spectrum, Analyzer::kPoints values
    kTGr = kTSpec + hem::dsp::Analyzer::kPoints,     // gain reduction per display point (dB >= 0)
};

class ImpactGuideEngine : public hem::rack::Engine {
public:
    static constexpr int kMaxN = 2048;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return n_; }
    int maxLatencySamples() const override { return kMaxN; }
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    bool outputParam(int& index, double& plain) override;
    // tests
    double grAt(double f) const;
    double autoGainDb() const { return autoDb_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    void frame();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    int mode_ = -1, n_ = 2048, hop_ = 512;
    hem::rt::RtFft fft2048_, fft512_;
    std::vector<double> win2048_, win512_;
    std::array<std::vector<double>, 2> in_, out_;
    std::array<std::vector<std::complex<double>>, 2> spec_;
    std::vector<double> db_, pre_, gr_, grS_, weight_;
    int pos_ = 0, count_ = 0, outPos_ = 0;
    double depth_ = 0.0, kneeW_ = 6.0, cA_ = 0.1, cR_ = 0.02;
    std::array<hem::dsp::Delay, 2> dry_;
    hem::dsp::Smooth wetSel_, mix_, outG_, autoG_;
    hem::dsp::Analyzer an_;
    std::array<float, hem::dsp::Analyzer::kPoints> grDisp_{};
    std::array<int, hem::dsp::Analyzer::kPoints> dispBin_{};
    // levels
    double msIn_ = 0.0, msOut_ = 0.0, pIn_ = 0.0, pOut_ = 0.0, cVu_ = 0.001, cPow_ = 0.0001, pkIn_ = 0.0, pkOut_ = 0.0, pkFall_ = 0.999;
    double powIn_ = 0.0, powWet_ = 0.0, powOut_ = 0.0, autoDb_ = 0.0;
    bool clipIn_ = false, clipOut_ = false;
    std::atomic<bool> matchReq_{false};
};

} // namespace hem::impactguide
