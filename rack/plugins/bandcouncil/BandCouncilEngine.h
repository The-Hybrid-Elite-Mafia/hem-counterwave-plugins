// HEM BandCouncil - six-band dynamics. Written from scratch for the rack (EQ design: plugins/eqshared).
//   FREE 1 / FREE 6  floating dynamic bells: FREQ, Q, GAIN (static boost / cut); once the band's level passes
//                    THRESHOLD it is pulled down 4:1, never more than RANGE (a dynamic EQ band)
//   BAND 2..5        a 4-band split (Linkwitz-Riley 24 dB / oct at LOW / MID / HIGH XOVER, phase-matched so the bands
//                    add back flat; XOVER Q away from 0.71 opens a gap or an overlap): each band is compressed 4:1 above
//                    its THRESHOLD, never more than RANGE, then GAIN (make-up / tilt)
//   every band       ATTACK / RELEASE, BYPASS (the band untouched), SOLO (hear only the soloed bands), SC INT / EXT
//                    (detect from the input or the side-chain bus), DETECTOR FULL RANGE (the whole signal) or BAND
//                    ONLY (just the band's own range), LISTEN (hear what the detector hears)
//   MASTER           a compressor on the sum: THRESHOLD, 4:1, RANGE, ATTACK, RELEASE, GAIN; RELEASE MODE AUTO (lets go
//                    fast after short peaks, slower after long pushes: 0.3x..1.5x RELEASE); BEHAVIOR SMOOTH (true RMS, 10 ms)
//                    or FAST (peak); KNEE SOFT (10 dB) / HARD
//   OUTPUT           level, CLIP lamps per side. MASTER BYPASS = the dry input. Zero latency.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "BandCouncilParams.h"
#include "EqDesign.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::bandc {

enum : int { kTRate = 0, kTGr0 = 1, kTMGr = 8, kTOutL, kTOutR, kTClipL, kTClipR, kTLvl0 = 16, kTSpec = 32 };

class BandCouncilEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 0.5; }
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override { if (id == 1) clipReset_ = true; }
    double grDb(int b) const { return gr_[static_cast<std::size_t>(b)]; }
    double masterGr() const { return mGr_; }
    // the plate's static curve at f: FREE bells + the crossover bands' GAIN (UI + tests)
    static double staticDb(const std::array<double, kNumParams>& v, double f, double fs);

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    double B(int b, int x) const { return P(bandParam(b, x)); }
    void configure();
    void designFree(int which, double gainDb);
    static double gainComputer(double levelDb, double thr, double range, double knee);

    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, clipReset_ = false;
    // crossovers: [channel][stage] two cascaded sections each
    struct Lr4 { hem::dsp::Biquad a, b; inline double tick(double x) { return b.tick(a.tick(x)); } void reset() { a.reset(); b.reset(); } };
    std::array<Lr4, 2> lpM_{}, hpM_{}, lpL_{}, hpL_{}, lpH_{}, hpH_{};
    std::array<hem::dsp::Biquad, 2> apH_{}, apL_{}; // phase match: low half through the HIGH allpass, high half through the LOW one
    // side-chain copies of the split (EXT detection, BAND ONLY)
    std::array<Lr4, 2> sLpM_{}, sHpM_{}, sLpL_{}, sHpL_{}, sLpH_{}, sHpH_{};
    // FREE bands: the audio bell (redesigned while it moves) and the detector band-pass
    std::array<std::array<hem::eqs::BandChain<1>, 2>, 2> freeEq_{};
    std::array<std::array<hem::dsp::Biquad, 2>, 2> freeDet_{}, freeListen_{};
    std::array<double, 2> freeShown_{};
    int freeCount_ = 0;
    // dynamics
    std::array<double, kBandsN> env_{}, gr_{}, att_{}, rel_{};
    double mEnv_ = 0.0, mMs_ = 0.0, mGr_ = 0.0, mAtt_ = 1.0, mRel_ = 1.0, msC_ = 0.01, fall_ = 0.99, mHot_ = 0.0;
    // meters
    std::array<double, kBandsN> lvl_{};
    double outPk_[2] = {0.0, 0.0};
    bool clip_[2] = {false, false};
    hem::dsp::Analyzer an_;
};

} // namespace hem::bandc
