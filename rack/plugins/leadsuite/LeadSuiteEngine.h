// HEM LeadSuite - a complete lead-vocal channel strip in signal order:
//   INPUT -> GATE -> COMPRESSOR -> 5-band EQ -> DE-ESSER -> SATURATION -> OUTPUT
//   GATE        opens above THRESHOLD (4 dB of hysteresis), ATTACK = how fast it opens, HOLD keeps it open after the
//               voice stops, RELEASE = how fast it closes (to -80 dB). THRESHOLD at -80 = off.
//   COMPRESSOR  stereo-linked peak compressor (the rack's CompCore, VCA model): THRESHOLD, RATIO, ATTACK, RELEASE,
//               KNEE SOFT (8 dB) / HARD
//   EQ          LF low shelf, LMF / MF / HMF bells, HF high shelf: ON, FREQ, GAIN +-15 dB, Q (shelves: the slope)
//   DE-ESSER    listens above FREQ (2nd-order high-pass) and, while that part is too loud, pulls a high shelf at
//               FREQ down by the overshoot. AMOUNT sets both how low the trigger level goes and how deep it may cut
//               (0 = off, 100 % = trigger -42 dBFS, up to 20 dB)
//   SATURATION  DRIVE 0-100 % (0 = clean, up to +24 dB into the curve; the output is trimmed so a -12 dBFS peak
//               keeps its level, the way a hardware unit's output knob is set after driving it):
//               TAPE (symmetric, soft top-end loss), TUBE (2nd harmonic), ANALOG (gentle mix of both),
//               SOLID (harder cubic knee). Run at 2x the sample rate with first-order ADAA on top.
// Latency 32 samples (0.7 ms, the oversampler's filters; constant, so nothing jumps when DRIVE comes up).
// BYPASS = the dry input, latency-aligned.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EqDesign.h"
#include "LeadSuiteParams.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/CompCore.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>

namespace hem::lead {

enum : int { kTRate = 0, kTInL, kTInR, kTOutL, kTOutR, kTGr, kTGate, kTDs, kTSat, kTSpec = 16 };

// first-order anti-aliased cubic soft clip (SOLID): f(x) = x - x^3/3 inside +-1, +-2/3 outside
struct AdaaCubic {
    double x1 = 0.0;
    void reset() { x1 = 0.0; }
    static double f(double x) { return std::fabs(x) < 1.0 ? x - x * x * x / 3.0 : (x > 0 ? 2.0 / 3.0 : -2.0 / 3.0); }
    static double F(double x) {
        const double a = std::fabs(x);
        return a < 1.0 ? x * x / 2.0 - x * x * x * x / 12.0 : 5.0 / 12.0 + 2.0 / 3.0 * (a - 1.0);
    }
    inline double tick(double x) {
        const double d = x - x1;
        const double y = std::fabs(d) < 1e-6 ? f(0.5 * (x + x1)) : (F(x) - F(x1)) / d;
        x1 = x;
        return y;
    }
};

class LeadSuiteEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    static constexpr int kLatency = 32;
    int latencySamples() const override { return kLatency; }
    double tailSeconds() const override { return 0.3; }
    void publish(hem::rack::Telemetry& t) override;
    // what the sections are doing (tests)
    double grDb() const { return comp_.gr; }
    double gateDb() const { return gateDb_; }
    double deEssDb() const { return dsDb_; }
    // one channel through the saturation stage (tests)
    double saturate(int ch, double x);
    double satTrim() const { return satTrim_; }

private:
    double P(int k) const { return v_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> v_{};
    bool dirty_ = true;
    hem::dsp::Smooth inG_, outG_;
    // gate
    double gateEnv_ = 0.0, gateGain_ = 0.0, gateDb_ = 0.0;
    int gateHold_ = 0;
    bool gateOpen_ = false;
    double gAtt_ = 1.0, gRel_ = 1.0, gFall_ = 0.99;
    // compressor
    hem::dsp::CompCore comp_;
    // EQ
    std::array<hem::eqs::BandChain<kBands>, 2> eq_{};
    // de-esser: detector = 2nd-order high-pass at FREQ; cut = a high shelf at FREQ, redesigned every 16 samples
    std::array<hem::dsp::Biquad, 2> dsHp_{};
    std::array<hem::eqs::BandChain<1>, 2> dsShelf_{};
    double dsEnv_ = 0.0, dsDb_ = 0.0, dsCut_ = 0.0, dsShownCut_ = 0.0, dsEnvC_ = 1.0, dsAtt_ = 1.0, dsRel_ = 1.0;
    int dsCount_ = 0;
    // saturation
    std::array<hem::dsp::Warmth, 2> warm_{};
    std::array<AdaaCubic, 2> cubic_{};
    std::array<hem::dsp::Biquad, 2> tapeLp_{};
    std::array<hem::dsp::Oversampler, 2> ovs_{};
    std::array<hem::dsp::Delay, 2> satDry_{}, byp_{};
    double satG_ = 1.0, satTrim_ = 1.0;
    bool satWasOn_ = false;
    // meters
    hem::dsp::PeakMeter inM_[2], outM_[2];
    hem::dsp::Analyzer an_;
    double satPk_ = 0.0;
};

} // namespace hem::lead
