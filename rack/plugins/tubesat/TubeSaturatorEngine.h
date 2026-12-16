// HEM Analog Tube Saturator - engine. Written from scratch for the rack.
//   INPUT -> HPF (off at 20 Hz) -> tube stage, 4x oversampled:
//        y = (f(G x + b) - f(b)) / (t'(b) sqrt(Gd))
//        Gd = DRIVE (0..+36 dB), G = Gd x MODE gain (OD 1, DIST 4, FUZZ 16); b = SATURATION x the tube's bias
//        (asymmetry = even harmonics). t = the TUBE TYPE's curve (12AX7 tanh, 12AU7 softer algebraic, ECC83 asymmetric
//        tanh), f = t followed by the MODE's clip (DIST a harder 4th-order clip, FUZZ a rectifier-style asymmetric
//        hard clip). In OD quiet signals get sqrt(Gd) (DRIVE 10 = +18 dB); fully driven signals top out at the same
//        level in every mode.
//   -> DC blocker -> LPF (off at 20 kHz) -> TONE tilt (+-12 dB around 800 Hz) -> MIX with the aligned dry
//   -> OUTPUT -> BYPASS / POWER crossfade. POWER off also idles the DSP.
// Meters: IN / OUT peak, VU L / R (output, 0 VU = -18 dBFS), three tube glows, the output waveform scope.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "TubeSaturatorParams.h"
#include "dsp/Biquad.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>

namespace hem::tubesat {

enum : int {
    kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTVuL, kTVuR, kTGlow1, kTGlow2, kTGlow3, kTDriveDb,
    kTScope = 64, kScopeN = 256
};

class TubeSaturatorEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return 48; }
    double tailSeconds() const override { return 0.05; }
    void publish(hem::rack::Telemetry& t) override;

    // the tube stage alone (one sample at the high rate), for tests
    double shape(double x) const;
    double smallSignalGain() const { return ssG_; }

private:
    void configure();
    double curve(double u) const;
    double tubeCurve(double u) const;

    double fs_ = 48000.0;
    // settings
    double inDb_ = 0.0, drive_ = 0.0, sat_ = 0.0, toneDb_ = 0.0, mix_ = 1.0, outDb_ = 0.0, hpf_ = kHpfOff, lpf_ = kLpfOff;
    bool power_ = true, bypass_ = false;
    int type_ = k12AX7, mode_ = kOd;
    bool dirty_ = true;
    // derived
    bool active_ = false, hpOn_ = false, lpOn_ = false, toneOn_ = false;
    double G_ = 1.0, b_ = 0.0, fb_ = 0.0, norm_ = 1.0, ssG_ = 1.0, inG_ = 1.0, outG_ = 1.0;
    // state
    std::array<dsp::Oversampler, 2> ovs_{};
    std::array<dsp::Delay, 2> dry_{}, lin_{};
    std::array<dsp::Biquad, 2> hp_{}, lp_{}, lo_{}, hi_{};
    std::array<double, 2> dcX_{}, dcY_{};
    double dcR_ = 0.9996;
    double byMix_ = 0.0, byStep_ = 0.001;
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    std::array<double, 2> vu_{};
    double vuC_ = 0.001, gC_ = 0.001;
    std::array<double, 3> glow_{};
    std::array<float, 1024> ring_{};
    int ringPos_ = 0;
};

} // namespace hem::tubesat
