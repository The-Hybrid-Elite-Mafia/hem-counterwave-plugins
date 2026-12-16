// HEM Tube Compressor - engine: the shared rack compressor with a tube stage in front of it.
//   CHARACTER  TUBE = variable-mu (RMS detector, the ratio grows with level), OPTO = light cell (feedback, memory
//              release), FET = instant peak detector (fast grab, a little bite)
//   DRIVE 0-10 = biased tube saturation before the detector (2nd + 3rd harmonics, unity small-signal gain),
//              OVERSAMPLE runs it at 2x (anti-aliasing on top of the ADAA)
//   AUTO GAIN  gives back what a -18 dBFS (0 VU) level loses; BYPASS takes the gain cell out (the tube stays);
//   POWER off  = the whole unit out (clean crossfade to the dry signal, DSP idle)
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackComp.h"
#include "TubeCompressorParams.h"

#include <algorithm>
#include <cmath>

namespace hem::tubecomp {

class TubeCompressorEngine : public hem::rackcomp::CompEngineBase {
public:
    TubeCompressorEngine() { model_ = hem::dsp::CompModel::VariMu; }
    void setParam(int i, double v) override {
        using hem::dsp::CompModel;
        const int n = static_cast<int>(std::lround(v));
        switch (i) {
        case kThreshold: thr_ = v; break;
        case kRatio: ratio_ = std::max(1.0, v); break;
        case kAttack: attackMs_ = v; break;
        case kRelease: releaseMs_ = v; break;
        case kKnee: knee_ = 12.0 * (1.0 - std::clamp(v, 0.0, 100.0) / 100.0); break;
        case kDrive: drive_ = std::clamp(v, 0.0, 10.0) / 10.0; break;
        case kMix: mix_ = v / 100.0; break;
        case kPower: bypass_ = v < 0.5; break;
        case kBypass: active_ = v < 0.5; break;
        case kCharacter: model_ = n == kOpto ? CompModel::Opto : n == kFet ? CompModel::Fet : CompModel::VariMu; break;
        case kOversample: os_ = v >= 0.5; break;
        case kAutoGain: autoGain_ = v >= 0.5; break;
        default: return;
        }
        dirty_ = true;
    }
};

} // namespace hem::tubecomp
