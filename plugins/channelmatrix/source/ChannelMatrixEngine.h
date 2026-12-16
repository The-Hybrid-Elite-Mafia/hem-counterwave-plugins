// HEM ChannelMatrix - modular channel strip engine (no VST3 / GUI code, testable everywhere).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Signal flow:
//   input -> INPUT fader -> the six modules in the order of the module strip (any order of PRE, EQ, DUAL DYNAMICS,
//   COMPRESSOR, GATE, INSERT) -> WIDTH -> POLARITY -> OUTPUT fader -> LIMITER -> MONITOR -> MASTER BYPASS crossfade
//
//   Every module has ENABLE (off = skipped, no CPU) and a channel mode:
//     STEREO  left and right, the dynamics hear both sides together (linked)
//     DUAL    left and right each on their own (dynamics unlinked; for PRE, EQ and INSERT it is the same as STEREO)
//     M/S     the module works on the MID (centre) only; the SIDE passes untouched
//
//   PRE         SATURATION (ODD / EVEN / DENSE / EXTREME, level-matched at -12 dBFS, anti-aliased), HP and LP
//               (OFF or 20 Hz-20 kHz, 6 / 12 / 18 / 24 dB per octave, RESONANCE = Q of the steep section),
//               LOW BUMP +2 / +4 dB just above the HP (60 Hz when the HP is off).
//   EQ          LOW (shelf / bell), LOW-MID and HIGH-MID (WIDE Q 0.5 / NARROW Q 3 / PARAM = the Q knob), HIGH.
//   DUAL DYN    BAND 1 = everything under its FREQ, BAND 2 = everything over its FREQ (24 dB/oct split). Each band
//               COMP 4:1 / EXPAND 1:2 / LIMIT, THRESH, OUTPUT (band level), LISTEN (hear the band).
//   COMPRESSOR  VCA (clean), FET (fast, hard knee, a little grit), OPT (feedback, soft knee, slower release when
//               working hard), SOFT (RMS, 12 dB knee). THRESHOLD, RATIO 1-20, ATTACK, RELEASE, MIX (parallel),
//               OUTPUT. SIDECHAIN filter for the key: LOW SHELF (-12 dB under FREQ), BELL (+12 dB at FREQ), HP.
//   GATE        GATE (opens over THRESHOLD, closes under CLOSE) or EXPAND (1:2 under THRESHOLD), FLOOR = how far
//               it turns down, ATTACK, RELEASE, SIDECHAIN HP / LP on the key; LINK = use the compressor's
//               SIDECHAIN filter instead.
//   INSERT      a hosted VST3 effect (the plug-in layer runs it through InsertHook), MIX with a latency-aligned
//               dry when DRY/WET is on, LISTEN = hear only what the insert changes.
//   EXT SIDECHAIN  SOURCE Internal (each module hears its own input) or External (the host's side-chain input),
//               CHANNEL L+R / L / R / M / S, key FILTER HP 100 Hz / LP 8 kHz.
//   LISTEN      when any LISTEN is on, the output is the first one in the chain (the band, the key, the change).
//   Meters: input and output peaks, band GR, compressor and gate GR, VU (IN / OUT / GR, 0 VU = -18 dBFS sine).
//
// Real-time rules: prepare() sizes everything; process() never allocates or locks.
#pragma once

#include "CmDsp.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace hem::cmatrix {

inline constexpr int kMaxChannels = 2;
inline constexpr int kBlock = 256;                 // modules run on blocks of up to 256 samples
inline constexpr int kMaxInsertLatency = 65536;    // samples
enum Module { kModPre = 0, kModEq, kModDual, kModComp, kModGate, kModInsert, kNumModules };
enum ChanMode { kModeStereo = 0, kModeDual, kModeMs, kNumModes };
enum SatType { kSatOdd = 0, kSatEven, kSatDense, kSatExtreme, kNumSatTypes };
enum BandType { kBandComp = 0, kBandExpand, kBandLimit };
enum CompChar { kCharVca = 0, kCharFet, kCharOpt, kCharSoft };
enum ScFilter { kScLowShelf = 0, kScBell, kScHp };
enum Monitor { kMonStereo = 0, kMonMono, kMonL, kMonR, kMonM, kMonS, kNumMonitors };
enum VuSource { kVuIn = 0, kVuOut, kVuGr };
enum KeyChannel { kKeyLR = 0, kKeyL, kKeyR, kKeyM, kKeyS, kNumKeyChannels };

struct PreSettings {
    bool enable = true;
    int mode = kModeStereo;
    double satPct = 35.0;  // 0..100
    int satType = kSatOdd;
    double hpHz = 0.0;     // 0 = OFF
    double lpHz = 0.0;     // 0 = OFF
    int slope = 1;         // 0..3 = 6 / 12 / 18 / 24 dB per octave
    double reso = 0.7;     // 0.1..2
    int bump = 0;          // 0 / 1 / 2 = OFF / +2 / +4 dB
};
struct EqBand {
    double hz, db, q;
    int type;              // LOW / HIGH: 0 shelf, 1 bell. LOW-MID / HIGH-MID: 0 wide, 1 narrow, 2 param
};
struct EqSettings {
    bool enable = true;
    int mode = kModeStereo;
    std::array<EqBand, 4> band{{{100.0, 0.0, 0.7, 0}, {250.0, -1.5, 1.4, 2}, {2000.0, 3.0, 1.0, 2}, {12000.0, 1.0, 0.6, 0}}};
};
struct DynBand {
    int type = kBandComp;
    double hz = 150.0;
    double threshDb = -24.0;
    bool listen = false;
    double outDb = 0.0;    // -24..+24
};
struct DualSettings {
    bool enable = true;
    int mode = kModeStereo;
    std::array<DynBand, 2> band{{{kBandComp, 150.0, -24.0, false, 0.0}, {kBandComp, 4000.0, -20.0, false, 0.0}}};
};
struct CompSettings {
    bool enable = true;
    int mode = kModeStereo;
    int character = kCharVca;
    double threshDb = -24.0, ratio = 4.0, attackMs = 10.0, releaseMs = 120.0, mixPct = 100.0, outDb = 0.0;
    int scType = kScHp;
    double scHz = 120.0, scQ = 0.7;
    bool listen = false;
};
struct GateSettings {
    bool enable = true;
    int mode = kModeStereo;
    bool expand = false;
    double threshDb = -36.0, floorDb = -60.0, closeDb = -42.0, attackMs = 5.0, releaseMs = 250.0;
    bool scHp = true, scLp = false;
    double scHpHz = 120.0, scLpHz = 12000.0;
    bool listen = false, link = false;
};
struct InsertSettings {
    bool enable = true;
    int mode = kModeStereo;
    double mixPct = 100.0;
    bool dryWet = false;   // on = MIX blends the (latency-aligned) dry with the insert; off = the insert alone
    bool scExt = false;    // the insert's own side-chain input gets: false = MAIN (the strip's signal), true = EXT
    bool listen = false;
};
struct Settings {
    PreSettings pre;
    EqSettings eq;
    DualSettings dual;
    CompSettings comp;
    GateSettings gate;
    InsertSettings ins;
    std::array<int, kNumModules> order{kModPre, kModEq, kModDual, kModComp, kModGate, kModInsert};
    // EXT SIDECHAIN
    bool keyExternal = false;
    int keyChannel = kKeyLR;
    bool keyHp = true, keyLp = false;
    // MASTER
    double inputGain = 1.0, outputGain = 1.0; // linear (faders)
    double widthPct = 100.0;
    int monitor = kMonStereo;
    bool limiter = true, polarity = false;
    int vuSource = kVuIn;
    double vuCalDb = 0.0;
    bool bypass = false;
};

// The hosted insert (the plug-in layer implements it around a VST3 effect). Called on the audio thread only.
struct InsertHook {
    virtual ~InsertHook() = default;
    virtual int latency() const noexcept = 0;
    // io: 2 channels in / out, frames <= kBlock. sc: 2-channel side-chain for the insert's own side-chain input.
    virtual void process(double* const* io, int frames, const double* const* sc) noexcept = 0;
};

struct ModuleFade { // module ENABLE crossfade and the fade around a structure change inside a module
    double wet = 1.0;  // 0 = module skipped
    bool configured = false;
};

class ChannelMatrixEngine {
public:
    ChannelMatrixEngine();
    void prepare(double sampleRate, int channels) noexcept;
    void reset() noexcept;
    // sc: the host's side-chain input (may be null). hook: the hosted insert (may be null = nothing loaded).
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s,
                 const float* const* sc = nullptr, int scChannels = 0, InsertHook* hook = nullptr) noexcept;
    int latency() const noexcept { return latency_; }

    // meters (read by the processor after process())
    float takeInputPeak(int ch) noexcept;
    float takeOutputPeak(int ch) noexcept;
    float takeBandGrDb(int band) noexcept;   // most reduction since the last call, dB >= 0 (EXPAND / gain = negative not shown)
    float takeCompGrDb() noexcept;
    float takeGateGrDb() noexcept;
    double vuDb() const noexcept { return vu_.load(std::memory_order_relaxed); } // VU reading incl. VU CAL
    bool listening() const noexcept { return listening_.load(std::memory_order_relaxed); }
    double sampleRate() const noexcept { return fs_; }
    // tests: magnitude of the current static filters (after process has run once)
    double preFilterMagnitudeDb(double f) const noexcept;
    double eqMagnitudeDb(double f) const noexcept;

private:
    struct Smooth {
        double v = 0.0;
        void to(double target, double coef) noexcept {
            v += coef * (target - v);
            if (std::abs(target - v) < 1e-9 * (1.0 + std::abs(target))) v = target;
        }
    };
    // ---- per-module state
    struct Pre {
        PreSettings cfg;                         // the configuration in use (switches fade around changes)
        Smooth hpLog, lpLog, reso, k, bumpDb;
        std::array<Biquad, 2> hpC, lpC;
        Biquad bumpC;
        std::array<std::array<BiquadState, 2>, kMaxChannels> hpS{}, lpS{};
        std::array<BiquadState, kMaxChannels> bumpS{};
        double norm = 1.0;                       // level match of the saturation
        std::array<double, kMaxChannels> u1{};   // ADAA previous input
        std::array<double, kMaxChannels> dc{};   // DC blocker state for EVEN
        std::array<double, kMaxChannels> dcX{};
    } pre_;
    struct Eq {
        EqSettings cfg;
        std::array<Smooth, 4> fLog, db, q;
        std::array<Biquad, 4> c;
        std::array<std::array<BiquadState, 4>, kMaxChannels> s{};
    } eq_;
    struct Dual {
        DualSettings cfg;
        std::array<Smooth, 2> fLog, thr, out;
        std::array<std::array<Biquad, 2>, 2> c;                                  // [band][section]
        std::array<std::array<std::array<BiquadState, 2>, kMaxChannels>, 2> sigS{}, keyS{}; // [band][ch][section]
        std::array<std::array<double, kMaxChannels>, 2> env{}, gr{};            // [band][ch]
        std::array<std::array<BiquadState, kMaxChannels>, 2> shelfS{};           // the dynamic shelves [band][ch]
        std::array<double, 2> shCos{}, shAl{};
    } dual_;
    struct Comp {
        CompSettings cfg;
        Smooth thr, ratio, att, rel, mix, out, scLog, scQ;
        Biquad scC;
        std::array<BiquadState, kMaxChannels> scS{};
        std::array<double, kMaxChannels> env{}, gr{}, rms{}, last{};
    } comp_;
    struct Gate {
        GateSettings cfg;
        Smooth thr, floor, close, att, rel, hpLog, lpLog;
        Biquad hpC, lpC, linkC;
        std::array<BiquadState, kMaxChannels> hpS{}, lpS{}, linkS{};
        std::array<double, kMaxChannels> env{}, gr{};
        std::array<bool, kMaxChannels> open{};
    } gate_;
    struct Insert {
        InsertSettings cfg;
        Smooth mix;
        std::vector<double> dry;                 // latency-aligned dry, 2 x kMaxInsertLatency ring
        int pos = 0;
    } ins_;

    void configure(int module, const Settings& s) noexcept;                 // apply a module's switch settings, clear its state
    bool configDiffers(int module, const Settings& s) const noexcept;
    bool enabled(int module, const Settings& s) const noexcept;
    int modeOf(int module) const noexcept;
    void updatePre(const Settings& s, bool snap) noexcept;
    void updateEq(const Settings& s, bool snap) noexcept;
    void updateDual(const Settings& s, bool snap) noexcept;
    void updateComp(const Settings& s, bool snap) noexcept;
    void updateGate(const Settings& s, bool snap) noexcept;
    // run one module over buf (ch channels already in the module's domain), key = matching key buffer
    void runPre(double* const* buf, int ch, int n) noexcept;
    void runEq(double* const* buf, int ch, int n) noexcept;
    void runDual(double* const* buf, const double* const* key, int ch, int n, bool linked, double* const* tap) noexcept;
    void runComp(double* const* buf, const double* const* key, int ch, int n, bool linked, double* const* tap) noexcept;
    void runGate(double* const* buf, const double* const* key, int ch, int n, bool linked, double* const* tap) noexcept;
    void runInsert(double* const* buf, int n, InsertHook* hook, const double* const* extKey, double* const* tap) noexcept;
    void runModule(int module, int n, const Settings& s, InsertHook* hook, bool haveExt) noexcept;

    double fs_ = 48000.0;
    int channels_ = 2;
    double coef25_ = 0.0, coef15_ = 0.0, rampStep_ = 0.0, structStep_ = 0.0;
    bool primed_ = false;
    int latency_ = 0;
    std::array<ModuleFade, kNumModules> fade_{};
    std::array<int, kNumModules> order_{kModPre, kModEq, kModDual, kModComp, kModGate, kModInsert};
    double structGain_ = 1.0;  // global fade around an order change
    bool structPending_ = false;
    Smooth inGain_, outGain_, width_;
    double polMix_ = 0.0, by_ = 0.0;
    int monitor_ = kMonStereo;
    double monMix_ = 1.0;
    bool monPending_ = false;
    std::array<double, kMaxChannels> limEnv_{1.0, 1.0};
    double limMix_ = 1.0;
    // the external key's own HP / LP
    Biquad keyHpC_, keyLpC_;
    std::array<BiquadState, kMaxChannels> keyHpS_{}, keyLpS_{};
    // block buffers (prepared, never resized while processing)
    std::array<std::vector<double>, kMaxChannels> buf_, key_, ext_, tap_, dryIn_, modIn_;
    std::vector<double> bypassRing_;           // latency-aligned input for MASTER BYPASS, 2 x kMaxInsertLatency
    int bypassPos_ = 0;
    bool tapTaken_ = false;
    bool extKeyNow_ = false;
    double listenMix_ = 0.0;
    // meters
    std::array<std::atomic<float>, 2> inPeak_{}, outPeak_{};
    std::array<std::atomic<float>, 2> bandGr_{};
    std::atomic<float> compGr_{0.0f}, gateGr_{0.0f};
    std::atomic<double> vu_{-60.0};
    std::atomic<bool> listening_{false};
    double vuA_ = 0.0, vuB_ = 0.0, vuCoef_ = 0.0;
};

} // namespace hem::cmatrix
