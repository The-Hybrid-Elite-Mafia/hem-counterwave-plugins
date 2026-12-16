// HEM Dynamic EQ 6-Band - engine: INPUT -> six dynamic bands (plugins/eqshared/DynEqCore.h) -> OUTPUT, BYPASS.
//   DYN  the bands' gains move with the level in their ranges (THRESHOLD / RATIO / ATTACK / RELEASE, shared by all
//        bands; UPWARD per band = boost while loud instead of cut)
//   EQ   each band's own static GAIN (a normal EQ under the dynamics)
//   BAND SHAPE  BELL: all bells. SHELF: band 1 low shelf, band 6 high shelf, 2-5 bells. NOTCH: narrow surgical bells
//               (Q x 4), for single ringing notes.
// Meters: VU in / out (0 VU = -18 dBFS), each band's live gain, post spectrum.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DynEq6Params.h"
#include "DynEqCore.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Util.h"

namespace hem::dyneq6 {

enum : int { kTRate = 0, kTVuIn, kTVuOut, kTDyn0 = 4, kTLvl0 = 12, kTSpec = 32 };

class DynEq6Engine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 0.1; }
    void publish(hem::rack::Telemetry& t) override;
    const hem::eqs::DynEqCore& core() const { return core_; }

private:
    void shapes();
    double fs_ = 48000.0;
    hem::eqs::DynEqCore core_;
    std::array<double, 6> q_{};
    int mode_ = kBell;
    bool bypass_ = false;
    hem::dsp::Smooth in_, out_;
    std::array<double, 2> vu_{};
    double vuC_ = 0.001;
    hem::dsp::Analyzer an_;
};

} // namespace hem::dyneq6
