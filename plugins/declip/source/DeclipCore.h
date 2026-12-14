// HEM Declip Live - low-latency (real-time) port of CounterWave stage 5b, conservative declip
// (engines/clean/CleanStages.cpp declipRuns + engines/declick/ArInterpolators.cpp LSAR, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// A NEW engine for a live plugin slot, the "lighter declip" of the plugin spec. The app's A-SPADE declipper
// (cw.declip) works on 1024-sample blocks with up to 500 iterations each and needs the whole song; this port uses the
// app's stage 5b method instead, run by run, as the samples stream in:
//
//   app (whole file)                                         live port (latency = 2 ms + 513 samples, 12.7 ms at 48 kHz)
//   -------------------------------------------------------  ------------------------------------------------------------
//   clip level = 99.9 % of the file's peak, only when that   AUTO THRESH: 99.9 % of the running peak (last 10 s), only when
//   peak >= 0.98 full scale                                  that peak >= 0.98 full scale; or CLIP THRESHOLD (-12..0 dBFS)
//   runs of >= 3 samples at or above the level, one sign     same; REPAIR CURVE HARD (app) / LINEAR 99 % / SOFT 97 % of the
//                                                            level also counts rounded (soft-clipped) tops
//   runs longer than 2 ms are left alone                     same
//   LSAR reconstruction, Burg AR order 32, 512 clean         same, from the original samples (every clipped run masked out
//   context samples each side                                of the context), order = HF RESTORE (6 = 32, app)
//   estimate kept >= the clip level, <= 4 x the level        same; PUNCH / TRANSIENT sets the upper bound 1x..4x (100 % = app)
//   strength 1.0                                             DRY / WET MIX (100 % = app)
//   (none)                                                   BUDGET LIMIT: the repairs may raise the level over the last 4 s by
//                                                            at most this many dB; OUTPUT TRIM; DELTA LISTEN; PEAK LOCK
//
// Only samples inside repaired runs ever change; every other sample is the input, delayed, bit for bit. No allocation,
// lock or file access in process().
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hem::declip {

struct Settings {
    double mix = 0.0;          // DRY / WET MIX 0..1 = the app's strength (1.0). 0 = nothing changes
    bool autoThresh = true;    // AUTO THRESH (app rule) / manual CLIP THRESHOLD
    double thresholdDb = 0.0;  // CLIP THRESHOLD -12..0 dBFS (manual)
    int curve = 2;             // REPAIR CURVE 0 SOFT (97 % of the level), 1 LINEAR (99 %), 2 HARD (100 %, app)
    double punch = 1.0;        // PUNCH / TRANSIENT 0..1: restored peaks bounded at 1x .. 4x the clip level (1 = app 4x)
    int arOrder = 32;          // HF RESTORE: AR model order 8..48 (32 = app)
    double trimDb = 0.0;       // OUTPUT TRIM -12..+12 dB
    double budgetDb = 3.0;     // BUDGET LIMIT 0.5..3 dB
    bool lock = false;         // PEAK LOCK: hold the clip level found so far
};

inline double curveFactor(int curve) noexcept { return curve <= 0 ? 0.97 : curve == 1 ? 0.99 : 1.0; }

class DeclipCore {
public:
    static constexpr std::size_t kContext = 512;    // clean context samples each side (app)
    static constexpr int kMaxOrder = 48;
    static constexpr int kScopeLen = 480;          // samples shown on the screen around the latest repaired run

    void prepare(double sampleRate, int channels); // not real-time: allocates
    void reset() noexcept;
    std::size_t latencySamples() const noexcept { return latency_; }
    std::size_t maxRun() const noexcept { return maxRun_; }

    // Real-time. in/out may alias. listen = output only the change (repaired - input). bypass = delayed input, bit for bit.
    void process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                 bool bypass) noexcept;

    // Meters (lock-free, any thread)
    float inputPeakDb() const noexcept { return inPeakDb_.load(std::memory_order_relaxed); }
    float outputPeakDb() const noexcept { return outPeakDb_.load(std::memory_order_relaxed); }
    float repairDb() const noexcept { return repairDb_.load(std::memory_order_relaxed); }     // tallest restored peak above the level, last 0.3 s
    float budgetUsed() const noexcept { return budgetUsed_.load(std::memory_order_relaxed); } // level rise over 4 s / BUDGET LIMIT
    float clipLevelDb() const noexcept { return levelDb_.load(std::memory_order_relaxed); }   // detection level in use (-120 = none)
    float runsPerSecond() const noexcept { return runsPerSec_.load(std::memory_order_relaxed); }
    std::uint64_t runsRepaired() const noexcept { return runsTotal_.load(std::memory_order_relaxed); }

    // Scope: the input and the repaired output around the latest repaired run (seqlock copy). level = clip level used.
    bool readScope(std::array<float, kScopeLen>& input, std::array<float, kScopeLen>& output, float& level, float& threshold) const noexcept;

private:
    struct Run {
        std::uint64_t start = 0;
        std::uint32_t length = 0;
        double sign = 1.0, level = 0.0, threshold = 0.0;
    };
    struct Chan {
        std::vector<double> orig, rep;
        std::vector<unsigned char> mask;
        std::vector<Run> queue;
        std::size_t qHead = 0, qCount = 0;
        bool active = false, tooLong = false;
        Run cur;
        double level = 0.0;          // clip level now (AUTO: 0.999 x running peak)
        std::array<double, 100> peakBuckets{};
        std::size_t peakPos = 0;
        double peakRest = 0.0;       // max of the other 99 buckets
    };
    void detect(Chan& c, std::uint64_t n, double x, const Settings& s) noexcept;
    void repair(Chan& c, const Run& r, const Settings& s) noexcept;
    bool lsar(const Chan& c, const Run& r, int order) noexcept; // fills est_ (length r.length)
    std::size_t idx(std::uint64_t n) const noexcept { return static_cast<std::size_t>(n & mask_); }

    double fs_ = 48000.0;
    int ch_ = 2;
    std::size_t maxRun_ = 96, latency_ = 609, ring_ = 4096;
    std::uint64_t mask_ = 4095, n_ = 0;
    std::size_t bucketLen_ = 4800, bucketPos_ = 0;
    std::vector<Chan> chans_;
    // LSAR work (sized in prepare)
    std::vector<double> lin_, f_, b_, a_, tmp_, ra_, R_, W_, rhs_, est_;
    std::vector<std::size_t> segOff_, segLen_;
    // budget: 40 buckets of 100 ms
    std::array<double, 40> eIn_{}, eAdd_{};
    double eInSum_ = 0.0, eAddSum_ = 0.0;
    std::size_t bIdx_ = 0;
    // meters
    double repPk_ = 0.0;
    std::array<std::uint32_t, 10> runBuckets_{};
    std::size_t runPos_ = 0;
    std::uint32_t runsNow_ = 0;
    std::atomic<float> inPeakDb_{-120.0f}, outPeakDb_{-120.0f}, repairDb_{0.0f}, budgetUsed_{0.0f}, levelDb_{-120.0f}, runsPerSec_{0.0f};
    std::atomic<std::uint64_t> runsTotal_{0};
    float inHold_ = -120.0f, outHold_ = -120.0f, repHold_ = 0.0f;
    // scope
    std::atomic<std::uint32_t> scopeSeq_{0};
    std::array<float, kScopeLen> scopeIn_{}, scopeOut_{};
    float scopeLevel_ = 0.0f, scopeThr_ = 0.0f;
    std::uint64_t lastScope_ = 0;
    bool scopeValid_ = false;
    // a repaired run waiting to be pictured once every run around it has been repaired too
    bool scopePending_ = false;
    std::uint64_t scopeFrom_ = 0;
    int scopeChan_ = 0;
    float scopePendLevel_ = 0.0f, scopePendThr_ = 0.0f;
    void captureScope() noexcept;
};

} // namespace hem::declip
