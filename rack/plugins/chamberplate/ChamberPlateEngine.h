// HEM ChamberPlate - chamber & plate ambience. Written from scratch for the rack.
// Two stages in series, each with its own WET / DRY:
//   CHAMBER  INPUT L / R -> input filter (BASS CUT, TOP CUT, BELL) -> TAPE DELAY (LEFT / RIGHT ms or tempo SYNC, FEEDBACK
//            through its own TOP CUT / BASS CUT / MID GAIN, DRIVE = tape saturation, MODULATION = wow + flutter) ->
//            the echo chamber: a SPEAKER (TYPE A full range / B mid horn / C vintage cone) FACING the mics, the walls or
//            away, early reflections + an 8-line diffuse tail sized by ROOM A / B / C and TIME MULTIPLIER, picked up by a
//            MIC (TYPE A dynamic / B condenser / C ribbon) at a MIC POSITION (NEAR / CENTER / FAR = more direct or more
//            room). The tape echo feeds the chamber (the classic tape-into-chamber sound); CHAMBER / TAPE sets how much of
//            each you hear, TAPE ON / CHAMBER ON switch them. OUTPUT, CLIP ladder.
//   PLATE    INPUT L / R (+ LINK) -> PREDELAY -> BASS CUT -> DRIVE -> diffusion + an 8-line plate tail (CHARACTER A bright
//            short / B warm / C dark long / D big bright), DAMPER = the damping pad (0 = longest ring, 10 = shortest),
//            TREBLE, ANALOG NOISE (hiss + hum on the return), CROSSTALK (bleed between the two pickups), OUTPUT L / R
//            (+ LINK), CLIP ladder.
// A stage whose WET / DRY is 0 is skipped (no CPU) and passes its input exactly. Zero latency. BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChamberPlateParams.h"
#include "RackEngine.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::chamberplate {

enum : int { kTChL = 0, kTChR, kTChClip, kTPlL, kTPlR, kTPlClip, kTTapeL, kTTapeR, kTBpm };

// 8-line feedback delay network, Hadamard mixed, lengths scaled at run time inside buffers sized for the largest scale
class Fdn8 {
public:
    static constexpr int kN = 8;
    void prepare(double fs, double maxScale, const std::array<int, kN>& base48k);
    void reset();
    void set(double scale, double rt60, double dampHz);
    // mono in, stereo out
    void tick(double x, double& l, double& r);

private:
    double fs_ = 48000.0, c_ = 1.0;
    std::array<int, kN> base_{}, len_{};
    std::array<hem::dsp::Delay, kN> line_{};
    std::array<double, kN> g_{}, lp_{};
};

struct Allpass {
    hem::dsp::Delay d;
    int n = 1;
    void prepare(int len) { n = std::max(1, len); d.prepare(n + 1); }
    void reset() { d.reset(); }
    inline double tick(double x, double g) {
        const double z = d.tap(n - 1);
        const double v = x + g * z;
        d.push(static_cast<float>(v));
        return z - g * v;
    }
};

class ChamberPlateEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    void setHostTempo(double bpm) override { hostBpm_ = bpm; }
    double tailSeconds() const override { return 12.0; }
    // the tape time in ms that LEFT / RIGHT gives now (SYNC snaps it to the nearest note value of the tempo)
    double tapeMs(int side) const;
    static double snapToNote(double ms, double bpm);
    bool chamberRunning() const { return chRun_; }
    bool plateRunning() const { return plRun_; }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    void resetChamber();
    void resetPlate();
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true, chRun_ = false, plRun_ = false;
    double hostBpm_ = 0.0;
    // chamber
    hem::dsp::Smooth chInL_, chInR_, chWet_, chOut_, bal_, tapeD_[2];
    std::array<std::array<hem::dsp::Biquad, 3>, 2> inF_{};     // bass cut, top cut, bell
    std::array<std::array<hem::dsp::Biquad, 3>, 2> fbF_{};     // feedback bass cut, top cut, mid
    std::array<hem::dsp::Delay, 2> tape_{};
    std::array<double, 2> tapeY_{};
    double wow_ = 0.0, flut_ = 0.0;
    bool inHp_ = false, inLp_ = false, fbHp_ = false, fbLp_ = false;
    std::array<hem::dsp::Biquad, 3> spk_{};                    // speaker voicing
    std::array<std::array<hem::dsp::Biquad, 3>, 2> mic_{};     // mic voicing
    hem::dsp::Biquad backLp_;                                  // speaker facing away: the direct sound arrives dull
    hem::dsp::Delay room_;                                     // speaker -> mics (direct + early taps)
    std::array<std::array<int, 6>, 2> erT_{};
    double erGain_ = 0.7, directGain_ = 0.5, lateGain_ = 0.8, directSamp_ = 1.0;
    int directD_ = 1, lateD_ = 1;
    Fdn8 chFdn_;
    // plate
    hem::dsp::Smooth plInL_, plInR_, plOutL_, plOutR_, plWet_;
    hem::dsp::Delay pre_;
    hem::dsp::Biquad plHp_;
    bool plHpOn_ = false;
    std::array<Allpass, 4> diff_{};
    Fdn8 plFdn_;
    std::array<hem::dsp::Biquad, 2> treble_{};
    hem::dsp::Biquad hum_;
    uint32_t rng_ = 22222u;
    double humPh_ = 0.0;
    // meters
    std::array<double, 2> chPk_{}, plPk_{};
    bool chClip_ = false, plClip_ = false;
};

} // namespace hem::chamberplate
