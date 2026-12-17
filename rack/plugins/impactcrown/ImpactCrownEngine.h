// HEM ImpactCrown - enhancement + loudness. Written from scratch for the rack.
//   INPUT GAIN, then the ENHANCEMENT section (each band has its ENABLE):
//     LOW: a resonant bell (+9 dB at 100) tuned to the NOTE (D1 .. D#2) so the low end sits on the song's key.
//     BODY: +6 dB low-mid warmth at 220 Hz. FOCUS: +6 dB mid presence at 1.6 kHz. HIGH: +8 dB air shelf at 8 kHz.
//     ENHANCE: a harmonic exciter: the highs above 3 kHz are driven into soft saturation and the new harmonics are
//       added back (plus a little of the band), only while the level is above the SENSITIVITY point.
//     DYNAMIC PUNCH: the start of each hit above the SENSITIVITY point gets up to +8 dB.
//     STEREO IMAGE: widens the sides (0 = untouched, 100 = sides x2); mono stays mono.
//   FINAL STAGE: DRIVE GAIN (0..24 dB) into CLIP (soft clip, 1 dB knee under the ceiling) or LIMIT (zero-latency peak
//   limiter) at OUTPUT PEAK (-20..+6 dBFS, default -1.0), then OUTPUT ATTENUATION (0..-24 dB).
//   Meters: input level vs the SENSITIVITY point, GAIN REDUCTION / CLIPPING, output peak hold (RESET). Zero latency.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ImpactCrownParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::impactcrown {

enum : int { kTDet = 0, kTOver, kTGr, kTPeak, kTOutLvl };

class ImpactCrownEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    bool on(int k) const { return P(k) > 0.5; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    bool lowOn_ = false, bodyOn_ = false, focusOn_ = false, highOn_ = false, enhOn_ = false;
    std::array<hem::dsp::Biquad, 2> low_{}, body_{}, focus_{}, high_{}, enhHp_{}, enhHp2_{}, enhOut_{};
    hem::dsp::Smooth in_, drive_, att_, image_;
    double enhAmt_ = 0.0, punchAmt_ = 0.0, thr_ = -24.0, ceil_ = 0.891;
    // detectors
    double env_ = 0.0, pFast_ = 0.0, pSlow_ = 0.0, open_ = 0.0;
    double cEnvRel_ = 0.0, cAtk_ = 1.0, cFastRel_ = 0.0, cSlowAtk_ = 0.0, cOpen_ = 0.0, cG_ = 1.0, cLimRel_ = 0.0;
    double punchG_ = 0.0, limG_ = 1.0;
    double gr_ = 0.0, grFall_ = 0.999, peak_ = 0.0, outLvl_ = 0.0;
    bool over_ = false;
};

} // namespace hem::impactcrown
