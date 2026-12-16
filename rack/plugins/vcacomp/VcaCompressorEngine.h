// HEM VCA Compressor - engine: the shared rack compressor in its VCA form (feed-forward, peak detector with a 10 ms
// hold, clean gain cell); MODE CLEAN / PUNCH / VINTAGE, side-chain INT / HPF (100 Hz) / EXT.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackComp.h"
#include "VcaCompressorParams.h"

#include <algorithm>
#include <cmath>

namespace hem::vcacomp {

class VcaCompressorEngine : public hem::rackcomp::CompEngineBase {
public:
    VcaCompressorEngine() { model_ = hem::dsp::CompModel::Vca; }
    void setParam(int i, double v) override {
        using namespace hem::rackcomp;
        const int n = static_cast<int>(std::lround(v));
        switch (i) {
        case kThreshold: thr_ = v; break;
        case kRatio: ratio_ = kRatios[std::clamp(n, 0, 6)]; break;
        case kAttack: attackMs_ = v; break;
        case kRelease: releaseMs_ = v; break;
        case kKnee: knee_ = v; break;
        case kMakeup: makeupDb_ = v; break;
        case kMix: mix_ = v / 100.0; break;
        case kMode: character_ = static_cast<Character>(std::clamp(n, 0, 2)); break;
        case kSidechain: sc_ = static_cast<Sidechain>(std::clamp(n, 0, 2)); break;
        default: return;
        }
        dirty_ = true;
    }
};

} // namespace hem::vcacomp
