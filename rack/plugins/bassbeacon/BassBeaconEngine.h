// HEM BassBeacon - harmonic bass reinforcement ("psychoacoustic bass"). Written from scratch for the rack.
//   The bass under FREQUENCY (Linkwitz-Riley 24 dB low-pass) drives a level-linear harmonic generator: a full-wave
//   rectifier (even harmonics) plus an envelope-normalised square law (odd harmonics), so the harmonics follow the bass
//   1:1 in level with no compression. They are band-passed to FREQUENCY .. 5 x FREQUENCY (the octaves a small speaker
//   or phone can play, so the ear "hears" the missing fundamental) and added at INTENSITY.
//   INTENSITY   level of the added harmonics: 0 dB = as loud as the dry bass itself; the bottom of the fader = OFF
//   DRY BASS    IN = the full signal plus harmonics; OUT = the bass under FREQUENCY removed (Linkwitz-Riley high-pass),
//               only the harmonics stand in for it
//   OUTPUT GAIN 0 dB .. -INF (bottom = silence)
//   Meters: DRY BASS (peak of the bass band), ADDED HARMONICS (peak of what is added), OUTPUT PEAK HOLD (highest
//   output peak since the last CLIP RESET). Zero latency. MASTER BYPASS = the input.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "BassBeaconParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::bassbeacon {

enum : int { kTDry = 0, kTHarm, kTHold, kTClip };

// harmonic level at INTENSITY 0 dB: measured so a sine inside the bass band gets added harmonics with the same RMS
inline constexpr double kHarmCal = 3.49; // measured: a 50 Hz sine under 80 Hz (test bassbeacon_harmonics)

class BassBeaconEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override { if (id == 1) resetHold_ = true; } // CLIP RESET
    double holdDb() const { return hem::dsp::linToDb(hold_); }
    bool clipped() const { return clip_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, resetHold_ = false, clip_ = false;
    hem::dsp::Smooth harmG_, outG_;
    // per channel: LR4 low-pass (bass band), LR4 high-pass (DRY BASS OUT), harmonic band-pass (2 HP + 2 LP)
    std::array<std::array<hem::dsp::Biquad, 2>, 2> lp_{}, hp_{}, hHp_{}, hLp_{};
    std::array<double, 2> env_{};
    double envRel_ = 0.999;
    double dryPk_ = 0.0, harmPk_ = 0.0, hold_ = 0.0;
};

} // namespace hem::bassbeacon
