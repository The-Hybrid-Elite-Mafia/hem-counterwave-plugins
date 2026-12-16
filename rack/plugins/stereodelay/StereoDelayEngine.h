// HEM Stereo Delay - engine. Written from scratch for the rack.
//   Two delay lines (L / R), times in note values from the host tempo (SYNC) or the plate's own BPM, smoothed so a
//   time change glides like tape instead of clicking; 4-point (Hermite) fractional reads.
//   In the feedback loop of each line: HPF / LPF (open at their ends), DAMPING (a one-pole low-pass that darkens each
//   repeat more), DIFFUSION (4 allpasses that smear each repeat into a soft cloud) and a soft limiter (FEEDBACK 100 %
//   holds the echo without running away).
//   ROUTING: STEREO = each side repeats on itself, PING PONG = the repeats cross sides.
//   DELAY MODE: NORMAL = stereo in; PING PONG = mono into the left line, always crossing (the classic bounce);
//   DUAL = both lines fed the mono sum (two independent echoes); WIDE = NORMAL + the right line 12 ms later and its
//   modulation inverted.
//   MOD DEPTH / RATE: L and R LFOs 90 degrees apart, up to +-3 ms (chorus-like wobble on the repeats).
//   WIDTH: mid / side width of the echoes (0 = mono, 100 % = as is, 200 % = extra wide). MIX: dry stays full up to
//   50 %, the echoes reach full level at 50 %; 0 = dry only (zero latency).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "StereoDelayParams.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::stereodelay {

enum : int { kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTMsL, kTMsR, kTBpm, kTHostBpm, kTEchoL, kTEchoR };

class StereoDelayEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void setHostTempo(double bpm) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 30.0; }
    void publish(hem::rack::Telemetry& t) override;

    double bpm() const;                       // the tempo the times follow now
    double delaySeconds(int side) const;      // target echo time of a side, s

private:
    struct Allpass {
        std::vector<float> buf;
        int pos = 0, len = 1;
        inline double tick(double x, double g) {
            const double d = buf[static_cast<std::size_t>(pos)];
            const double v = x + g * d;
            buf[static_cast<std::size_t>(pos)] = static_cast<float>(v);
            if (++pos >= len) pos = 0;
            return d - g * v;
        }
    };
    void configure();
    inline double read(int c, double d) const;

    double fs_ = 48000.0;
    // settings
    int div_[2] = {7, 7}, routing_ = kStereo, mode_ = kNormal;
    double fb_[2] = {0, 0}, bpm_ = 120.0, hostBpm_ = 0.0, hpf_ = kHpfOff, lpf_ = kLpfOff, mix_ = 0.0, width_ = 1.0;
    double depth_ = 0.0, rate_ = 0.5, diff_ = 0.0, damp_ = 0.0;
    bool sync_ = true, dirty_ = true;
    // derived
    double target_[2] = {0, 0}, dryG_ = 1.0, wetG_ = 0.0, dampC_ = 1.0, apG_ = 0.0, lfoInc_ = 0.0, modAmp_ = 0.0;
    bool hpOn_ = false, lpOn_ = false;
    // state
    std::array<std::vector<float>, 2> line_{};
    int wpos_ = 0, len_ = 1;
    double cur_[2] = {0, 0}, smC_ = 0.001, lfo_ = 0.0;
    std::array<dsp::Biquad, 2> hp_{}, lp_{};
    std::array<double, 2> dampZ_{};
    std::array<std::array<Allpass, 4>, 2> ap_{};
    std::array<double, 2> echo_{};
    double echoC_ = 0.001;
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
};

} // namespace hem::stereodelay
