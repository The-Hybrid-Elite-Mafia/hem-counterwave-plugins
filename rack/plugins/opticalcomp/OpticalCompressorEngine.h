// HEM Optical Compressor - engine: the shared rack compressor in its optical form: the light cell sees the output
// (feedback), it reacts slower to small reductions (the lamp needs light first) and it lets go in two stages (fast,
// then a slow "memory" tail that only builds up under long compression). MODE CLEAN / SMOOTH / VINTAGE,
// side-chain INT / HPF (100 Hz) / EXT.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "OpticalCompressorParams.h"
#include "RackComp.h"

#include <algorithm>
#include <cmath>

namespace hem::opticalcomp {

class OpticalCompressorEngine : public hem::rackcomp::CompEngineBase {
public:
    OpticalCompressorEngine() { model_ = hem::dsp::CompModel::Opto; }
    void setParam(int i, double v) override {
        using namespace hem::rackcomp;
        const int n = static_cast<int>(std::lround(v));
        switch (i) {
        case kThreshold: thr_ = v; break;
        case kRatio: ratio_ = kRatios[std::clamp(n, 0, 4)]; break;
        case kAttack: attackMs_ = v; break;
        case kRelease: releaseMs_ = v; break;
        case kKnee: knee_ = kKneeDb[std::clamp(n, 0, 2)]; break;
        case kMakeup: makeupDb_ = v; break;
        case kMix: mix_ = v / 100.0; break;
        case kMode: character_ = n == kSmooth ? Character::Smooth : n == kVintage ? Character::Vintage : Character::Clean; break;
        case kSidechain: sc_ = static_cast<Sidechain>(std::clamp(n, 0, 2)); break;
        default: return;
        }
        dirty_ = true;
    }
};

} // namespace hem::opticalcomp
