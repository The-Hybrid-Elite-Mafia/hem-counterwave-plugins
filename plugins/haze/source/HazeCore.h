// HEM Haze Clean - streaming (real-time) port of CounterWave stage 2, shimmer & haze suppression
// (engines/clean/CleanStages.cpp shimmerHazeGains, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// A NEW engine for a live plugin slot. Same STFT as the app (2048 / hop 512 at 48 kHz), same per-bin rules; the
// whole-song windows become running ones:
//
//   app (whole song)                                        live port (look-ahead 10 frames = latency N-1 + 10 hop)
//   ------------------------------------------------------  ------------------------------------------------------------
//   haze floor: min over +-1 s of 150 ms-smoothed power,     min over the last 2 s (same 189-frame window, ending one
//   x2.5 (minimum statistics)                                frame after the frame being decided); x2.5 x THRESHOLD
//   steadiness: P90-P10 spread of the bin level over +-1 s,  same spread over the last 2 s, recomputed every 0.5 s per
//   every 0.5 s, interpolated                                bin, interpolated across the next 0.5 s
//   HPSS (median over +-8 frames / +-8 bins)                 same, with 8 frames of look-ahead
//   tonality, decay protection (150 ms), attack +-2 frames,  same
//   shimmer test 6-8 frames ahead                            same (inside the look-ahead)
//   3x3 dB smoothing of the gains                            SMOOTHING: FAST 1x1, NATURAL 3x3 (app), DEEP 5x5
//   ramp 2 -> 5 kHz                                          HF FOCUS: ramp f/2.5 -> f (5 kHz = app)
//   strength                                                 HAZE DEPTH (0 = nothing changes)
//   steadiness gate                                          MODE AUTO (app) / MANUAL (gate off: all near-floor energy)
//   decay 8..15 dB, attack +-2 frames                        TRANSIENT PRESERVE (50 % = app; 0 % = off; 100 % = 4..10 dB)
//   (none)                                                   MIX (share of the correction), AUTO CLEAN + BUDGET LIMIT
//
// Output = input delayed by the latency + MIX x ISTFT(X x (g - 1)); with every gain 1 the output is the delayed input,
// bit for bit. No allocation, lock or file access in process().
#pragma once

#include "RtFft.h"

#include <array>
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hem::haze {

struct Settings {
    double depth = 0.0;           // HAZE DEPTH 0..1 = the app's stage strength (Gentle 0.51, Deep 1.0). 0 = nothing changes
    double thresholdDb = 0.0;     // THRESHOLD -6..+6 dB: scales the haze-floor estimate (0 = app x2.5)
    double focusHz = 5000.0;      // HF FOCUS 4..18 kHz: top of the 2.5:1 ramp where cleaning reaches full weight (app 5 kHz)
    double transient = 0.5;       // TRANSIENT PRESERVE 0..1 (0.5 = app)
    int smoothRadius = 1;         // SMOOTHING 0 (FAST), 1 (NATURAL = app 3x3), 2 (DEEP 5x5)
    bool autoMode = true;         // MODE AUTO (steadiness gate, app) / MANUAL (gate off)
    double mix = 1.0;             // MIX 0..1: share of the correction that is applied
    bool budget = false;          // AUTO CLEAN: budget self-limit on
    double budgetDb = 3.0;        // BUDGET LIMIT 0.5..3 dB per 1/3-octave band (2-16.5 kHz) over 4 s
};

class HazeCore {
public:
    static constexpr int kLookahead = 10;     // 8 (HPSS / shimmer) + 2 (DEEP smoothing)
    static constexpr int kDisplayBands = 160;  // 1 kHz .. 20 kHz, log

    void prepare(double sampleRate, int channels); // not real-time: allocates
    void reset() noexcept;
    std::size_t latencySamples() const noexcept { return latency_; }

    // Real-time. in/out may alias. listen = output only what is removed. bypass = delayed input, bit for bit.
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                 bool bypass) noexcept;

    // Meters (lock-free, any thread)
    float inputPeakDb() const noexcept { return inPeakDb_.load(std::memory_order_relaxed); }
    float reductionDb() const noexcept { return redDb_.load(std::memory_order_relaxed); }   // 2-20 kHz level drop now, dB >= 0
    float budgetUsed() const noexcept { return budgetUsed_.load(std::memory_order_relaxed); }
    // SHIMMER INDEX: share of the cleaned band's energy (HF FOCUS range) that the shimmer rule removed over the last second
    float shimmerIndex() const noexcept { return shimmer_.load(std::memory_order_relaxed); }
    // Display: input spectrum, output spectrum, haze floor estimate (dBFS for a sine) per log band; seqlock copy.
    bool readDisplay(std::array<float, kDisplayBands>& inDb, std::array<float, kDisplayBands>& outDb,
                     std::array<float, kDisplayBands>& floorDb) const noexcept;

private:
    void analyzeFrame() noexcept;
    void rawGains(const Settings& s) noexcept;     // frame u = newest - 8
    void synthesize(const Settings& s) noexcept;   // frame t = newest - 10
    std::size_t bin(double hz) const noexcept;
    float& M(std::uint64_t f, std::size_t k) noexcept { return mag_[static_cast<std::size_t>(f % kHist) * bins_ + k]; }

    static constexpr std::size_t kHist = 256;     // frames of magnitude / level history (>= 189 + 10 + margin)
    double fs_ = 48000.0;
    int ch_ = 2;
    std::size_t n_ = 2048, hop_ = 512, bins_ = 1025, latency_ = 0, ringLen_ = 0, k0_ = 0;
    std::size_t half_ = 94, boxHalf_ = 7, tail_ = 14, step_ = 47;
    rt::RtFft fft_;
    std::vector<double> win_;
    std::vector<std::vector<float>> inRing_, dryRing_;
    std::vector<std::vector<double>> corrRing_;
    std::uint64_t t_ = 0, framesSeen_ = 0;
    std::vector<std::complex<double>> spec_;   // (kLookahead+1) x ch x bins
    std::vector<float> mag_;                   // kHist x bins
    std::vector<float> sm_;                    // kHist x bins: 150 ms box-smoothed power (centred), valid up to newest-7
    std::vector<float> ldb_;                   // kHist x bins: light-smoothed level in dB, valid up to newest-1
    std::vector<double> wide_, crack_;         // kHist: attack detector levels
    std::vector<float> g_;                     // 5 x bins ring of raw gains (frames u-4 .. u)
    std::vector<float> shim_;                  // 5 x bins ring: 1 where the shimmer rule cut
    std::vector<double> stPrev_, stNext_;      // steadiness interpolation per bin
    std::vector<std::uint64_t> stAt_;          // frame when stNext_ was computed (per bin)
    std::vector<double> scratch_, nb_;
    std::vector<double> gain_;
    std::vector<std::complex<double>> buf_;
    std::vector<float> floorDb_;               // per bin, last haze floor (display)
    // budget
    std::vector<int> band_;
    std::size_t nb_bands_ = 0, phraseFrames_ = 0, bIdx_ = 0;
    std::vector<double> bx_, bl_, phX_, phL_, fx_, fl_, scale_;
    // shimmer index (last ~1 s of frames): energy removed by the shimmer rule / energy in the cleaned band
    std::vector<double> shimE_, hfE_;
    double shimSum_ = 0.0, hfSum_ = 0.0;
    std::size_t shimPos_ = 0;
    // meters / display
    std::atomic<float> inPeakDb_{-120.0f}, redDb_{0.0f}, budgetUsed_{0.0f}, shimmer_{0.0f};
    std::atomic<std::uint32_t> dispSeq_{0};
    std::array<float, kDisplayBands> dispIn_{}, dispOut_{}, dispFloor_{};
    std::vector<int> dispBin0_, dispBin1_;
    float peakHold_ = -120.0f;
};

} // namespace hem::haze
