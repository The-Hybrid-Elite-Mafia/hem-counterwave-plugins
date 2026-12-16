// HEM V.P.R.A - Vocal Presence & Resonance Architect. Signal order:
//   LOW CUT (18 dB/oct high-pass, 20 Hz = off) -> MAIN VOCAL TONE: BODY bell, MUD CONTROL cut (0..-10 dB),
//   PRESENCE bell, BRIGHTNESS + AIR high shelves (frequencies from EQ FOCUS: VOCAL, MUSIC or CUSTOM = dragged on
//   the curve screen) -> RESONANCE CONTROL (a cut at FREQ / Q: NARROW = Q x2, BROAD = Q / 2, both fixed;
//   DYNAMIC = cuts only while that band pokes out of the voice) -> DE-RESONATE (24 detectors in 1/12 octaves
//   around FREQ find the most prominent ringing tone and put a moving notch on it: INTELLIGENT = 6 dB prominence,
//   up to 9 dB of cut, AGGRESSIVE = 3 dB, up to 18 dB, faster) -> SATURATION (CLEAN / WARM / RICH, 2x oversampled,
//   level held at a -12 dBFS peak, MIX) -> STEREO IMAGE (MONO / NATURAL / WIDE = + a 10 ms side echo; WIDTH,
//   CENTER keeps 200 Hz-5 kHz centred) -> OUTPUT.
//   PROCESSING MODE: NATURAL / MODERN / AGGRESSIVE scale the tone moves (x1 / x1.25 / x1.5) and make the dynamic
//   sections faster (release 200 / 100 / 50 ms).
// Latency 32 samples (the saturation's oversampler; constant). BYPASS = the input, latency-aligned.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EqDesign.h"
#include "RackEngine.h"
#include "StereoTools.h"
#include "VpraParams.h"
#include "dsp/Analyzer.h"
#include "dsp/CompCore.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>

namespace hem::vpra {

inline constexpr int kDetN = 24; // de-resonate detectors
enum : int {
    kTRate = 0, kTInL, kTInR, kTOutL, kTOutR, kTOutLevel, kTResCut, kTDeresF, kTDeresCut, kTPresence, kTBodyDb, kTPresDb, kTAirDb,
    kTDet0 = 16,                  // kDetN prominence values (dB)
    kTPresHist = 48, kHistN = 64, // presence-over-body history
    kTSpec = 128                  // Analyzer::kPoints spectrum (LIVE / AVG / PEAK as chosen)
};

class VpraEngine : public hem::rack::Engine {
public:
    static constexpr int kLatency = 32;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return kLatency; }
    double tailSeconds() const override { return 0.3; }
    void publish(hem::rack::Telemetry& t) override;
    double resCutDb() const { return resCut_; }
    double deresCutDb() const { return deresCut_; }
    double deresHz() const { return deresF_; }
    // the static tone curve (dB at f) the EQ section applies now (shared with the screen)
    static double toneDb(const std::array<double, kNumParams>& v, double f, double fs);

private:
    double P(int k) const { return v_[static_cast<std::size_t>(k)]; }
    void configure();
    void control();
    double fs_ = 48000.0;
    std::array<double, kNumParams> v_{};
    bool dirty_ = true;
    std::array<hem::eqs::BandChain<8>, 2> eq_{};
    // RESONANCE CONTROL (dynamic) detector + DE-RESONATE detector bank (mono sum of the EQ output)
    hem::dsp::Biquad resDet_;
    std::array<hem::dsp::Biquad, kDetN> det_{};
    std::array<double, kDetN> detEnv_{}, detHz_{}, prom_{};
    double resEnv_ = 0.0, broadEnv_ = 0.0, envK_ = 0.001;
    double resCut_ = 0.0, resTarget_ = 0.0, deresCut_ = 0.0, deresF_ = 2000.0;
    double atk_ = 0.1, rel_ = 0.01;
    int ctrl_ = 0;
    // presence meter
    hem::dsp::Biquad bodyBp_, presBp_, airHp_;
    double bodyEnv_ = 0.0, presEnv_ = 0.0, airEnv_ = 0.0;
    std::array<float, kHistN> presHist_{};
    int histPos_ = 0, histCount_ = 0;
    // saturation
    std::array<hem::dsp::Oversampler, 2> ovs_{};
    std::array<hem::dsp::Warmth, 2> warm_{};
    std::array<hem::dsp::Delay, 2> satDry_{}, byp_{};
    double satTrim_ = 1.0;
    hem::dsp::Smooth satMix_, width_, center_, wideAmt_, outG_;
    bool satWasOn_ = false;
    // stereo image
    hem::dsp::Biquad centerBp_;
    hem::dsp::Delay wideLine_;
    int wideTap_ = 480;
    // meters
    std::array<hem::dsp::PeakMeter, 4> pk_{};
    hem::dsp::Analyzer an_;
    std::array<float, hem::dsp::Analyzer::kPoints> peakSpec_{};
};

} // namespace hem::vpra
