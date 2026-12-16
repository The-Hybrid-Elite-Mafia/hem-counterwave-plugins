// HEM VoiceCircuit Vocal Channel - a complete vocal channel in one plugin. Written from scratch for the rack (shared
// voice tools: plugins/voiceshared, EQ design: plugins/eqshared). Signal order:
//   INPUT -> GATE -> PITCH / FORMANT (+ KEY / SCALE correction) -> COMPRESSOR -> DE-ESSER -> EQ (TONE) ->
//   VOICE SHAPER (BODY / PRESENCE / CLARITY) -> SATURATION -> AIR -> DEPTH -> WIDTH -> FX -> OUTPUT -> ACTIVE
//   GATE         opens above THRESHOLD (4 dB hysteresis, 50 ms hold), ATTACK / RELEASE, floor -80 dB. -80 = off.
//   PITCH        +-12 semitones, formants kept where they are (grain shifter + cepstral formant shifter).
//   FORMANT      +-12 semitones of throat size. LINK on = the formants ride along with PITCH (chipmunk / giant).
//   KEY / SCALE  pitch correction: YIN tracks the sung note and the shifter pulls it onto the nearest note of the
//                scale in KEY (15 ms glide; unvoiced parts left alone). RANGE = which voice to listen for (LOW 60-350,
//                MID 80-700, HIGH 150-1100 Hz), REFERENCE = the tuning of A4 (430-450 Hz). SCALE OFF = no correction.
//   MIX          the pitch / formant voice against the untouched one.
//   COMPRESSOR   stereo-linked VCA compressor (CompCore): THRESHOLD, RATIO, GAIN (make-up).
//   DE-ESSER     listens above FREQUENCY; the part above THRESHOLD is pulled down by a dynamic high shelf at
//                0.8 x FREQUENCY, never deeper than RANGE.
//   EQ (TONE)    LOW = low shelf at 120 Hz, HIGH = high shelf at 8 kHz, +-12 dB.
//   VOICE SHAPER BODY = bell at 200 Hz, PRESENCE = bell at 3.5 kHz (+-12 dB), CLARITY = cuts the boxy 450 Hz area
//                (up to -9 dB) and lifts 2.5 kHz (up to +3 dB).
//   SATURATION   2x oversampled biased tanh, DRIVE 0-100 % (+24 dB into the curve, output trimmed so a -12 dBFS peak
//                keeps its level), TONE = darker / brighter harmonics (high shelf at 3 kHz +-6 dB on the driven
//                sound), MIX.
//   AIR          high shelf at FREQ up to +10 dB plus soft harmonics made from the band above FREQ, MIX.
//   DEPTH        early reflections (6 per side, 7-43 ms, darkened): the voice steps back into a room.
//   WIDTH        0 % mono .. 100 % as is .. 200 %; above 100 % a 12 ms copy (above 300 Hz) widens a mono voice.
//   FX           CHORUS (RATE = LFO 0.1-5 Hz, TIME = 7-25 ms), DELAY (TIME = 40-1000 ms, RATE = feedback 0-85 %),
//                REVERB (TIME = decay 0.3-6 s, RATE = pre-delay 0-120 ms; 8-line FDN). MIX: dry stays full to 50 %.
//   ACTIVE off = the channel is muted (like a console's channel ON switch). BYPASS = the dry input.
// Latency 1568 samples (pitch grain 512 + formant frame 1024 + oversampler 32), constant, reported to the host.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EqDesign.h"
#include "FormantShifter.h"
#include "GrainShifter.h"
#include "RackEngine.h"
#include "VcChannelParams.h"
#include "Yin.h"
#include "dsp/Analyzer.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::vcch {

enum : int {
    kTRate = 0, kTInL, kTInR, kTOutL, kTOutR, kTGate, kTGr, kTDs, kTSat, kTHz, kTNote, kTCorr, kTVoiced, kTFxRate, kTFxTime,
    kTPitchNow, kTSpec = 32
};

class VcChannelEngine : public hem::rack::Engine {
public:
    static constexpr int kGrain = 1024;
    static constexpr int kShiftLat = kGrain / 2 + hem::voice::FormantShifter::kN; // 1536
    static constexpr int kOvsLat = 32;
    static constexpr int kLatency = kShiftLat + kOvsLat;
    static constexpr int kTone = 6; // LOW, HIGH, BODY, PRESENCE, CLARITY cut, CLARITY lift
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return kLatency; }
    double tailSeconds() const override { return 8.0; }
    void publish(hem::rack::Telemetry& t) override;
    // tone sections' combined response at f (UI screen + tests)
    static double toneDb(const std::array<double, kNumParams>& v, double f, double fs);
    // what the sections are doing (tests)
    double grDb() const { return comp_.gr; }
    double gateDb() const { return gateDb_; }
    double deEssDb() const { return -dsCut_; }
    double correction() const { return corr_; }
    double detectedHz() const { return hz_; }
    double targetNote() const { return note_; }

private:
    double P(int k) const { return v_[static_cast<std::size_t>(k)]; }
    void configure();
    void control();
    double satTick(int c, double x);
    double reverbTick(double inL, double inR, double& outR);

    double fs_ = 48000.0;
    std::array<double, kNumParams> v_{};
    bool dirty_ = true;
    hem::dsp::Smooth inG_, outG_, active_;
    // gate
    double gateEnv_ = 0.0, gateGain_ = 1.0, gateDb_ = 0.0, gAtt_ = 1.0, gRel_ = 1.0, gFall_ = 0.99;
    int gateHold_ = 0;
    bool gateOpen_ = false;
    // pitch / formant
    std::array<hem::voice::GrainShifter, 2> grain_{};
    std::array<hem::voice::FormantShifter, 2> formant_{};
    std::array<hem::dsp::Delay, 2> shiftDry_{};
    hem::voice::Yin yin_;
    bool shiftRun_ = false;
    int warm_ = 0, ctrl_ = 0;
    double shiftFade_ = 0.0, fadeStep_ = 0.001, ratio_ = 1.0, ratioTarget_ = 1.0, corr_ = 0.0, corrTarget_ = 0.0, hz_ = 0.0, note_ = 0.0;
    double pfMix_ = 1.0;
    // compressor
    hem::dsp::CompCore comp_;
    double compGain_ = 1.0;
    // de-esser
    std::array<hem::dsp::Biquad, 2> dsHp_{};
    std::array<hem::eqs::BandChain<1>, 2> dsShelf_{};
    double dsEnv_ = 0.0, dsCut_ = 0.0, dsShown_ = 0.0, dsEnvC_ = 1.0, dsAtt_ = 1.0, dsRel_ = 1.0;
    int dsCount_ = 0;
    // tone
    std::array<hem::eqs::BandChain<kTone>, 2> tone_{};
    // saturation
    std::array<hem::dsp::Warmth, 2> sat_{};
    std::array<hem::dsp::Oversampler, 2> ovs_{};
    std::array<hem::dsp::Delay, 2> satDry_{};
    std::array<hem::eqs::BandChain<1>, 2> satTone_{};
    double satTrim_ = 1.0, satMix_ = 1.0, satPk_ = 0.0;
    bool satWas_ = false;
    // air
    std::array<hem::dsp::Biquad, 2> airHp_{}, airHp2_{};
    std::array<hem::eqs::BandChain<1>, 2> airShelf_{};
    double airExc_ = 0.0, airMix_ = 1.0;
    // depth (early reflections) + width
    std::array<hem::dsp::Delay, 2> er_{};
    std::array<std::array<int, 6>, 2> erT_{};
    std::array<double, 2> erLp_{};
    double erC_ = 1.0;
    hem::dsp::Delay haas_;
    hem::dsp::Biquad haasHp_;
    // FX
    std::array<hem::dsp::Delay, 2> fxBuf_{};
    std::array<double, 2> fxFb_{}, fxLp_{};
    double lfo_ = 0.0, fxLpC_ = 1.0;
    std::array<hem::dsp::Delay, 8> line_{};
    std::array<int, 8> lineLen_{};
    std::array<double, 8> lineG_{}, lineLp_{};
    hem::dsp::Delay pre_;
    double revDampC_ = 1.0;
    int fxType_ = kReverb;
    bool fxWas_ = false;
    // bypass + meters
    std::array<hem::dsp::Delay, 2> byp_{};
    hem::dsp::PeakMeter inM_[2], outM_[2];
    hem::dsp::Analyzer an_;
};

} // namespace hem::vcch
