// HEM Tape Saturator - engine: a physical model of a tape machine. The core is a Jiles-Atherton magnetic hysteresis
// model of the tape (solved with RK2 in the field domain at 2x oversampling, calibrated so a -18 dBFS signal keeps its
// level), wrapped in the machine's record pre-emphasis / playback de-emphasis, head bump, gap loss and bias response,
// a tape formula voicing, an HF roll-off control and wow & flutter (modulated delay with Hermite interpolation).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "TapeParams.h"
#include "dsp/Biquad.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::tape {

// Jiles-Atherton hysteresis in normalised units (m = M/Ms, h = H/a)
struct Hysteresis {
    double k = 0.35, c = 0.15, alpha = 0.08;
    double m = 0.0, hPrev = 0.0;
    void reset() { m = 0.0; hPrev = 0.0; }
    double slope(double h, double mm, double delta) const;
    double step(double h);
};

// the tape's magnetisation with AC bias: a properly biased tape follows the anhysteretic curve (smooth, linear at low
// level, saturating at the top); the less bias, the more of the raw hysteresis loop shows (low-level grit, wider
// loop). `hyst` = share of the raw loop (0..1).
double tapeMag(Hysteresis& j, double h, double hyst);
// small-signal gain of the tape at -18 dBFS for a given field scale (h per unit of input)
double tapeGain(double k, double c, double alpha, double hyst, double hScale);

class TapeEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 0.2; }
    int latencySamples() const override { return latency_; }
    int maxLatencySamples() const override { return latency_; }
    void publish(hem::rack::Telemetry& t) override;
private:
    void configure();
    double readHermite(int ch, double d) const;
    double fs_ = 48000.0;
    double drive_ = 50.0, bias_ = 0.0, outDb_ = 0.0, mix_ = 1.0, hfHz_ = 16000.0, wow_ = 0.0;
    int type_ = kGP9, speed_ = kIps15, formula_ = kWarm;
    bool tapeIn_ = true, dirty_ = true;
    // derived
    double hScale_ = 2.0, norm_ = 1.0, outG_ = 1.0, hyst_ = 0.25;
    bool rollOn_ = true, gapOn_ = false;
    std::array<Hysteresis, 2> ja_{};
    std::array<dsp::Oversampler, 2> os_{};
    // per channel filters: pre-emphasis, de-emphasis, bias shelf, head bump, bump dip, LF cut, gap loss, HF roll-off, formula x2
    enum { kPre = 0, kDe, kBiasSh, kBump, kDip, kLfCut, kGap, kRoll, kForm1, kForm2, kNumF };
    std::array<std::array<dsp::Biquad, kNumF>, 2> f_{};
    std::array<double, 2> dcX_{}, dcY_{};
    double dcR_ = 0.9997;
    // wow & flutter + dry alignment
    std::vector<double> wbuf_[2], dbuf_[2];
    int wpos_ = 0, dpos_ = 0, wlen_ = 1, dlen_ = 1, baseD_ = 96, latency_ = 128;
    double phW_ = 0.0, phF_ = 0.0, drift_ = 0.0, driftT_ = 0.0, driftCoef_ = 0.0;
    uint32_t rng_ = 0x2545F491u;
    int driftCount_ = 0;
    // meters / animation
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    double inMs_ = 0, outMs_ = 0, vuCoef_ = 0.0001, envIn_ = 0, envOut_ = 0, envSat_ = 0, envCoef_ = 0.001;
    double reel_ = 0.0;
    int activeLeft_ = 0;
};

} // namespace hem::tape
