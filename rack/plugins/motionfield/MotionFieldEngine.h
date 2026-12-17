// HEM MotionField - reactive spatial effects: CHORUS > DELAY > REVERB with sends between them and a MORPH SLIDER.
// Written from scratch for the rack.
//   Routing (the plate's SIGNAL ROUTING strip): each enabled effect hears the input through its own INPUT GAIN fader;
//   CHORUS TO DELAY also sends the chorus into the delay, DELAY TO REVERB sends the delay into the reverb. The three
//   effect outputs are summed as the WET signal; WET / DRY blends it with the untouched input, OUTPUT +-12 dB after.
//   CHORUS: TYPE 1 = two voices (12 ms, 0.6 Hz, L / R in opposite phase), TYPE 2 = four voices (16-23 ms, 0.31-0.83 Hz,
//     spread phases) for a thicker ensemble. INTENSITY = sweep depth (0.4 .. 6 ms), WIDTH = how far the voices pan.
//   DELAY: SYNC ON = note value from the host tempo (1/16 .. 1/1, triplets, dotted), SYNC OFF = 1 .. 2000 ms. FEEDBACK up
//     to 95 %, HP / LP inside the loop (every repeat gets darker / thinner), MOD DEPTH (up to +-3 ms) at MOD RATE,
//     MOD OFFSET = L / R LFO phase difference, L/R OFFSET = right time -50 % .. +50 % of the left. PING PONG: the input
//     goes to the left line and the repeats bounce between sides.
//   REVERB: 8-line feedback delay network (Hadamard mix, integer line lengths, per-line RT60 gains). HUGE = long lines
//     (x1.8) + 2 diffusers; PLATE = short dense lines (x0.55) + 4 diffusers. DECAY 0.1-20 s, DAMP = the highs die faster
//     (in-loop low-pass 18 kHz .. 1.5 kHz), PREDELAY 0-2 s, HP / LP on the reverb output, WIDTH (0 = mono).
//   MORPH: ASSIGN picks one parameter; the slider (MANUAL) or the input's level (AUTO: SENSITIVITY, ATTACK, RELEASE)
//     moves it between RANGE MIN and RANGE MAX (in % of that control's travel); DIRECTION INVERT runs it the other way.
//     START A / END B jump the slider, GLOBAL REVERSE flips it (100 - position), RESET PARAM sets range 0-100 % NORMAL.
//   PEAK meter L / R (output). Zero latency; MASTER BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "MotionFieldParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::motionfield {

enum : int { kTPeakL = 0, kTPeakR, kTMorph, kTEnv };

// 8-line FDN reverb with input diffusers
class Fdn8 {
public:
    static constexpr int kN = 8;
    void prepare(double fs);
    void reset();
    void set(int type, double rt60, double damp);
    void tick(double in, double& l, double& r);

private:
    double fs_ = 48000.0;
    std::array<hem::dsp::Delay, kN> line_;
    std::array<int, kN> len_{};
    std::array<double, kN> g_{}, lp_{};
    double lpC_ = 1.0;
    std::array<hem::dsp::Delay, 4> ap_;
    std::array<int, 4> apLen_{};
    int nAp_ = 4;
    int type_ = -1;
};

class MotionFieldEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    bool outputParam(int& index, double& plain) override;
    void setHostTempo(double bpm) override { bpm_ = bpm > 1.0 ? bpm : 120.0; }
    double tailSeconds() const override { return 30.0; }
    // the value parameter k really has right now (the morph may be driving it)
    double effective(int k) const;
    double morphPos() const { return pos_; }
    double delayMsL() const { return dTimeL_.target / fs_ * 1000.0; }
    double delayMsR() const { return dTimeR_.target / fs_ * 1000.0; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    double E(int k) const { return effective(k); }
    void update();          // derive everything from the (effective) parameters
    void queue(int k, double v);
    double fs_ = 48000.0, bpm_ = 120.0;
    std::array<double, kNumParams> p_{};
    std::array<double, kNumParams> mn_{}, mx_{};
    std::array<bool, kNumParams> log_{};
    int counter_ = 0;
    // morph
    double pos_ = 0.0, env_ = 0.0, envA_ = 1.0, envR_ = 1.0, ms_ = 0.0, msC_ = 1.0;
    // chorus
    hem::dsp::Delay chL_, chR_;
    std::array<double, 4> chPh_{};
    hem::dsp::Smooth chDepth_, chWidth_, chIn_, chSend_;
    // delay
    hem::dsp::Delay dlL_, dlR_;
    hem::dsp::Smooth dTimeL_, dTimeR_, dIn_, dFb_, dDepth_, dSend_;
    double dPh_ = 0.0, dRate_ = 0.5;
    std::array<hem::dsp::Biquad, 2> dHp_{}, dLp_{};
    bool dHpOn_ = false, dLpOn_ = false;
    // reverb
    Fdn8 fdn_;
    hem::dsp::Delay pre_;
    hem::dsp::Smooth rIn_, rPre_, rWidth_;
    std::array<hem::dsp::Biquad, 2> rHp_{}, rLp_{};
    bool rHpOn_ = false, rLpOn_ = false;
    // mix
    hem::dsp::Smooth wet_, outG_;
    std::array<hem::dsp::Smooth, 3> fxOn_{};
    double pk_[2] = {0, 0}, pkFall_ = 0.999;
    // parameter writes back to the host (START A / END B / GLOBAL REVERSE / RESET PARAM)
    std::array<std::pair<int, double>, 8> q_{};
    int qn_ = 0, qr_ = 0;
};

} // namespace hem::motionfield
