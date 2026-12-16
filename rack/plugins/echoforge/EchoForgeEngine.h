// HEM EchoForge - modulated character delay. Written from scratch for the rack.
//   Two delay lines (LEFT / RIGHT, up to 5 s + modulation). Time = the note value at the tempo (SYNC MODE HOST = the
//   DAW's tempo, BPM = the BPM box / TAP) or the ms knob (MS). (Faceplate: turning a ms knob while synced switches SYNC MODE to MS.)
//   DUAL LINK (faceplate) moves the other side with the one you turn (same ratio / same number of note steps).
//   Each echo passes the FILTER (HIGH PASS / LOW PASS 12 dB, LINK keeps their ratio, OFF bypasses), the CHARACTER
//   (1 tape: soft saturation + wow, 2 analog bucket-brigade: dark + warm, 3 12-bit digital, 4 dirty: hard drive, mid
//   band) and LOFI (11 kHz sample-and-hold, 8-bit) before it is heard and fed back, so repeats darken / grit up.
//   FEEDBACK 0-200 %: over 100 % the echoes grow until a soft limiter in the loop holds them (self-oscillation).
//   PING PONG: the input (summed to mono) enters one side (DIRECTION L -> R or R -> L) and the echoes alternate.
//   POLARITY L / R flips that side's echoes. MODULATION DEPTH / RATE: delay-time modulation (chorus / wow at slow rates,
//   FM growl at audio rates). WET / DRY: 0 = dry, 100 = echoes only. OUTPUT +-18 dB.
//   MIDI LEARN: press LEARN, move a control, then move a knob on your MIDI controller: that CC now drives the control
//   (8 assignments, saved with the project). The lamp lights while learning.
//   Meters: stereo output peak with hold, PEAK RESET. Zero latency. MASTER BYPASS = the input.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EchoForgeParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::echoforge {

enum : int { kTOutL = 0, kTOutR, kTHoldL, kTHoldR, kTLearn, kTTimeL, kTTimeR, kTTempo, kTMaps };

class EchoForgeEngine : public hem::rack::Engine {
public:
    EchoForgeEngine();
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override { if (id == 1) peakReset_ = true; }
    bool outputParam(int& index, double& plain) override;
    void setHostTempo(double bpm) override { hostBpm_ = bpm; }
    void midiCC(int cc, double value) override;
    double timeMs(int side) const; // the delay time in use (ms)
    double param(int i) const { return P(i); }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void apply(int i, double v, bool fromUser);
    void queue(int i, double v);
    void configure();
    double shape(int side, double x);
    std::vector<hem::rack::Param> table_;
    double fs_ = 48000.0;
    bool prepared_ = false, dirty_ = true, peakReset_ = false;
    std::array<double, kNumParams> p_{};
    double hostBpm_ = 120.0;
    // outputs waiting for the host (learned CC moves, the learn map)
    std::array<std::pair<int, double>, 32> outQ_{};
    int outN_ = 0;
    int learnTarget_ = -1, learnNext_ = 0;
    std::array<hem::dsp::Delay, 2> line_{};
    std::array<hem::dsp::Smooth, 2> time_{};
    hem::dsp::Smooth fb_, mix_, outG_;
    std::array<std::array<hem::dsp::Biquad, 2>, 2> filt_{}, charF_{};
    std::array<double, 2> crush_{};
    double crushPh_ = 0.0, modPh_ = 0.0, wowPh_ = 0.0;
    std::array<double, 2> pk_{}, pkHold_{};
};

} // namespace hem::echoforge
