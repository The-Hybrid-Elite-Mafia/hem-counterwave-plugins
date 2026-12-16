// HEM DrumKey - percussion retuning. Written from scratch for the rack (pitch shifter and pitch tracker from the
// shared voice code).
//   FORMANT FOCUS (the two handles on the screen): the band that holds the drum's tone (shell, body, 808 boom). A
//   Linkwitz-Riley 24 dB / octave 3-band split (the low band phase-matched through the upper crossover) parts it from
//   the rest (the beater, the stick, the air), so the three bands add back flat. While nothing is set (SHIFT 0, TRIM
//   0, MONITOR off) the plugin crossfades to the plain delayed input: bit-exact.
//   When a hit's focus band passes THRESHOLD, the band is pitch-shifted by FORMANT SHIFT (+-1200 cents = +-1 octave),
//   fading in and out over SPEED (15-50 ms); between hits the band passes untouched. DETECTION shows how far over the
//   threshold the hit is. PROCESSED TRIM sets the retuned band's level, FULL OUTPUT the whole output.
//   MONITOR plays the focus band alone (the processed band), so you can hear and place the handles.
//   FOCUS shows the pitch found in the band (and its note). MODE QUALITY: 2048-sample grains (cleaner, 21 ms delay),
//   LOW LATENCY: 512-sample grains (5 ms). The delay is reported to the DAW. MASTER BYPASS = the input (aligned).
//   Meters: input and output peaks, PEAK lamps over 0 dBFS, CLIP RESET clears them.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DrumKeyParams.h"
#include "GrainShifter.h"
#include "RackEngine.h"
#include "Yin.h"
#include "dsp/Analyzer.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <algorithm>
#include <array>

namespace hem::drumkey {

enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInClip, kTOutClip, kTDetect, kTHz, kTGate, kTSpec = 16 };

class DrumKeyEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return lat_[static_cast<std::size_t>(mode())]; }
    int maxLatencySamples() const override { return std::max(lat_[0], lat_[1]); }
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override {
        if (id == 1) resetIn_ = true;
        else if (id == 2) resetOut_ = true;
    }
    double focusHz() const { return hz_; }
    double gate() const { return gate_; }
    double gateAfter(int samples) const; // test helper: the gate's rise for SPEED
    bool inClip() const { return inClip_; }
    bool outClip() const { return outClip_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    bool isActive() const { return std::fabs(P(kShift)) > 1e-9 || std::fabs(P(kTrim)) > 1e-9 || P(kMonitor) > 0.5; }
    int mode() const { return std::lround(P(kMode)) == kLowLatency ? 1 : 0; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, inClip_ = false, outClip_ = false, resetIn_ = false, resetOut_ = false;
    int lastMode_ = -1;
    std::array<int, 2> lat_{1024, 256};
    // [mode][channel]
    std::array<std::array<hem::voice::GrainShifter, 2>, 2> sh_{};
    std::array<std::array<hem::dsp::Delay, 2>, 2> dx_{}, df_{};
    // per channel: 0-1 LP lo, 2-3 HP lo, 4-5 LP hi, 6-7 HP hi (on the upper part), 8-11 the low band's phase match
    std::array<std::array<hem::dsp::Biquad, 12>, 2> bp_{};
    std::array<std::array<hem::dsp::Delay, 2>, 2> dr_{};
    hem::dsp::Smooth active_;
    hem::voice::Yin yin_;
    hem::dsp::Analyzer an_;
    hem::dsp::Smooth cents_, trim_, outG_;
    double env_ = 0.0, envRel_ = 0.999, gate_ = 0.0, gateC_ = 0.001, hz_ = 0.0;
    std::array<double, 2> inPk_{}, outPk_{};
    double detPk_ = 0.0;
};

} // namespace hem::drumkey
