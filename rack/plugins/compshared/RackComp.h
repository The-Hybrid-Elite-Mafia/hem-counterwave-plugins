// HEM Elite Rack - shared engine for the batch-2 compressors (Compressor, VCA Compressor, Optical Compressor, Tube
// Compressor). Each plugin maps its own plate's controls onto these settings in setParam(); the signal path is:
//   input -> [input trim] -> [tube drive (warmth), optionally 2x oversampled] -> stereo-linked detector (own signal,
//   side-chain high-passed at 100 Hz, or the external key) -> CompCore -> gain x makeup (or AUTO GAIN)
//   -> MIX with the aligned dry -> [character colour] -> [output] -> bypass crossfade
// Meters: IN / OUT peak (+2 s hold), VU in / out (300 ms average, 0 VU = -18 dBFS sine), gain reduction (+ held max),
// opto cell light and tube glow for the plates' lamps. Written from scratch for the rack.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Oversampler.h"
#include "dsp/Util.h"

#include <array>

namespace hem::rackcomp {

// shared telemetry slots
enum : int {
    kTInL = 0, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTGr, kTGrMax, kTKeyExt, kTCell, kTGlow,
    kTVuInL, kTVuInR, kTVuOutL, kTVuOutR, kTAutoGain, kTLatency,
    kTVuIn, kTVuOut,  // louder of L / R (single VU INPUT / VU OUTPUT meters)
    kTMemory          // opto cell's slow memory (photo resistor still dim after a loud passage), 0..1
};

enum class Character { Clean, Punch, Vintage, Smooth };
enum class Sidechain { Own, Hpf, Ext };

class CompEngineBase : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return os_ ? 32 : 0; }
    int maxLatencySamples() const override { return 32; }
    double tailSeconds() const override { return 3.0; }
    void publish(hem::rack::Telemetry& t) override;
    double grDb() const { return core_.gr; }

protected:
    // ---- settings the plugins set (then mark dirty_)
    dsp::CompModel model_ = dsp::CompModel::Vca;
    Character character_ = Character::Clean;
    Sidechain sc_ = Sidechain::Own;
    double thr_ = 0.0, ratio_ = 4.0, knee_ = 0.0, attackMs_ = 10.0, releaseMs_ = 100.0;
    double makeupDb_ = 0.0, mix_ = 1.0, inDb_ = 0.0, outDb_ = 0.0;
    double drive_ = 0.0;      // 0..1 tube drive before the detector (warmth)
    double color_ = 0.0;      // 0..1 extra colour after the mix (VINTAGE)
    bool autoGain_ = false, os_ = false, bypass_ = false, active_ = true;
    bool dirty_ = true;

private:
    void configure();
    double fs_ = 48000.0;
    dsp::CompCore core_;
    std::array<dsp::Biquad, 2> hp_{};
    std::array<dsp::Warmth, 2> pre_{}, post_{};
    std::array<dsp::Oversampler, 2> ovs_{};
    std::array<dsp::Delay, 2> dry_{};
    double makeup_ = 1.0, mixG_ = 1.0, inG_ = 1.0, outG_ = 1.0, autoDb_ = 0.0;
    double byMix_ = 0.0, byStep_ = 0.001;
    int extHold_ = 0;
    bool keyExt_ = false;
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    std::array<double, 4> vu_{};
    double vuC_ = 0.001, grMax_ = 0.0, glow_ = 0.0, glowC_ = 0.001;
    float grBlockMax_ = 0.0f;
};

} // namespace hem::rackcomp
