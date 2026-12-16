// HEM DepthMatrix - layered delay & reverb engine (no VST3 / GUI code, testable everywhere).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Signal flow:
//   input -> INPUT gain -> the four delays (DUAL ECHO, TRIGGER ECHO, SLAPBACK, ENSEMBLE), each on mixer strips 1-4
//   delay -> strip HP / LP -> ROUTING MATRIX: sends to PLATE, ROOM, HALL, HUGE (pre-fader) and OUTPUT (into its fader)
//   the four reverbs (feedback delay networks) -> strips 5-8 HP / LP -> faders
//   wet bus (SOLO = solo in place, MUTE silences a strip and its sends, EN off = engine skipped, 0 CPU)
//   WET / DRY (equal power) -> OUTPUT gain -> MASTER BYPASS crossfade with the untouched input
//
// Delays (2 s max, cubic interpolation, tape tone + soft saturation in the feedback, wow + flutter modulation):
//   DUAL ECHO     left tap = TIME 1, right tap = TIME 2, OFFSET moves them apart, own feedback per side
//   TRIGGER ECHO  the same echo, but its input opens only on a transient (AUTO) or while MANUAL is held (dub throws);
//                 with ENABLE off it echoes everything. AUTO fires when the short-term level jumps 6 dB over the
//                 recent level and re-arms once it falls back (steady noise and held notes never fire it)
//   SLAPBACK      one tape tap at TIME 1 (OFFSET spreads it left / right); VSO tape speed sets the tone (7.5 IPS dark
//                 + more wow, 30 IPS bright)
//   ENSEMBLE      six modulated voices around TIME 1 (5-40 ms, no SYNC), spread NARROW .. WIDE
//   SYNC          times follow the host tempo in note values
// Reverbs (8-line FDN, Hadamard feedback, three-band decay by shelving filters in every line: RT LOW < 250 Hz, RT,
//          RT HIGH > 4 kHz, PREDELAY, SIZE):
//   PLATE dense and bright, ROOM small with early reflections, HALL large with early reflections, HUGE very long and
//   slowly modulated.
//
// Real-time rules: prepare() allocates every buffer for its sample rate; process() never allocates or locks.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hem::dmatrix {

inline constexpr int kDelays = 4, kReverbs = 4, kStrips = 8, kSends = 5; // sends: 4 reverbs + OUTPUT
inline constexpr int kMaxChannels = 2;
inline constexpr double kMaxDelayMs = 2000.0, kMinDelayMs = 1.0;
inline constexpr double kMaxPredelayMs = 500.0;
inline constexpr double kMinRt = 0.1, kMaxRt = 30.0;
inline constexpr double kMinSize = 0.5, kMaxSize = 2.0;

enum DelayKind { kDualEcho = 0, kTriggerEcho, kSlapback, kEnsemble };
enum ReverbKind { kPlate = 0, kRoom, kHall, kHuge };
enum Vso { kVso7_5 = 0, kVso15, kVso30 };

// note values for SYNC, in quarter-note beats
inline constexpr int kNumDivisions = 19;
inline constexpr std::array<const char*, kNumDivisions> kDivisionNames{
    "1/64", "1/32T", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1", "2/1"};
inline constexpr std::array<double, kNumDivisions> kDivisionBeats{
    1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 3.0 / 16, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0, 4.0 / 3, 1.5, 2.0, 8.0 / 3, 3.0, 4.0, 8.0};

struct DelaySettings {
    double time1Ms = 375.0, time2Ms = 680.0;
    bool sync = false;
    int div1 = 11, div2 = 13;      // 1/4, 1/4D
    double feedback = 0.38;        // 0..1 (shown 0-100 %; the loop gain tops out at 0.95)
    double offsetMs = 0.0;         // -50..+50
    double modDepth = 0.24;        // 0..1
    double modRateHz = 0.45;       // 0.1..10
};

struct ReverbSettings {
    double predelayMs = 40.0;
    double rt = 2.4, rtLow = 1.2, rtHigh = 3.6; // seconds to fall 60 dB in each band
    double size = 1.0;                          // 0.5..2 x the type's room
};

struct StripSettings {
    double gain = 1.0;             // linear (0 = -inf)
    double hpHz = 20.0, lpHz = 20000.0;
    bool enabled = true, solo = false, mute = false;
};

struct Settings {
    std::array<DelaySettings, kDelays> delay{};
    bool trigEnable = true, trigAuto = true, trigManual = false;
    int vso = kVso15;
    double ensembleWidth = 0.52;   // 0 = narrow (mono) .. 1 = wide
    std::array<ReverbSettings, kReverbs> reverb{};
    std::array<std::array<double, kSends>, kDelays> send{}; // linear gains, [delay][plate, room, hall, huge, output]
    std::array<StripSettings, kStrips> strip{};
    double inputDb = 0.0, outputDb = 0.0;
    double wet = 0.5;              // WET / DRY 0..1
    bool bypass = false;
    double tempoBpm = 120.0;
};

double delayTimeMs(const DelaySettings& d, int tap, double bpm) noexcept; // tap 0 = TIME 1, 1 = TIME 2

// ------------------------------------------------------------------------------------------------ building blocks
struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;
    void lowpass(double hz, double fs, double q = 0.7071) noexcept;
    void highpass(double hz, double fs, double q = 0.7071) noexcept;
    void lowShelf(double hz, double fs, double gainDb) noexcept;  // RBJ shelf, slope 1
    void highShelf(double hz, double fs, double gainDb) noexcept;
    double run(double x) noexcept {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void clear() noexcept { z1 = z2 = 0.0; }
};

class DelayLine {
public:
    void allocate(std::size_t samples);
    void clear() noexcept;
    void write(float x) noexcept {
        buf_[pos_] = x;
        pos_ = pos_ + 1 == buf_.size() ? 0 : pos_ + 1;
    }
    // d samples behind the newest written sample (d >= 1), 4-point cubic (Hermite) interpolation
    float readCubic(double d) const noexcept;
    float readLinear(double d) const noexcept;
    float readInt(std::size_t d) const noexcept;
    std::size_t size() const noexcept { return buf_.size(); }
private:
    std::vector<float> buf_;
    std::size_t pos_ = 0;
};

class TapeDelay {
public:
    void prepare(double fs);
    void reset() noexcept;
    // gateIn: 0..1 how much of the input enters the loop (trigger echo)
    void process(DelayKind kind, const DelaySettings& s, int vso, double width, double bpm, double xl, double xr, double gateIn,
                 double& yl, double& yr) noexcept;
private:
    double fs_ = 48000.0;
    DelayLine l_, r_;
    double t1_ = -1.0, t2_ = -1.0;         // smoothed tap times, samples
    double phase_ = 0.0, flutter_ = 0.0, flutterLp_ = 0.0;
    std::uint32_t rng_ = 0x9E3779B9u;
    double toneL_ = 0.0, toneR_ = 0.0, hpL_ = 0.0, hpR_ = 0.0, hpXL_ = 0.0, hpXR_ = 0.0;
    double timeCoef_ = 0.0, hpR0_ = 0.0;
    std::array<double, 6> ensPhase_{};
};

class Fdn {
public:
    static constexpr int N = 8;
    void prepare(double fs, ReverbKind kind);
    void reset() noexcept;
    void process(const ReverbSettings& s, double xl, double xr, double& yl, double& yr) noexcept;
private:
    void updateGains(const ReverbSettings& s) noexcept;
    double fs_ = 48000.0;
    ReverbKind kind_ = kPlate;
    std::array<DelayLine, N> lines_;
    std::array<double, N> baseLen_{};
    std::array<double, N> len_{};             // smoothed current lengths (samples)
    std::array<double, N> gM_{};               // per-pass gain for RT (mid band)
    std::array<Biquad, N> shelfLo_{}, shelfHi_{}; // per-pass RT LOW / RT HIGH relative to RT (shelves at 250 Hz / 4 kHz)
    DelayLine preL_, preR_;
    std::array<DelayLine, 8> ap_;              // input diffusers, 4 per channel
    std::array<double, 8> apLen_{};
    double apG_ = 0.6;
    std::array<double, 6> erMs_{}, erGain_{};  // early reflections (room / hall)
    int erCount_ = 0;
    double modDepth_ = 0.0, modRate_ = 0.0, modPhase_ = 0.0;
    double lastRt_ = -1.0, lastLo_ = -1.0, lastHi_ = -1.0, lastSize_ = -1.0;
    double sizeNow_ = 1.0, outGain_ = 1.0;
};

class DepthMatrixCore {
public:
    void prepare(double sampleRate, int channels);
    void reset() noexcept;
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s) noexcept;

    float takeInputPeak(int ch) noexcept;
    float takeOutputPeak(int ch) noexcept;
    bool triggerOpen() const noexcept { return gateLamp_.load(std::memory_order_relaxed); }
    double sampleRate() const noexcept { return fs_; }
    // tests: how many engines did real work in the last block (EN off = skipped)
    int enginesRunLastBlock() const noexcept { return enginesRun_; }

private:
    double fs_ = 48000.0;
    int channels_ = 2;
    std::array<TapeDelay, kDelays> delays_;
    std::array<Fdn, kReverbs> reverbs_;
    std::array<std::array<Biquad, 2>, kStrips> hp_{}, lp_{};
    std::array<double, kStrips> hpSet_{}, lpSet_{};
    // smoothed gains
    std::array<double, kStrips> stripGain_{};
    std::array<std::array<double, kSends>, kDelays> send_{};
    double inGain_ = 1.0, outGain_ = 1.0, wet_ = 0.5, by_ = 0.0;
    bool primed_ = false;
    // trigger echo gate
    double envFast_ = 0.0, envSlow_ = 0.0, gate_ = 0.0;
    int hold_ = 0;
    bool armed_ = true;
    std::atomic<bool> gateLamp_{false};
    std::array<std::atomic<float>, 2> inPeak_{}, outPeak_{};
    int enginesRun_ = 0;
    std::array<bool, kStrips> wasActive_{};
};

} // namespace hem::dmatrix
