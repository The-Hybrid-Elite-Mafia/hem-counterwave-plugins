// HEM MasterCouncil - modular mastering chain. Written from scratch for the rack.
// Signal order: INPUT -> TONE -> DYNAMICS -> FILTER -> OUTPUT. Every module has:
//   POWER: the module is in the chain (off = skipped completely, no CPU, its meters rest).
//   ENABLE: off = STANDBY: the module keeps running (its meters still move) but you hear the signal without it,
//     so you can compare in / out without a jump (20 ms crossfade).
//   STEREO / DUAL / M/S + LINK: STEREO = left and right together (dynamics: one linked detector). DUAL = left and right
//     each on their own; M/S = mid and side each on their own. With LINK on both channels get the module; with LINK
//     off only the first one (L in DUAL, M in M/S) does, the other passes untouched. (INPUT: the mode applies to
//     INPUT GAIN, TAPE EQ and BALANCE; polarity / swap / phase always work on L / R. OUTPUT: M/S mode makes the two
//     faders M and S faders; LINK couples the faders.)
//   EXPAND: taps the METER BRIDGE: its INPUT / OUTPUT meters then show that module's own input and output.
// INPUT: gain, tape playback EQ mismatch (NAB > IEC / IEC > NAB at 7.5 or 15 IPS: the high-frequency time constants
//   50 us vs 35 / 70 us and the 3180 us bass curve, 12 dB deep), L / R polarity, swap, balance, 90-degree phase
//   rotation of one side (Hilbert all-pass pair: the other side gets the matching all-pass so the two differ by 90).
// TONE: 4 bands (shelves or Wide / Medium / Narrow bells, +-18 dB), ENABLE and SOLO (band listen) each.
// DYNAMICS: CHARACTER A (clean VCA, 6 dB knee), B (optical feedback + light warmth), LIMIT (fast, non-brickwall);
//   RELEASE 1-6 = 30 / 60 / 120 / 250 / 500 / 1000 ms; RATIO; AMOUNT 0-100 = threshold 0..-30 dBFS; MAKEUP; MIX.
//   Sidechain filter HP / BELL / LP at FREQ (GAIN, Q for the bell); LISTEN plays the sidechain.
// FILTER: HIGH PASS (24 dB / oct, OFF .. 300 Hz), PRESENCE bell, LOW PASS (24 dB / oct, 5 k .. open).
// OUTPUT: WIDTH 0-200 %, MONITOR L / STEREO / R / M (mid) / MONO (-3 dB sum) / S, L / R faders.
// Zero latency. MASTER BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "MasterCouncilParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/CompCore.h"
#include "dsp/Util.h"

#include <array>

namespace hem::mastercouncil {

enum : int { kTInA = 0, kTInB, kTOutA, kTOutB, kTGr, kTCorr, kTInPk, kTOutPk };

// first-order section from an analog (n1 s + n0) / (d1 s + d0) by the bilinear transform
struct FirstOrder {
    double b0 = 1, b1 = 0, a1 = 0, z = 0;
    void design(double n1, double n0, double d1, double d0, double fs) {
        const double K = 2.0 * fs, a0 = d1 * K + d0;
        b0 = (n1 * K + n0) / a0;
        b1 = (n0 - n1 * K) / a0;
        a1 = (d0 - d1 * K) / a0;
    }
    inline double tick(double x) { const double y = b0 * x + z; z = b1 * x - a1 * y; return y; }
    void reset() { z = 0; }
};

// one path of a polyphase IIR Hilbert pair: 4 second-order all-pass sections in z^-2
struct HilbertPath {
    std::array<double, 4> c{};
    std::array<std::array<double, 2>, 4> xi{}, yo{};
    bool delay = false;
    double d1 = 0.0;
    inline double tick(double x) {
        if (delay) { const double t = d1; d1 = x; x = t; }
        for (int k = 0; k < 4; ++k) {
            auto& X = xi[static_cast<std::size_t>(k)];
            auto& Y = yo[static_cast<std::size_t>(k)];
            const double y = c[static_cast<std::size_t>(k)] * (x + Y[1]) - X[1];
            X[1] = X[0]; X[0] = x;
            Y[1] = Y[0]; Y[0] = y;
            x = y;
        }
        return x;
    }
    void reset() { xi = {}; yo = {}; d1 = 0.0; }
};

class MasterCouncilEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    double gr() const { return std::max(comp_[0].gr, comp_[1].gr); }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    bool B(int k) const { return P(k) > 0.5; }
    void configure();
    void modInput(double& l, double& r);
    void modTone(double& l, double& r);
    void modDyn(double& l, double& r);
    void modFilter(double& l, double& r);
    void modOutput(double& l, double& r);

    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    std::array<bool, kNumMods> power_{};
    std::array<int, kNumMods> mode_{};
    std::array<bool, kNumMods> link_{};
    std::array<hem::dsp::Smooth, kNumMods> en_{};
    // INPUT
    hem::dsp::Smooth inGain_, balance_;
    bool tapeOn_ = false;
    std::array<FirstOrder, 2> tapeHf_{}, tapeLf_{};
    HilbertPath hilA_, hilB_;
    // TONE
    std::array<std::array<hem::dsp::Biquad, 2>, 4> band_{}, solo_{};
    std::array<bool, 4> bandOn_{}, soloOn_{};
    bool anySolo_ = false;
    // DYNAMICS
    std::array<hem::dsp::CompCore, 2> comp_{};
    std::array<hem::dsp::Biquad, 2> sc_{};
    std::array<hem::dsp::Warmth, 2> warm_{};
    hem::dsp::Smooth makeup_, dynMix_;
    bool compOn_ = false;
    // FILTER
    std::array<std::array<hem::dsp::Biquad, 2>, 2> hp_{}, lp_{};
    std::array<hem::dsp::Biquad, 2> pres_{};
    bool hpOn_ = false, lpOn_ = false, presOn_ = false;
    // OUTPUT
    hem::dsp::Smooth width_, outA_, outB_;
    // meters
    std::array<double, kNumMods + 1> nodeL_{}, nodeR_{};
    double pkInA_ = 0, pkInB_ = 0, pkOutA_ = 0, pkOutB_ = 0, msInA_ = 0, msInB_ = 0, msOutA_ = 0, msOutB_ = 0;
    double mPkInA_ = 0, mPkInB_ = 0, mPkOutA_ = 0, mPkOutB_ = 0, mMsInA_ = 0, mMsInB_ = 0, mMsOutA_ = 0, mMsOutB_ = 0;
    double cLR_ = 0, cLL_ = 0, cRR_ = 0, holdIn_ = 0, holdOut_ = 0;
    double pkFall_ = 0.999, cVu_ = 0.001;
};

} // namespace hem::mastercouncil
