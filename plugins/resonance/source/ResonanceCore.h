// HEM Resonance Guard - streaming (real-time) port of CounterWave stage 4, dynamic resonance control
// (engines/clean/CleanStages.cpp resonanceGains, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// A NEW engine for a live plugin slot. The app looks at the whole song; this port keeps its two rules and runs them
// frame by frame with a look-ahead equal to the app's half-window, so every decision sees the same frames the app sees:
//
//   app (whole song, STFT 2048 / hop 512 at 48 kHz)        live port (same STFT, block real-time)
//   -----------------------------------------------------  ---------------------------------------------------------
//   pass 1: per frame, a peak 2-12 kHz that stands          same, per new frame; band set by BAND SELECT (ALL = app
//   thresholdDb above every other peak within +-1/3 oct     2-12 kHz), THRESHOLD = thresholdDb, SENSITIVITY = the 15 dB
//   and 15 dB above the local median is flagged             margin over the local median (25 .. 5 dB, 50 % = 15 dB)
//   pass 2: a bin (+-1) flagged in at least half of the     same rule over frames t-L .. t+L; L = 12 (DETECTION SMOOTH,
//   surrounding 25 frames (+-12) is ringing                 = app) or 6 (FAST). Look-ahead L frames -> latency
//                                                           N-1 + L x hop
//   cut = strength x clamp(mean excess - 3, 0, 12) dB,      same; DEPTH = strength (0 = nothing changes); SHARPNESS sets
//   half of it on each neighbour bin                        the neighbour spread (50 % = app: half on +-1 bin)
//   ~60 ms release (x0.85 per frame)                        RECOVERY 0.60 .. 0.97 per frame (50 % = 0.85, app)
//   (none)                                                  BUDGET LIMIT: no 1/3-octave band may lose more than the limit
//                                                           over 4 s, not counting the ringing peaks' own excess
//   (none)                                                  LOCK: hold the current notches (stop detecting)
//
// Output = input delayed by the latency + ISTFT(X x (g - 1)): with every gain 1 (DEPTH 0, nothing flagged) the output is
// the delayed input, bit for bit. No allocation, lock or file access in process().
#pragma once

#include "RtFft.h"

#include <array>
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hem::res {

enum class Band { All = 0, Low = 1, Mid = 2, High = 3, Wide = 4 };

struct Settings {
    double depth = 0.0;          // DEPTH 0..1 = the app's stage strength (Gentle 0.6, Deep 1.0). 0 = nothing changes
    double thresholdDb = 8.0;    // THRESHOLD: peak above every other peak within +-1/3 octave (app Gentle 8, Deep 7)
    double medianMarginDb = 15.0;// SENSITIVITY: peak above the local median (app 15 dB)
    Band band = Band::All;       // BAND SELECT: ALL 2-12 kHz (app), LOW 2-4, MID 4-8, HIGH 8-12, WIDE 0.5-16 kHz
    double widthBins = 1.0;      // SHARPNESS: neighbour spread; cut on a neighbour d bins away = cut x max(0, 1 - d/(w+1)) (app w=1)
    double release = 0.85;       // RECOVERY: per-frame release factor (app 0.85, ~60 ms)
    double budgetDb = 3.0;       // BUDGET LIMIT: largest loss of any 1/3-octave band over 4 s, beyond the peaks' own excess
    bool lock = false;           // LOCK: hold the current notches
};

class ResonanceCore {
public:
    static constexpr int kMaxHalf = 12;      // app half-window (+-12 frames)
    static constexpr int kDisplayBands = 200; // 20 Hz .. 20 kHz, log

    // Not real-time: allocates. halfWindow 6 (FAST) or 12 (SMOOTH, app).
    void prepare(double sampleRate, int channels, int halfWindow);
    void reset() noexcept;
    std::size_t latencySamples() const noexcept { return latency_; }
    int halfWindow() const noexcept { return L_; }
    std::size_t fftSize() const noexcept { return n_; }

    // Real-time. in/out may alias. listen = output only what is removed. bypass = delayed input, bit for bit.
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                 bool bypass) noexcept;

    // Meters (lock-free, any thread)
    float inputPeakDb() const noexcept { return inPeakDb_.load(std::memory_order_relaxed); }
    float reductionDb() const noexcept { return grDb_.load(std::memory_order_relaxed); }   // deepest cut now, dB >= 0
    float budgetUsed() const noexcept { return budgetUsed_.load(std::memory_order_relaxed); } // worst band loss / limit
    int resonanceCount() const noexcept { return count_.load(std::memory_order_relaxed); }  // notches deeper than 1 dB now
    std::uint64_t framesCut() const noexcept { return framesCut_.load(std::memory_order_relaxed); }

    // Display: input spectrum (dBFS) and applied gain (dB) per log band, seqlock copy (any thread).
    bool readDisplay(std::array<float, kDisplayBands>& specDb, std::array<float, kDisplayBands>& gainDb) const noexcept;

private:
    void analyzeFrame(const Settings& s) noexcept;
    void decideAndSynthesize(const Settings& s) noexcept;
    std::size_t bin(double hz) const noexcept;
    void bandBins(Band b, std::size_t& k0, std::size_t& k1) const noexcept;

    double fs_ = 48000.0;
    int ch_ = 2, L_ = kMaxHalf;
    std::size_t n_ = 2048, hop_ = 512, bins_ = 1025, latency_ = 0, ringLen_ = 0, hist_ = 25;
    rt::RtFft fft_;
    std::vector<double> win_;
    std::vector<std::vector<float>> inRing_, dryRing_;
    std::vector<std::vector<double>> corrRing_;
    std::uint64_t t_ = 0, framesSeen_ = 0;
    // frame history (ring of hist_ = 2L+1 frames)
    std::vector<std::complex<double>> spec_;   // (L+1) x ch x bins
    std::vector<float> mag_;                   // (L+1) x bins (linked magnitude, for budget/display)
    std::vector<unsigned char> flag_, isPeak_; // hist x bins
    std::vector<float> excess_;                // hist x bins
    std::vector<double> sdb_, win2_, cut_, rel_, relRaw_, held_, gain_;
    std::vector<std::size_t> peaks_;
    std::vector<std::complex<double>> buf_;
    // budget: 1/3-octave bands, 4 s sliding sums of band energy in and counted loss
    std::vector<int> band_;
    std::size_t nb_ = 0, phraseFrames_ = 0, bIdx_ = 0;
    std::vector<double> bx_, bl_, phX_, phL_, fx_, fl_, scale_;
    // meters / display
    std::atomic<float> inPeakDb_{-120.0f}, grDb_{0.0f}, budgetUsed_{0.0f};
    std::atomic<int> count_{0};
    std::atomic<std::uint64_t> framesCut_{0};
    std::atomic<std::uint32_t> dispSeq_{0};
    std::array<float, kDisplayBands> dispSpec_{}, dispGain_{};
    std::vector<int> dispBin0_, dispBin1_;
    float peakHold_ = -120.0f;
    bool wasLocked_ = false;
};

} // namespace hem::res
