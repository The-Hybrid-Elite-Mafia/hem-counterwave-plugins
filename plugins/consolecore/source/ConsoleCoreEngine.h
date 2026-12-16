// HEM ConsoleCore - console channel strip engine (no VST3 / GUI code, testable everywhere).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Signal flow:
//   input -> PREAMP (LINE GAIN, PAD -20 dB, POLARITY, ANALOG THD driven by PRE DRIVE) -> the four blocks in the
//   SIGNAL ORDER (any order of FILTER, DYNAMICS, EQ, OUTPUT) -> MASTER BYPASS crossfade with the untouched input
//
//   FILTER    HP (OFF or 20 Hz-1 kHz) and LP (1-20 kHz or OFF). CLASSIC family: HP 18 dB/oct, LP 12 dB/oct;
//             EXTENDED: both 24 dB/oct. FILTER SPLIT OFF = the filters leave their own block and run at the start
//             of the EQ block (a console's "filters in the EQ" position).
//   DYNAMICS  GATE / EXPAND (1:2) then COMPRESSOR (feed-forward, log-domain, soft knee 6 dB, stereo linked).
//             The key (side-chain) comes from the ROUTING tap: PRE = the preamp output, INS = the block's own input,
//             POST = the compressor listens to its own output (feedback, softer vintage action; the gate stays INS).
//             EXT SC = the key is the host's side-chain input. EQ TO SC = the EQ moves out of the audio into the key.
//   EQ        LF (shelf or bell), LMF and HMF (bells with Q), HF (shelf or bell). CHARACTER A: constant-Q bells and
//             plain shelves; B: proportional Q (narrower as the gain grows) and shelves with a small overshoot.
//             EQ SOLO = hear only what the EQ adds or takes away.
//   OUTPUT    WIDTH 0-200 % (mid / side) above PROTECT LOWS (the side below it is left alone), MAX WIDTH = the
//             widest image that keeps the side no louder than the mid (mono safe), REVERSE swaps left and right,
//             OUTPUT fader.
//   Meters: compressor and gate gain reduction, output peak (fader meter), VU (0 VU = -18 dBFS sine, 300 ms
//   ballistics, source IN or OUT), clip lamp (held until CLIP RESET).
//
// Real-time rules: prepare() sizes everything; process() never allocates or locks.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace hem::ccore {

inline constexpr int kMaxChannels = 2;
enum Block { kBlockFilter = 0, kBlockDynamics, kBlockEq, kBlockOutput, kNumBlocks };
enum Routing { kRoutePre = 0, kRouteIns, kRoutePost };

struct Settings {
    // INPUT
    double lineGainDb = 0.0;      // -20..+20
    double driveDb = 35.0;        // PRE DRIVE 0..60 (35 = nominal: ANALOG THD reads true at -6 dBFS)
    double thdPct = 1.5;          // ANALOG THD 0..10 % (1 kHz sine at -6 dBFS, nominal drive)
    bool pad = false;             // -20 dB
    bool polarity = false;
    double hpHz = 0.0;            // 0 = OFF, else 20..1000
    double lpHz = 0.0;            // 0 = OFF, else 1000..20000
    bool filterSplit = true;
    // DYNAMICS
    double compThreshDb = -24.0;  // -60..0
    double compRatio = 4.0;       // 1..inf (use 1e9 for inf)
    bool compFast = true;
    double compReleaseMs = 120.0; // 10..2000
    bool gateExpand = false;      // false = GATE, true = EXPAND 1:2
    double gateThreshDb = -36.0;
    double gateRangeDb = 24.0;    // 0..60
    bool gateFast = true;
    double gateReleaseMs = 250.0;
    bool dynEnable = true;
    bool extSc = false;
    int routing = kRouteIns;
    // EQ
    double lfHz = 100.0, lfDb = 3.0;
    bool lfBell = false;
    double lmfHz = 400.0, lmfDb = 2.5, lmfQ = 0.7;
    double hmfHz = 2000.0, hmfDb = -1.5, hmfQ = 1.0;
    double hfHz = 12000.0, hfDb = 4.0;
    bool hfBell = false;
    bool eqCharB = false, eqSolo = false, eqEnable = true, eqToSc = false;
    // OUTPUT
    double outputGain = 1.0;      // linear (fader)
    double widthPct = 100.0;      // 0..200
    bool reverse = false, maxWidth = false;
    double protectLowsHz = 120.0; // 20..500
    bool vuOut = false;           // VU SOURCE: false = IN, true = OUT
    bool extended = false;        // FAMILY MODE: false = CLASSIC
    bool bypass = false;
    std::array<int, kNumBlocks> order{kBlockFilter, kBlockDynamics, kBlockEq, kBlockOutput};
};

// THD in % of the preamp curve for a 1 kHz sine of peak amplitude a with curve stiffness k (tests and calibration)
double preampThdPct(double k, double amplitude) noexcept;

struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    void identity() noexcept { b0 = 1.0; b1 = b2 = a1 = a2 = 0.0; }
    void lowpass(double hz, double fs, double q) noexcept;
    void highpass(double hz, double fs, double q) noexcept;
    void lowpass1(double hz, double fs) noexcept;   // first order
    void highpass1(double hz, double fs) noexcept;
    void lowShelf(double hz, double fs, double gainDb, double q) noexcept;
    void highShelf(double hz, double fs, double gainDb, double q) noexcept;
    void peak(double hz, double fs, double q, double gainDb) noexcept; // matched (Vicanek) bell: no cramping near Nyquist
    double magnitudeDb(double f, double fs) const noexcept;
};

struct BiquadState {
    double z1 = 0.0, z2 = 0.0;
    double run(const Biquad& c, double x) noexcept {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void clear() noexcept { z1 = z2 = 0.0; }
};

class ConsoleCoreEngine {
public:
    void prepare(double sampleRate, int channels) noexcept;
    void reset() noexcept;
    // sc: the host's side-chain input (may be null / 0 channels: EXT SC then falls back to the internal key)
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s,
                 const float* const* sc = nullptr, int scChannels = 0) noexcept;

    // meters (read by the processor after process())
    float takeOutputPeak(int ch) noexcept;
    float takeCompGrDb() noexcept;   // most reduction since the last call, dB >= 0
    float takeGateGrDb() noexcept;
    double vuDb() const noexcept { return vuDb_.load(std::memory_order_relaxed); } // VU reading, 0 VU = -18 dBFS sine
    bool clipped() const noexcept { return clip_.load(std::memory_order_relaxed); }
    void resetClip() noexcept { clip_.store(false, std::memory_order_relaxed); }
    double sampleRate() const noexcept { return fs_; }
    // tests: the preamp curve stiffness the THD / DRIVE settings give
    double preampK(const Settings& s) const noexcept;
    // tests: magnitude response of the current EQ / filter coefficients (after process has run at least once)
    double eqMagnitudeDb(double f) const noexcept;
    double filterMagnitudeDb(double f) const noexcept;

private:
    void updateCoefficients(const Settings& s, bool snap) noexcept;
    double thdToK(double thdPct) const noexcept;
    void runFilter(double* v, int ch) noexcept;
    void runEq(double* v, int ch, std::array<std::array<BiquadState, 4>, kMaxChannels>& st) noexcept;
    void runDynamics(double* v, int ch, const double* key, const Settings& s) noexcept;
    void runOutput(double* v, int ch, const Settings& s) noexcept;

    double fs_ = 48000.0;
    int channels_ = 2;
    bool primed_ = false;

    // preamp
    std::array<double, kMaxChannels> adaaPrev_{}, dcX_{}, dcY_{};
    double dcR_ = 0.9993;
    double kNow_ = 0.0, thdMix_ = 0.0;
    std::array<double, 64> thdTable_{}; // THD % at -6 dBFS for k = kTableK[i]
    // smoothed gains
    double lineGain_ = 1.0, outGain_ = 1.0, padGain_ = 1.0, polGain_ = 1.0, gainCoef_ = 0.0, rampStep_ = 0.0;
    // filter block
    std::array<Biquad, 2> hpC_{}, lpC_{};
    int hpSections_ = 0, lpSections_ = 0; // filter orders in use (HP 3 / 4, LP 2 / 4)
    std::array<std::array<BiquadState, 2>, kMaxChannels> hpS_{}, lpS_{};
    double hpNow_ = 0.0, lpNow_ = 0.0; // smoothed log-frequencies (0 = off)
    bool hpOn_ = false, lpOn_ = false;
    // EQ block
    std::array<Biquad, 4> eqC_{};      // LF, LMF, HMF, HF
    std::array<bool, 4> eqActive_{};
    std::array<double, 4> eqHz_{}, eqDb_{}, eqQ_{};
    std::array<std::array<BiquadState, 4>, kMaxChannels> eqS_{}, keyEqS_{};
    double eqMix_ = 1.0, soloMix_ = 0.0;
    // dynamics
    double compGr_ = 0.0, gateGr_ = 0.0;     // dB of reduction (>= 0), smoothed
    double gateEnv_ = 0.0;
    bool gateOpen_ = false;
    double dynMix_ = 1.0;
    std::array<double, kMaxChannels> lastDynOut_{}, pre_{};
    double gateDetRel_ = 0.0;
    // output block
    std::array<Biquad, 2> sideHp_{}, sideLp_{};
    std::array<BiquadState, 2> sideHpS_{}, sideLpS_{};
    double width_ = 1.0, eM_ = 0.0, eS_ = 0.0, mwWidth_ = 1.0, revMix_ = 0.0, energyCoef_ = 0.0, widthCoef_ = 0.0;
    double protectNow_ = 120.0;
    // structure changes (order, split, routing, EQ TO SC, EXT SC) fade out and back in
    std::array<int, kNumBlocks> order_{kBlockFilter, kBlockDynamics, kBlockEq, kBlockOutput};
    bool split_ = true, eqToSc_ = false, extSc_ = false;
    int routing_ = kRouteIns;
    double structGain_ = 1.0;
    int structPhase_ = 0;                // 0 steady, 1 fading out
    double by_ = 0.0;
    // meters
    double vuA_ = 0.0, vuB_ = 0.0, vuCoef_ = 0.0;
    std::atomic<double> vuDb_{-60.0};
    std::atomic<bool> clip_{false};
    std::array<std::atomic<float>, 2> outPeak_{};
    std::atomic<float> compGrPeak_{0.0f}, gateGrPeak_{0.0f};
    int chunkLeft_ = 0;
};

} // namespace hem::ccore
