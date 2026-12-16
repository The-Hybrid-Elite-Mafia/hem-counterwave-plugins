// HEM Stereo Delay - parameter table and presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StereoDelayParams.h"

namespace hem::stereodelay {
using namespace hem::rack;

std::vector<Param> params() {
    const std::vector<std::string> divs = {"1/64", "1/32T", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
                                           "1/4T", "1/4", "1/4D", "1/2T", "1/2", "1/2D", "1 BAR", "2 BARS", "4 BARS"};
    std::vector<Param> p(kNumParams);
    // zero rule: MIX / FEEDBACK / MOD DEPTH / DIFFUSION / DAMPING at 0, filters open = nothing changes on load;
    // times 1/8, 120 BPM, WIDTH 100 % (as recorded) and MOD RATE 0.5 Hz are the working numbers
    p[kTimeL] = list("Time L", divs, 7);
    p[kTimeR] = list("Time R", divs, 7);
    p[kFeedbackL] = lin("Feedback L", "%", 0.0, 100.0, 0.0, 0);
    p[kFeedbackR] = lin("Feedback R", "%", 0.0, 100.0, 0.0, 0);
    p[kRouting] = list("Routing", {"STEREO", "PING PONG"}, kStereo);
    p[kMode] = list("Delay Mode", {"NORMAL", "PING PONG", "DUAL", "WIDE"}, kNormal);
    p[kSync] = toggle("Sync", true);
    p[kBpm] = lin("BPM", "", 40.0, 300.0, 120.0, 1);
    p[kHpf] = logp("HPF", "Hz", kHpfOff, 1000.0, kHpfOff, 0);
    p[kLpf] = logp("LPF", "Hz", 1000.0, kLpfOff, kLpfOff, 0);
    p[kMix] = lin("Mix", "%", 0.0, 100.0, 0.0, 0);
    p[kWidth] = lin("Width", "%", 0.0, 200.0, 100.0, 0);
    p[kModDepth] = lin("Mod Depth", "%", 0.0, 100.0, 0.0, 0);
    p[kModRate] = logp("Mod Rate", "Hz", 0.01, 5.0, 0.5, 2);
    p[kDiffusion] = lin("Diffusion", "%", 0.0, 100.0, 0.0, 0);
    p[kDamping] = lin("Damping", "%", 0.0, 100.0, 0.0, 0);
    return p;
}

std::vector<Preset> presets() {
    return {
        {"Init", {}},
        {"Vocal Slap", {{kTimeL, 4}, {kTimeR, 4}, {kFeedbackL, 10.0}, {kFeedbackR, 10.0}, {kHpf, 200.0}, {kLpf, 6000.0}, {kMix, 22.0}}},
        {"Vocal 1/4 Throw", {{kTimeL, 10}, {kTimeR, 10}, {kFeedbackL, 35.0}, {kFeedbackR, 35.0}, {kHpf, 250.0}, {kLpf, 5000.0}, {kMix, 25.0}, {kDamping, 30.0}}},
        {"Ping Pong 1/8", {{kFeedbackL, 40.0}, {kFeedbackR, 40.0}, {kMode, kModePingPong}, {kRouting, kPingPong}, {kHpf, 150.0}, {kLpf, 8000.0}, {kMix, 30.0}}},
        {"Banjo Dotted 1/8", {{kTimeL, 8}, {kTimeR, 8}, {kFeedbackL, 30.0}, {kFeedbackR, 30.0}, {kHpf, 180.0}, {kLpf, 9000.0}, {kMix, 25.0}, {kWidth, 120.0}}},
        {"Slide Guitar Wide", {{kTimeL, 10}, {kTimeR, 11}, {kFeedbackL, 35.0}, {kFeedbackR, 35.0}, {kMode, kWide}, {kHpf, 120.0}, {kLpf, 7000.0}, {kMix, 28.0}, {kWidth, 150.0}, {kModDepth, 15.0}}},
        {"Fiddle Dual", {{kTimeL, 7}, {kTimeR, 10}, {kFeedbackL, 25.0}, {kFeedbackR, 30.0}, {kMode, kDual}, {kHpf, 200.0}, {kMix, 24.0}, {kDiffusion, 25.0}}},
        {"Harmonica Tape Echo", {{kTimeL, 9}, {kTimeR, 9}, {kFeedbackL, 45.0}, {kFeedbackR, 45.0}, {kHpf, 300.0}, {kLpf, 3500.0}, {kMix, 25.0}, {kModDepth, 30.0}, {kModRate, 0.8}, {kDamping, 50.0}}},
        {"Hi-Hat 1/16 Ripple", {{kTimeL, 4}, {kTimeR, 3}, {kFeedbackL, 30.0}, {kFeedbackR, 30.0}, {kRouting, kPingPong}, {kHpf, 1000.0}, {kMix, 18.0}}},
        {"Ambient Wash", {{kTimeL, 13}, {kTimeR, 14}, {kFeedbackL, 65.0}, {kFeedbackR, 65.0}, {kMode, kWide}, {kHpf, 150.0}, {kLpf, 5000.0}, {kMix, 35.0}, {kWidth, 160.0}, {kModDepth, 25.0}, {kModRate, 0.3}, {kDiffusion, 70.0}, {kDamping, 45.0}}},
        {"Custom", {}},
    };
}

} // namespace hem::stereodelay
