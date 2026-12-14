// HEM Analysis Meters - read-only analysis panel built on the CounterWave app's own analysers, unchanged
// (core/analysis/SongAnalyzer, core/preservation/MusicalDna, core/budget/CorrectionBudget, engines/declip detector,
// hem-counterwave v1.1.1, commit 959786ce47580b7754ade305e522a476a7091723).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// The plugin never changes the sound unless asked: by default the output is the input, bit for bit, with no latency.
//
//   audio thread (no allocation, no lock, no file access)
//     - sample peak and 300 ms RMS, the BS.1770-4 K-weighted 100 ms bins (the app's integratedLoudness() bins, same
//       filters, same bin length, aligned to the stream start or the last RESET), momentary / 1 s / short-term loudness
//     - with the untouched original on the side-chain input: the residual (processed - original) level
//     - copies of the input and the side-chain into 30 s capture rings
//     - output: the input; REF TONE BALANCE crossfades to the original (A/B); MONITOR plays the residual
//   worker thread (every 8 s of new audio, on the last 8 s)
//     - ARTIFACT MAP: 1/3-octave spectrogram (MusicalDna features) with the app's click detector (analyzeSong) and
//       hard-clip detector (cw::declip::analyzeClipping) marked where they fire
//     - MUSICAL DNA: the app's MusicalDna analysis of the original, verdict on the processed audio (worst criterion as a
//       share of its limit); without an original: the DNA summary of the input (tempo, voiced share, loudness range,
//       stereo correlation)
//     - CORRECTION BUDGET: the app's CorrectionBudget of the processed audio against the original; the band item's
//       limit is BUDGET TARGET (app Normal 1.0 dB)
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hem::analysis {

enum class MeterScale { Vu = 0, Lufs, Peak, K14 };
enum class TimeWindow { Slow = 0, Fast, Integrated, Momentary }; // short-term 3 s, 1 s, gated since RESET, 400 ms

struct Settings {
    double refBalance = 0.0; // REF TONE BALANCE 0..1: 0 = the input (processed), 1 = the side-chain original
    bool monitor = false;    // MONITOR (RESIDUAL ONLY): processed - original
};

// Measured live values (any non-audio thread).
struct Live {
    double peakDb = -120.0, rmsDb = -120.0;              // sample peak (hold, 20 dB/s fall) and 300 ms RMS, dBFS
    double momentaryLufs = -70.0, fastLufs = -70.0, shortLufs = -70.0, integratedLufs = -70.0;
    double crestDb = 0.0;                                // peak - RMS over the last 3 s
    double residualDb = -120.0;                          // residual RMS re the original's RMS, 300 ms (needs the original)
    bool original = false;                               // a non-silent side-chain is connected
    double seconds = 0.0;                                // audio measured since RESET
    // unweighted RMS (channel average) and sample peak over each TIME WINDOW, indexed by TimeWindow:
    // SLOW 3 s, FAST 1 s, INTEGRATED = everything since RESET, MOMENTARY 400 ms (dBFS)
    std::array<double, 4> rmsWinDb{-120.0, -120.0, -120.0, -120.0};
    std::array<double, 4> peakWinDb{-120.0, -120.0, -120.0, -120.0};
};

// The value METER SCALE x TIME WINDOW selects, in the scale's own unit:
//   VU    = RMS + 18 dB (0 VU = -18 dBFS RMS), LUFS = BS.1770 loudness (momentary / 1 s / short-term / integrated),
//   PEAK  = sample peak dBFS, K-14 = RMS + 14 dB (0 = -14 dBFS RMS)
struct Reading {
    double value = 0.0;
    double lo = 0.0, hi = 0.0; // needle range
    const char* unit = "";
};
Reading reading(const Live& L, MeterScale scale, TimeWindow window) noexcept;

struct Snapshot {
    bool valid = false;
    int count = 0;              // analyses run since RESET
    double windowSec = 0.0, endSec = 0.0;
    bool hasOriginal = false;
    // artifact map: mapCols x bands, dB (input), time left to right; click / clip times (seconds into the window)
    int mapCols = 0, bands = 0;
    std::vector<float> bandHz, mapDb;
    std::vector<float> clickSec, clipSec;
    std::size_t clicks = 0, clipRuns = 0, clipSamples = 0;
    // long-term 1/3-octave spectra (dB re full scale per band)
    std::vector<float> specMain, specOrig, specResidual;
    // musical DNA
    bool dnaJudged = false, dnaPass = true;
    double dnaWorstRatio = 0.0;
    std::string dnaWorst;
    double tempoBpm = 0.0, voicedShare = 0.0, rangeLu = 0.0, stereoCorr = 1.0;
    // correction budget (band item kept apart so BUDGET TARGET applies at once)
    bool budgetJudged = false;
    double budgetOtherSpent = 0.0;  // worst spent over every item except "band"
    std::string budgetOtherWorst;
    double bandDb = 0.0;            // measured worst 1/3-octave band change, whole window, dB
    std::string text;               // one-line summary or the reason nothing was judged
};

class AnalysisCore {
public:
    static constexpr double kCaptureSec = 30.0;
    static constexpr double kWindowSec = 8.0;
    static constexpr int kMapCols = 160;

    AnalysisCore();
    ~AnalysisCore();
    AnalysisCore(const AnalysisCore&) = delete;
    AnalysisCore& operator=(const AnalysisCore&) = delete;

    void prepare(double sampleRate, int channels); // not real-time: allocates, starts the worker
    void shutdown();                               // stops the worker
    void reset() noexcept;                         // RESET MAX / HOLD (real-time safe: requests; the audio thread applies it)

    // Real-time. side may be null (no side-chain bus) or have 0 channels. bypass = output the input, measure nothing.
    void process(const float* const* in, int inChannels, const float* const* side, int sideChannels, float* const* out,
                 int outChannels, int frames, const Settings& s, bool bypass) noexcept;

    Live live() const;             // non-audio threads
    Snapshot snapshot() const;     // non-audio threads (copy under the result mutex)
    bool analyzeNow();             // tests / snapshot tool: run one analysis now on the calling thread (worker idle)
    double sampleRate() const noexcept { return fs_; }

private:
    void workerLoop();
    bool runAnalysis();
    void applyReset() noexcept;

    double fs_ = 48000.0;
    int ch_ = 2;
    std::size_t ring_ = 0, binLen_ = 4800;
    std::vector<std::vector<float>> capMain_, capSide_;
    std::atomic<std::uint64_t> written_{0};         // samples written since RESET
    std::atomic<std::uint64_t> sideLastActive_{0};  // sample index of the last non-silent side-chain block (+1)
    // K-weighting (app coefficients), per channel state
    std::array<double, 5> shelf_{}, hp_{};
    std::vector<std::array<double, 8>> kState_;      // x1 x2 y1 y2 for shelf then hp
    std::vector<double> binAcc_;                    // per channel running sum of squares in the current bin
    std::size_t binPos_ = 0;
    std::vector<double> bins_;                      // K-weighted mean-square bins since RESET (2 h)
    std::atomic<std::size_t> binCount_{0};
    std::vector<double> rmsBins_, peakBins_;        // unweighted mean square (channel average) and peak per bin, ring of 30
    double rmsAcc_ = 0.0, peakAcc_ = 0.0, resAcc_ = 0.0, origAcc_ = 0.0;
    std::array<double, 3> resBins_{}, origBins_{};
    std::size_t resPos_ = 0;
    double peakHold_ = 0.0;
    std::atomic<float> peakHoldDb_{-120.0f}, residualDb_{-120.0f};
    std::atomic<bool> resetRequested_{false};
    // worker
    std::thread worker_;
    std::atomic<bool> stop_{false}, running_{false};
    std::uint64_t lastAnalyzedAt_ = 0;
    mutable std::mutex mtx_;
    Snapshot snap_;
    int count_ = 0;
};

} // namespace hem::analysis
