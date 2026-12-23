// HEM Hum Null - streaming (real-time) port of the CounterWave hum engine (engines/hum, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// A NEW engine for a live plugin slot. The app finds steady lines over the whole song (10 s FFTs, phase
// steadiness, hum families) and subtracts each one with a least-squares fit of amplitude and phase over 8 s windows
// (subtractLocked). The live port keeps the idea - model the hum as phase-locked sinusoids and subtract the model -
// but every whole-song step becomes a running one:
//
//   app (whole song)                                   live port (this file)
//   -------------------------------------------------  ------------------------------------------------------------
//   hum family 40-70 Hz found by 10 s FFT line search   BASE FREQ 50 / 60 Hz, or AUTO: running lock-in probes on the
//                                                      50 and 60 Hz families (harmonics 1-4) pick the steadier one
//   fundamental searched +-0.1 Hz per 8 s window        MODE TRACKING: phase-locked loop on harmonics 1-3, range set
//                                                      by BANDWIDTH, speed by DYNAMIC ADAPTATION
//   amplitude/phase: weighted least squares, 8 s        adaptive (LMS) estimate of each harmonic's amplitude/phase from
//                                                      the residual, averaging time = DECAY / SMOOTH (0.25 to 8 s)
//   only confirmed steady lines are removed            each harmonic is gated by its phase steadiness (app: >= 0.6),
//   (phase steadiness >= 0.6, presence, isolation)     measured as |long-term phasor| / mean |short-term phasor|
//   lone steady tones (whine) subtracted one by one     WHINE FILTER: one extra tracked tone at the knob frequency
//   (whole song seen: a bass note rests or stops)      HumGuard: only what has stayed unbroken and level for 10 s is taken
//   strength                                          HUM DEPTH (0 % = output is the input, bit for bit)
//
// Latency: 0 samples (the model is causal). No allocation, lock or file access in process().
#pragma once

#include "engines/hum/HumGuard.h"

#include <array>
#include <atomic>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hem::hum {

enum class Base { Hz50 = 0, Hz60 = 1, Auto = 2 };

struct Settings {
    Base base = Base::Auto;
    double depth = 0.0;          // HUM DEPTH 0..1 (default 0: nothing changes)
    int harmonics = 8;           // HARMONICS 1..16
    double whineHz = 0.0;        // WHINE FILTER: 0 = off, else 1 kHz .. 20 kHz
    double rangeHz = 0.2;        // BANDWIDTH: tracking range of the fundamental, +-0.05 .. +-1 Hz
    double smoothSec = 4.0;      // DECAY / SMOOTH: averaging time of the amplitude/phase model, 0.25 .. 8 s
    double adaptation = 0.5;     // DYNAMIC ADAPTATION 0..1: speed of the frequency lock (0 = frequency held)
    bool tracking = true;        // MODE: false = FIXED (frequency held at the base), true = TRACKING
    bool nullLock = false;       // NULL LOCK: freeze the learned model (keeps subtracting it; for loud passages)
    double minSteadiness = 0.6;  // app HumConfig::minSteadiness (lowest three members and the whine)
    double memberSteadiness = 0.7; // higher members (app: 0.9 for members without a clear line of their own)
};

class HumCore {
public:
    static constexpr int kMaxHarmonics = 16;
    static constexpr int kMaxChannels = 8;
    static constexpr int kSpecPoints = 16384; // display ring (mono), read by the UI thread

    // Not real-time: allocates.
    void prepare(double sampleRate, int channels);
    void reset() noexcept;

    // Real-time. in/out may alias. listen = output only what is removed. bypass = input, bit for bit.
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                 bool bypass) noexcept;

    // Meters / state (lock-free, any thread)
    float inputPeakDb() const noexcept { return inPeakDb_.load(std::memory_order_relaxed); }
    float reductionDb() const noexcept { return reductionDb_.load(std::memory_order_relaxed); } // removed re input, dB (<= 0)
    float fundamentalHz() const noexcept { return f0Out_.load(std::memory_order_relaxed); }    // 0 = no family yet (AUTO)
    float whineDb() const noexcept { return whineDb_.load(std::memory_order_relaxed); }         // level of the locked whine, dBFS
    float whineHzNow() const noexcept { return whineHzOut_.load(std::memory_order_relaxed); }
    int lockedHarmonics() const noexcept { return locked_.load(std::memory_order_relaxed); }
    float harmonicDb(int h) const noexcept { return harmDb_[static_cast<std::size_t>(h)].load(std::memory_order_relaxed); } // 1..16
    // What the guard says about the low tone: it is still listening, it is hum, or it moves like a bass note.
    enum class Low { Listening = 0, Hum = 1, Bass = 2 };
    Low lowTone() const noexcept { return static_cast<Low>(low_.load(std::memory_order_relaxed)); }
    bool harmonicGated(int h) const noexcept { return harmOn_[static_cast<std::size_t>(h)].load(std::memory_order_relaxed); }

    // Copies the latest input and output samples (mono mix) for the display; any thread.
    void readScope(std::vector<float>& in, std::vector<float>& out) const;
    double sampleRate() const noexcept { return fs_; }

private:
    struct Osc {                  // phase accumulator for one family / tone
        double phase = 0.0;       // radians, wrapped
        double freq = 0.0;        // Hz, current (tracked)
    };
    void updateLock(const Settings& s, double dtSec) noexcept;
    void updateAuto(double dtSec) noexcept;

    double fs_ = 48000.0;
    int ch_ = 2;
    Osc fam_{}, whine_{};
    double nominal_ = 0.0;        // base frequency in use (50 / 60), 0 = none yet
    Base lastBase_ = Base::Auto;
    double lastWhineKnob_ = 0.0;
    // per channel x harmonic: adaptive model C (x ~ Re(C e^{i h phi})), long and short averages of the input demod
    std::vector<std::complex<double>> model_, longAvg_, shortAvg_;
    std::vector<double> magAvg_;          // running mean of |shortAvg|
    std::array<double, kMaxHarmonics + 2> gate_{};    // steadiness gate target per harmonic (index 1..16, 17 = whine)
    std::array<double, kMaxHarmonics + 2> gateCur_{}; // gate as applied (ramps to the target within 10 ms)
    std::array<double, kMaxHarmonics + 2> steady_{};  // steadiness (channel-linked)
    std::array<std::complex<double>, kMaxHarmonics + 2> prevPh_{}; // for the frequency lock
    // AUTO probes: 50 and 60 Hz families, harmonics 1..4, on the mono input
    struct Probe { double phase = 0.0; std::array<std::complex<double>, 5> lg{}, sh{}; std::array<double, 5> mag{}; };
    std::array<Probe, 2> probe_{};
    double autoTime_ = 0.0;
    bool familyOn_ = false;
    int autoChoice_ = -1;
    // hum or bass: one guard per mains family (50 / 60 Hz); both listen in AUTO
    std::array<HumGuard, 2> guard_{};
    std::array<double, kMaxHarmonics + 2> allow_{}, allowCur_{}; // 0 = left alone, 1 = may be taken out
    // housekeeping
    int ctlCounter_ = 0;
    int ctlEvery_ = 480;
    double inEnergy_ = 0.0, remEnergy_ = 0.0;
    float peakHold_ = -120.0f;
    // display ring
    std::vector<std::atomic<float>> scopeIn_, scopeOut_;
    std::atomic<std::uint32_t> scopePos_{0};
    // meters
    std::atomic<float> inPeakDb_{-120.0f}, reductionDb_{-120.0f}, f0Out_{0.0f}, whineDb_{-120.0f}, whineHzOut_{0.0f};
    std::atomic<int> locked_{0}, low_{0};
    std::array<std::atomic<float>, kMaxHarmonics + 1> harmDb_{};
    std::array<std::atomic<bool>, kMaxHarmonics + 1> harmOn_{};
};

} // namespace hem::hum
