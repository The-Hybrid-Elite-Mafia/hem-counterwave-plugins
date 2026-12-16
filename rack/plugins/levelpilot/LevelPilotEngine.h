// HEM LevelPilot - engine: an automatic vocal rider. A voice-weighted RMS detector (looking 20 ms ahead unless LOW
// LATENCY is on) measures the vocal; the ride gain pulls it to the TARGET (raised by the music on the side-chain when
// MUSIC DETECT asks for it), limited to MIN..MAX GAIN, resting at IDLE GAIN below the BLEED GUARD. The ride can be
// written to host automation (WRITE) or played back from it (READ). Gain only: no compression, no colour.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "LevelPilotParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <vector>

namespace hem::levelpilot {

class LevelPilotEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 0.0; }
    int latencySamples() const override { return lowLat_ ? 0 : look_; }
    int maxLatencySamples() const override { return look_; }
    bool outputParam(int& index, double& plain) override;
    void publish(hem::rack::Telemetry& t) override;
    double rideDb() const { return rideDb_; }
private:
    void configure();
    double fs_ = 48000.0;
    double target_ = -21.0, voiceDb_ = 0.0, musicDb_ = 0.0, maxG_ = 6.0, minG_ = -6.0, idleG_ = 0.0, trim_ = 1.0, bleed_ = -48.0, rideParam_ = 0.0;
    int speed_ = kSlow, auto_ = kAutoOff;
    bool lowLat_ = false, bypass_ = false, dirty_ = true;
    // detector
    std::array<dsp::Biquad, 2> hp_{}, voice_{};
    double ms_ = 0.0, msCoef_ = 0.001, gateMs_ = 0.0, gateCoef_ = 0.01, musicMs_ = 0.0, musicCoef_ = 0.0001;
    double levelDb_ = -120.0, musicLvl_ = -120.0, targetEff_ = -21.0;
    bool gateOpen_ = false;
    int gateHold_ = 0;
    int sideHold_ = 0;
    bool sidePresent_ = false, musicInf_ = false;
    // gain
    double rideDb_ = 0.0, smooth_ = 0.001, slew_ = 0.0005, restCoef_ = 0.0001, readCoef_ = 0.01;
    double lastWritten_ = 1e9;
    bool writePending_ = false;
    // look-ahead delay
    std::vector<float> dl_[2];
    int dlen_ = 1, dpos_ = 0, look_ = 960;
    // bypass crossfade, clip lamp, output peak
    double byMix_ = 0.0, byStep_ = 0.001;
    int clipHold_ = 0;
    float outPk_ = 0.0f;
};

} // namespace hem::levelpilot
