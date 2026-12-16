// HEM ThroatShift - pitch & formant effects. Written from scratch for the rack (voice tools: plugins/voiceshared).
//   input -> pitch shifter (WSOLA-aligned grains) -> formant shifter (cepstral envelope warp) -> MIX with the dry
//   PITCH         +-12 semitones (FINE on: +-1 semitone for detail work). Formants stay where they are: the formant
//                 shifter undoes what the pitch shift did to the envelope, then applies FORMANT.
//   FORMANT       +-12 semitones of throat size (- deeper / bigger, + smaller), notes unchanged
//   LINK OFFSET   moves pitch and formant together (the classic "chipmunk / giant" shift)
//   FLATTEN       YIN pitch tracking pulls every note to NOTE (NEAREST = the nearest semitone, or one pitch class)
//                 by RANGE % (100 % = dead flat / robotic, lower = a gentle pull). Unvoiced parts are left alone.
//   modulators    M1, M2: LFO (smooth shape) or SEQ (stepped: M1 16 steps, M2 STEPS), RATE in Hz or SYNC to the
//                 host tempo (4 bars .. 1/32), PHASE, WARP (squeezes the first half of the cycle), SMOOTH (glide),
//                 LEVEL, SHAPE = sine / triangle / saw up / saw down / square / random or your DRAWN 32-point shape
//                 AM: envelope follower (ATTACK, RELEASE, LEVEL) of the input (LIVE INPUT) or the side-chain key
//                 PT: pitch tracker of the input or the key: the note relative to middle C (+ OFFSET) over 2 octaves
//   depth knobs   each modulator's amount on PITCH and on FORMANT: 100 % = +-12 semitones
// Latency 1536 samples (grain 512 + formant frame 1024). BYPASS = the dry, latency-aligned.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "FormantShifter.h"
#include "GrainShifter.h"
#include "RackEngine.h"
#include "ThroatShiftParams.h"
#include "Yin.h"
#include "dsp/Util.h"

#include <array>

namespace hem::throat {

enum : int {
    kTPitch = 0, kTFormant, kTHz, kTVoiced, kTFlat, kTM1, kTM2, kTAM, kTPT, kTM1Phase, kTM2Phase, kTInDb, kTOutDb,
    kTAmHist = 32, kTPtHist = 96, kHistN = 64
};

class ThroatShiftEngine : public hem::rack::Engine {
public:
    static constexpr int kGrain = 1024;
    static constexpr int kLatency = kGrain / 2 + hem::voice::FormantShifter::kN;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return kLatency; }
    double tailSeconds() const override { return 0.05; }
    void publish(hem::rack::Telemetry& t) override;
    void setHostTempo(double bpm) override { bpm_ = bpm; }
    // what the control block decided last (tests)
    double pitchNow() const { return pitchNow_; }
    double formantNow() const { return formantNow_; }
    double modValue(int source) const { return mod_[static_cast<std::size_t>(source)]; }

private:
    double P(int k) const { return v_[static_cast<std::size_t>(k)]; }
    double modShape(int m, double phase) const;
    double modRateHz(int m) const;
    void control(int frames);

    double fs_ = 48000.0, bpm_ = 120.0;
    std::array<double, kNumParams> v_{};
    std::array<hem::voice::GrainShifter, 2> grain_{};
    std::array<hem::voice::FormantShifter, 2> formant_{};
    std::array<hem::dsp::Delay, 2> dry_{};
    hem::voice::Yin yinIn_, yinKey_;
    hem::dsp::Smooth mix_;
    std::array<double, 2> phase_{}, smoothOut_{};
    std::array<double, 4> mod_{};
    double amEnv_ = 0.0, ptRaw_ = 0.0, ptOut_ = 0.0, flat_ = 0.0, flatTarget_ = 0.0;
    double pitchNow_ = 0.0, formantNow_ = 0.0, ratio_ = 1.0, ratioTarget_ = 1.0;
    double inPk_ = 0.0, outPk_ = 0.0;
    std::array<float, kHistN> amHist_{}, ptHist_{};
    int histPos_ = 0, histCount_ = 0, ctrlCount_ = 0;
    // per-block inputs for the control step
    double blockAmPeak_ = 0.0;
};

} // namespace hem::throat
