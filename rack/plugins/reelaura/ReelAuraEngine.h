// HEM ReelAura - tape colour & character engine + tape delay engine. Written for the rack; the magnetic core is the
// rack's own Tape Saturator model (Jiles-Atherton hysteresis with AC bias, hem::tape), reused here.
// TAPE (per channel): INPUT faders -> TRACK SELECT (A = left track on both sides, B = right, A+B = stereo) -> record
//   pre-emphasis -> hysteresis at 2x oversampling (calibrated: a -18 dBFS tone keeps its level) -> DC block ->
//   playback de-emphasis -> BIAS high loss -> head bump + dip -> gap loss -> TAPE CHARACTER voicing -> wow & flutter
//   (a 4.5 ms tape path read with Hermite interpolation) -> tape NOISE -> OUTPUT faders.
//   TAPE CHARACTER: A = modern high-output stock (clean, +4 dB headroom, flat), B = classic stock (warm: +1 dB at
//   150 Hz, -1 dB at 10 kHz), C = vintage consumer stock (5 dB less headroom, wide loop, +2 dB lows, -2.5 dB at 7 kHz).
//   SPEED 7.5..15 IPS (continuous): head bump 32 -> 52 Hz, gap loss 12 kHz -> open, pre-emphasis 8 dB @ 2.5k -> 5 dB @ 4k.
//   BIAS NOM / +3 / +5: over-bias = cleaner (less raw loop, more headroom) and duller (-0.6 dB per step at 8 kHz).
//   SATURATION 0..100: how hard the tape is hit (field -18 .. +18 dB around the calibrated point).
//   WOW (0.4 % pitch at 100, with a slow random drift) and FLUTTER (0.15 %) DEPTH / RATE. NOISE ON + LEVEL: tape hiss
//   (-96 .. -56 dBFS, rising with frequency).
//   VUs: TRACK A (L) and TRACK B (R), VU SOURCE INPUT / OUTPUT, 0 VU = -18 dBFS + CALIBRATION. CLIP lamp + RESET.
// DELAY (after the OUTPUT faders): SLAP = one echo per side, FEEDBACK = repeating echoes (50 % per pass, each pass
//   through a soft tape saturation and the HP / LP filters), PING PONG = the repeats bounce between sides.
//   LEFT / RIGHT TIME 1-2000 ms; SYNC snaps a side to the nearest note value at the host tempo; LINK = the right side
//   follows the left. LEFT / RIGHT LEVEL -INF..+12 dB. ROUTING INSERT = tape + echoes, SEND - RETURN = echoes only.
// Latency: 2x oversampler + tape path (reported); MASTER BYPASS = the dry input delayed by the same amount (exact).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "ReelAuraParams.h"
#include "TapeEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>
#include <vector>

namespace hem::reelaura {

enum : int { kTVuA = 0, kTVuB, kTClip, kTReel, kTSyncL, kTSyncR, kTTimeL, kTTimeR };
enum Filt : int { kPre = 0, kDe, kBiasSh, kBump, kDip, kGap, kV1, kV2, kNumFilt };

class ReelAuraEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    int latencySamples() const override { return lat_; }
    double tailSeconds() const override { return 12.0; }
    void setHostTempo(double bpm) override { bpm_ = bpm > 1.0 ? bpm : 120.0; dirty_ = true; }
    double timeMs(int side) const { return side == 0 ? tMsL_ : tMsR_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    void configure();
    double fs_ = 48000.0, bpm_ = 120.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    // tape
    std::array<hem::tape::Hysteresis, 2> ja_{};
    std::array<hem::dsp::Oversampler, 2> os_{};
    std::array<std::array<hem::dsp::Biquad, kNumFilt>, 2> f_{};
    bool gapOn_ = true;
    double hScale_ = 0.25, hyst_ = 0.25, norm_ = 1.0;
    double dcX_[2] = {0, 0}, dcY_[2] = {0, 0}, dcR_ = 0.9997;
    std::array<hem::dsp::Smooth, 2> inG_{}, outG_{};
    // tape path (wow & flutter)
    std::array<std::vector<double>, 2> wbuf_;
    int wlen_ = 0, wpos_ = 0, baseD_ = 0;
    double phW_ = 0, phF_ = 0, drift_ = 0, driftT_ = 0, driftC_ = 0.0;
    int driftCount_ = 0;
    double wowA_ = 0, flutA_ = 0;
    // noise
    std::array<hem::dsp::Biquad, 2> hissHp_{};
    double hiss_ = 0.0;
    uint32_t rng_ = 9137u;
    // dry path for the bypass
    hem::dsp::Delay dryL_, dryR_;
    int lat_ = 0;
    // delay
    hem::dsp::Delay dlL_, dlR_;
    hem::dsp::Smooth dTL_, dTR_, lvL_, lvR_;
    std::array<hem::dsp::Biquad, 2> dHp_{}, dLp_{};
    bool dHpOn_ = false, dLpOn_ = false;
    double tMsL_ = 120, tMsR_ = 350;
    int syncIdxL_ = -1, syncIdxR_ = -1;
    // meters
    double vuIn_[2] = {0, 0}, vuOut_[2] = {0, 0}, vuC_ = 0.001, reel_ = 0.0;
    bool clip_ = false;
};

} // namespace hem::reelaura
