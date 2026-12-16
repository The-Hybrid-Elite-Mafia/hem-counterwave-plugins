// HEM Compressor - engine: the shared rack compressor in its all-round VCA form (CLEAN feed-forward, PUNCH lets the
// hit through first, VINTAGE = feedback detector, softer knee and warm colour), side-chain OFF / HPF (100 Hz) / EXT.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "CompressorParams.h"
#include "RackComp.h"

#include <algorithm>
#include <cmath>

namespace hem::compressor {

class CompressorEngine : public hem::rackcomp::CompEngineBase {
public:
    void setParam(int i, double v) override {
        using namespace hem::rackcomp;
        switch (i) {
        case kThreshold: thr_ = v; break;
        case kRatio: ratio_ = kRatios[std::clamp(static_cast<int>(std::lround(v)), 0, 6)]; break;
        case kAttack: attackMs_ = v; break;
        case kRelease: releaseMs_ = v; break;
        case kKnee: knee_ = v; break;
        case kMakeup: makeupDb_ = v; break;
        case kMix: mix_ = v / 100.0; break;
        case kMode: character_ = static_cast<Character>(std::clamp(static_cast<int>(std::lround(v)), 0, 2)); break;
        case kSidechain: sc_ = static_cast<Sidechain>(std::clamp(static_cast<int>(std::lround(v)), 0, 2)); break;
        default: return;
        }
        dirty_ = true;
    }
};

} // namespace hem::compressor
