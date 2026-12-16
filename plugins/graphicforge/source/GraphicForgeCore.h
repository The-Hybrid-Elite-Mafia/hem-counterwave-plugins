// HEM GraphicForge - ten-band graphic equalizer engine (no VST3 / GUI code, testable everywhere).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Signal path (per channel):
//   input -> POLARITY (L / R) -> 10 peaking bands (EQ IN/OUT) -> ANALOG saturation (ON/OFF) -> OUTPUT gain
//         -> MASTER BYPASS crossfade with the untouched input -> output peak meters
//
// The bands are "matched" peaking filters (Vicanek 2016): the poles are placed by impulse invariance and the zeros are
// solved so the digital response equals the analog bell at DC, at the centre and at Nyquist. So the 16 kHz band keeps
// its shape at 44.1 kHz instead of being squeezed against Nyquist like a plain bilinear bell. A cut is the exact inverse
// of the same boost, so +x dB and -x dB mirror each other.
//
// Accurate sliders: neighbouring bells overlap, so a plain graphic EQ never lands on the dB the sliders show. Here the
// ten filter gains are solved (regularised least squares, three passes for the bells' non-linear shape, +-24 dB limits
// with an active set) so the response at the ten centre frequencies matches the sliders. Musical curves land within
// about 0.3 dB; zig-zags steeper than second-order bells can make are approximated.
//
// Real-time rules: prepare() allocates nothing either (fixed arrays); process() never allocates or locks. All bands
// at 0 dB with EQ IN, ANALOG OFF, both polarities normal and OUTPUT 0 dB returns the input bit for bit.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace hem::gforge {

inline constexpr int kBands = 10;
inline constexpr int kMaxChannels = 2;
inline constexpr std::array<double, kBands> kCentreHz{31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0};
inline constexpr double kBandRangeDb = 12.0;   // slider range +-12 dB
inline constexpr double kFilterLimitDb = 24.0; // most any single bell may be driven to by the solver
inline constexpr double kBandQ = 1.6;
inline constexpr double kOutMinDb = -18.0, kOutMaxDb = 18.0;

struct Settings {
    std::array<double, kBands> bandDb{};   // slider values, dB (-12..+12)
    bool eqIn = true;                      // EQ IN / OUT
    bool analog = false;                   // ANALOG ON / OFF
    std::array<bool, kMaxChannels> invert{}; // POLARITY left / right
    double outputDb = 0.0;                 // OUTPUT -18..+18 dB
    bool bypass = false;                   // MASTER BYPASS
};

// One second-order section, transposed direct form II in double precision.
struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    // magnitude in dB at f (Hz) for sample rate fs
    double magnitudeDb(double f, double fs) const noexcept;
};

// Matched peaking bell (analog prototype H(s) = (s^2 + s*G/Q + 1) / (s^2 + s/Q + 1)).
Biquad designPeak(double centreHz, double fs, double q, double gainDb) noexcept;

// Solves the ten filter gains (dB) that make the cascade's response at the centre frequencies equal the slider values.
std::array<double, kBands> solveBandGains(const std::array<double, kBands>& sliderDb, double fs) noexcept;

// Response of the whole EQ (the ten bells at the given filter gains) at f, in dB.
double cascadeDb(const std::array<double, kBands>& filterDb, double f, double fs) noexcept;

// ANALOG stage: biased tanh with first-order antiderivative anti-aliasing (ADAA). Unity slope at zero, -1.2 dB at a
// 0 dBFS peak, mostly 2nd and 3rd harmonics. Static curve exposed for the tests.
double analogCurve(double x) noexcept;
double analogAntiderivative(double x) noexcept;

class GraphicForgeCore {
public:
    void prepare(double sampleRate, int channels) noexcept;
    void reset() noexcept;
    // in / out may be the same buffers. frames any size.
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s) noexcept;

    // meters (audio thread writes, any thread reads)
    float takeBlockPeak(int ch) noexcept;          // highest |output| since the last call, linear
    float heldPeakDb() const noexcept;             // highest output peak since resetHold(), dBFS (-120 = none)
    bool clipped(int ch) const noexcept;           // output went over 0 dBFS since resetClip()
    void resetHold() noexcept;
    void resetClip() noexcept;

    // what the bells are set to right now (after smoothing and solving)
    const std::array<double, kBands>& filterGainsDb() const noexcept { return filterDb_; }
    double sampleRate() const noexcept { return fs_; }

private:
    void updateFilters() noexcept;

    double fs_ = 48000.0;
    int channels_ = 2;
    std::array<Biquad, kBands> bq_{};
    std::array<std::array<double, 2>, kBands * kMaxChannels> z_{}; // filter state per band per channel
    std::array<double, kBands> smoothDb_{};                        // smoothed slider values
    std::array<double, kBands> solvedFor_{};                       // slider values the bells were solved for
    std::array<double, kBands> filterDb_{};
    bool filtersFlat_ = true;
    bool primed_ = false;
    // ramps (0..1 or gain), per sample
    double eqMix_ = 1.0, anMix_ = 0.0, byMix_ = 0.0, outGain_ = 1.0;
    std::array<double, kMaxChannels> pol_{1.0, 1.0};
    double rampStep_ = 1.0 / 480.0, smoothCoef_ = 0.0, gainCoef_ = 0.0;
    // analog stage state (ADAA previous input, DC blocker)
    std::array<double, kMaxChannels> anPrev_{}, dcX_{}, dcY_{};
    double dcR_ = 0.9993;
    int sinceSolve_ = 0;
    // meters
    std::array<std::atomic<float>, kMaxChannels> blockPeak_{};
    std::atomic<float> held_{0.0f};
    std::array<std::atomic<bool>, kMaxChannels> clip_{};
};

} // namespace hem::gforge
