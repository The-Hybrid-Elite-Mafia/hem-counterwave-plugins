// HEM Sibilance Zero - streaming (real-time) port of the CounterWave shaped sibilance stage (engines/clean stage 3).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// A NEW engine, built for a live plugin slot. It follows the app stage (CleanStages.cpp sibilanceGains, v1.1.1) step by
// step, but every whole-song look is replaced by a causal one plus a short look-ahead:
//
//   app (whole song)                                  live port (this file)
//   ------------------------------------------------  -------------------------------------------------------------
//   STFT N = 2048 @ 48 kHz, hop N/4, periodic Hann    same framing, same window, same bins
//   magnitude = mean of the channels (linked)         same
//   HPSS harmonic = median over +-8 frames            median over the last 17 frames (causal)
//   HPSS percussive = median over +-8 bins            same (it only looks across frequency)
//   band level vs running median of +-64 frames       median of the 128 frames ending at the look-ahead edge
//   voice present: max voicing +-8 frames             max over [f-8, f+L]  (L = look-ahead frames)
//   loudest low-mid level in the file                 loudest so far
//   event >= 5 frames, 4-frame plateau, no attack     judged on the frames that can be seen (f-.. to f+L)
//   fast attack (1 frame look-ahead), 0.8 release     same (release adjustable: SPEED)
//   shaped: usual level = mean dB over +-64 frames    mean dB of the 128 frames ending at the look-ahead edge
//   budget: song 0.6 dB / phrase 2.4 dB per band      phrase: the last 4 s; song: the last 30 s (causal)
//
// Output = input delayed by the latency + ISTFT( X * (g - 1) ). Where every gain is 1 (RANGE 0, silence, no
// sibilant) the correction is exactly zero, so the output is the delayed input bit for bit. Latency
// = N - 1 + L * hop samples, reported to the host.
#pragma once

#include "RtFft.h"

#include <array>
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hem::sib {

struct Settings {
    double thresholdDb = 6.0;     // THRESHOLD: band level above its running median before it counts (app default 6)
    double rangeDb = 0.0;         // RANGE: largest cut (app Gentle: 6 dB). 0 = nothing changes (default load)
    double ratio = 0.5;           // cut = ratio x excess (app v1.0.1)
    double freqLoHz = 4500.0;     // FREQUENCY: lower edge of the sibilance band (app: 4.5 kHz, taper from 4 kHz)
    double shape = 0.0;           // SHAPE: 0 = narrow (shaped: only the burst above each bin's usual level), 1 = shelf
    double release = 0.8;         // SPEED: per-frame release factor (app 0.8, ~50 ms)
    bool voiceGate = true;        // VOICE GATE: a voice must be present nearby (app behaviour)
    bool budget = true;           // AUTO: Correction Budget self-limit on
    double phraseLimitDb = 2.4;   // BUDGET LIMIT: largest loss of any 4-16.5 kHz band in a 4 s phrase (app 2.4)
    double songLimitDb = 0.6;     // largest loss over the last 30 s (app: whole song 0.6) = phraseLimit / 4
    double burstCreditDb = 0.0;   // BURST CREDIT: extra loss allowed where a band really is full of bursts (app Gentle 0, Deep 2)
};

class SibilanceCore {
public:
    static constexpr int kMaxLookahead = 6;

    // Not real-time: allocates. lookaheadFrames 1..6.
    void prepare(double sampleRate, int channels, int lookaheadFrames);
    void reset() noexcept;
    std::size_t latencySamples() const noexcept { return latency_; }
    std::size_t fftSize() const noexcept { return n_; }
    std::size_t hop() const noexcept { return hop_; }
    int lookahead() const noexcept { return L_; }

    // Real-time. in/out may alias. listen = output only what is removed (delayed). bypass = delayed input, bit for bit.
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                 bool bypass) noexcept;

    // Meters (lock-free, read from any thread)
    float inputPeakDb() const noexcept { return inPeakDb_.load(std::memory_order_relaxed); }
    float reductionDb() const noexcept { return grDb_.load(std::memory_order_relaxed); }
    float budgetUsed() const noexcept { return budgetUsed_.load(std::memory_order_relaxed); } // worst band loss / limit
    std::uint64_t framesCut() const noexcept { return framesCut_.load(std::memory_order_relaxed); }

    // Display: input spectrum and applied gain, 0..bins-1, copied with a seqlock (UI thread may read any time).
    static constexpr int kDisplayBands = 128;
    bool readDisplay(std::array<float, kDisplayBands>& specDb, std::array<float, kDisplayBands>& gainDb) const noexcept;

private:
    void analyzeFrame() noexcept;     // newest frame: spectrum + features
    void harmonicFeatures(std::uint64_t h, std::uint64_t newest) noexcept;
    void decideAndSynthesize() noexcept; // frame f = newest - L: gains, budget, correction
    std::size_t bin(double hz) const noexcept;
    double& usualAt(std::size_t ringFrame, std::size_t k) noexcept { return usualDb_[ringFrame * nbBand_ + (k - a_)]; }

    // format
    double fs_ = 48000.0;
    int ch_ = 2, L_ = kMaxLookahead;
    std::size_t n_ = 2048, hop_ = 512, bins_ = 1025, latency_ = 0;
    rt::RtFft fft_;
    std::vector<double> win_;
    // input history (per channel, ring of n_) and dry delay line (per channel, ring of latency_+1)
    std::vector<std::vector<float>> inRing_, dryRing_;
    std::vector<std::vector<double>> corrRing_; // correction accumulator (per channel), same length as dry ring
    std::size_t ringLen_ = 0;
    std::uint64_t t_ = 0;          // samples processed
    std::uint64_t framesSeen_ = 0; // frames analysed
    std::size_t sinceHop_ = 0;
    // frame history
    static constexpr std::size_t kHist = 160;           // frames of magnitude history (>= 128 + look-ahead + 17)
    std::vector<float> mag_;                            // kHist x bins_ (linked magnitude)
    std::vector<std::complex<double>> spec_;            // (kMaxLookahead+1) x channels x bins_ (complex spectra to resynthesise)
    std::vector<double> edb_, harm_, voiced_, vlev_;    // per frame (kHist ring)
    std::vector<unsigned char> onset_;
    std::vector<double> wideDb_, crackDb_;
    std::vector<double> usualDb_;                       // kHist x band bins: per-bin dB (for the usual-level mean)
    std::vector<double> usualSum_;                      // running sum of the last 128 frames' dB per band bin
    std::size_t nbBand_ = 0;
    double vMax_ = -400.0;
    std::vector<double> cutRaw_;                        // per frame (kHist ring): candidate cut before event rules
    double smooth_ = 0.0;                               // attack/release state
    // bins
    std::size_t a_ = 0, b_ = 0, s0_ = 0, s1_ = 0, v0_ = 0, v1_ = 0, w0_ = 0, w1_ = 0, c0_ = 0, c1_ = 0, p0_ = 0, p1_ = 0;
    // scratch (pre-sized)
    std::vector<std::complex<double>> buf_;
    std::vector<double> gain_, scratch_, H_, P_;
    std::vector<float> med_;
    // budget (1/3-octave bands 4-16.5 kHz)
    std::vector<int> band_;
    std::size_t nb_ = 0, phraseFrames_ = 0, songFrames_ = 0;
    std::vector<double> bx_, by_, bbu_;                 // ring of per-frame band energies in / out / burst ((songFrames_ x (nb_+1))
    std::vector<double> phX_, phY_, phB_, soX_, soY_, soB_; // running window sums (entry nb_ = whole top end)
    std::size_t bIdx_ = 0, bCount_ = 0;
    std::vector<double> fx_, fy_, fb_;                  // this frame's band energies (in, out, burst)
    Settings last_{};
    // meters / display
    std::atomic<float> inPeakDb_{-120.0f}, grDb_{0.0f}, budgetUsed_{0.0f};
    std::atomic<std::uint64_t> framesCut_{0};
    std::atomic<std::uint32_t> dispSeq_{0};
    std::array<float, kDisplayBands> dispSpec_{}, dispGain_{};
    std::vector<int> dispBin0_, dispBin1_;
    float peakHold_ = -120.0f;
};

} // namespace hem::sib
