// HEM Tube Preamp - engine. Written from scratch for the rack.
//   GAIN -> HPF -> tube stage (4x oversampled) -> tone stack (BASS shelf / MID bell / TREBLE shelf, each with its own
//   FREQ) -> PRESENCE -> LPF -> OUTPUT
//   tube stage: y = (T(G x + b) - T(b)) x norm, norm level-matched at -18 dBFS RMS: a signal at the studio's nominal
//   level keeps its loudness at every DRIVE, so DRIVE adds harmonics and squash (quiet parts come up, loud parts are
//   held back), while GAIN and OUTPUT set the level.
//     TUBE STAGE  12AX7  tanh, single-ended bias 0.25 (2nd + 3rd harmonics)
//                 12AU7  algebraic u / sqrt(1 + u^2), bias 0.15: rounder, more headroom
//                 6L6    push-pull power tube: no bias (odd harmonics only) and a softer, wider curve
//     DRIVE 0-10  G = 1.5 x 10^(3 DRIVE / 20) (0..30 dB into the curve)
//     CHARACTER   CLEAN as above; WARM bias +0.15 and a gentle 10 kHz output roll-off; VINTAGE bias +0.3, an output
//                 transformer (+1.5 dB bump at 80 Hz, 7 kHz roll-off) and a slight grid-current squash
//   DRIVE 0 with CLEAN = the stage is a straight wire (still 48 samples of latency, so nothing jumps when it engages)
// Meters: IN / OUT peak + hold, VU DRIVE (the level hitting the tube, 0 VU = -18 dBFS), the two tube glows.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "TubePreampParams.h"
#include "dsp/Biquad.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>

namespace hem::tubepre {

enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTVuDrive, kTGlow1, kTGlow2 };

class TubePreampEngine : public hem::rack::Engine {
public:
    static constexpr int kLatency = 48;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return kLatency; }
    double tailSeconds() const override { return 0.05; }
    void publish(hem::rack::Telemetry& t) override;
    // the stage's transfer for a sample (tests / the faceplate)
    double stage(double x) const;

private:
    void configure();
    double curve(double u) const;
    double fs_ = 48000.0;
    double gainDb_ = 0, bass_ = 0, bassF_ = 100, mid_ = 0, midF_ = 1000, treble_ = 0, trebleF_ = 8000, outDb_ = 0, drive_ = 0, presence_ = 0;
    double hpf_ = kHpfOff, lpf_ = kLpfOff;
    int tube_ = k12AX7, char_ = kClean;
    bool dirty_ = true, active_ = false;
    double G_ = 1, b_ = 0, fb_ = 0, norm_ = 1, squash_ = 0;
    double inG_ = 1, outG_ = 1;
    std::array<hem::dsp::Oversampler, 2> ovs_{};
    std::array<hem::dsp::Delay, 2> lin_{};
    // filters: 0 HPF, 1 bass, 2 mid, 3 treble, 4 presence, 5 LPF, 6 character roll-off, 7 transformer bump
    std::array<std::array<hem::dsp::Biquad, 8>, 2> f_{};
    std::array<bool, 8> on_{};
    std::array<double, 2> dcX_{}, dcY_{};
    double dcR_ = 0.9997;
    std::array<hem::dsp::PeakMeter, 2> inM_{}, outM_{};
    double vu_ = 0, vuC_ = 0.001;
    std::array<double, 2> glow_{};
    double gC_ = 0.01;
};

} // namespace hem::tubepre
