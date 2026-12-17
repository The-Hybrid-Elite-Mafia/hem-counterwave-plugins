// HEM VoicePress - vocal dynamics chain: GATE > COMPRESS > LIMIT. Written from scratch for the rack.
//   GATE: threshold -80 (OFF) .. 0 dBFS. Stereo-linked peak key, 4 dB hysteresis (opens at the threshold, closes 4 dB
//     under it), 0.5 ms open, 40 ms hold, 150 ms close, range 60 dB: breaths and room hiss between phrases drop out.
//   COMPRESSION: the fader IS the threshold, 0 (off) .. -30 dBFS, vocal-voiced VCA curve 3:1 with a 6 dB soft knee,
//     5 ms attack, 100 ms release.
//   OUTPUT CEILING: zero-latency peak limiter, -12 .. 0 dBFS (default -1): no sample passes the ceiling; 60 ms release.
//   COMP + CEILING LINK: makeup after the compressor so a full-scale peak lands on the ceiling (the louder you press,
//     the more it is brought up; moving the ceiling moves the whole level).
//   SIGNAL PATH chips switch each stage in / out. Meters: INPUT LEVEL (peak, held, RESET), GATE / COMP / TOTAL GAIN
//   REDUCTION (total = gate + comp + limiter), OUTPUT PEAK L / R (held, RESET). Zero latency; MASTER BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "VoicePressParams.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>

namespace hem::voicepress {

enum : int { kTIn = 0, kTInHold, kTGate, kTComp, kTLim, kTTotal, kTOutL, kTOutR, kTOutHoldL, kTOutHoldR };

class VoicePressEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    double gateGr() const { return -toDb(gateG_); }
    double compGr() const { return comp_.gr; }
    double limGr() const { return -toDb(limG_); }
    bool gateOpen() const { return open_; }

private:
    static double toDb(double g) { return 20.0 * std::log10(std::max(g, 1e-12)); }
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    // gate
    double key_ = 0.0, keyFall_ = 0.99, gateG_ = 1.0, gOpenC_ = 1.0, gCloseC_ = 0.001;
    int hold_ = 0, holdLen_ = 1920;
    bool open_ = true;
    // compressor + limiter
    hem::dsp::CompCore comp_;
    hem::dsp::Smooth makeup_;
    double limG_ = 1.0, limRel_ = 0.001;
    // meters
    double inPk_ = 0.0, inHold_ = 0.0, outPk_[2] = {0, 0}, outHold_[2] = {0, 0}, mFall_ = 0.999;
};

} // namespace hem::voicepress
