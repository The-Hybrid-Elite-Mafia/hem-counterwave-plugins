// HEM Dynamic EQ 8 - engine: INPUT -> eight dynamic bands (plugins/eqshared/DynEqCore.h) -> OUTPUT, BYPASS.
//   every band has its own FREQ / GAIN / Q / THRESH / RATIO; ATTACK / RELEASE / KNEE / DETECT are shared.
//   MODE      DOWNWARD: a band cuts while its range is over THRESH. UPWARD: it lifts instead (at most 6 dB).
//   DETECT    PEAK, RMS, or EXT KEY: the bands listen to the side-chain input (e.g. the vocal ducks the guitar's
//             vocal range only while the singer sings). No key connected = no dynamic action.
//   ACTIVE    off = the static EQ (GAIN knobs) only, no dynamics.
// Meters: input / output peak (L / R, held), each band's live gain, post spectrum.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DynEq8Params.h"
#include "DynEqCore.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Util.h"

namespace hem::dyneq8 {

enum : int { kTRate = 0, kTInL, kTInR, kTOutL, kTOutR, kTInHold, kTOutHold, kTKey, kTDyn0 = 8, kTSpec = 32 };

class DynEq8Engine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 0.1; }
    void publish(hem::rack::Telemetry& t) override;
    const hem::eqs::DynEqCore& core() const { return core_; }

private:
    double fs_ = 48000.0;
    hem::eqs::DynEqCore core_;
    bool bypass_ = false;
    hem::dsp::Smooth in_, out_;
    std::array<hem::dsp::PeakMeter, 2> inM_{}, outM_{};
    double key_ = 0.0;
    hem::dsp::Analyzer an_;
};

} // namespace hem::dyneq8
