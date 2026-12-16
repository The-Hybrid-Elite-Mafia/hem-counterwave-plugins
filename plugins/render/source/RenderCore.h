// HEM CounterWave Render - capture-then-render core (no VST3, no GUI; fully testable on its own).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// How it works
//   1. CAPTURE  The audio thread copies the incoming audio into buffers that were allocated in prepare().
//               It records while the host transport plays, from the first block it sees, and stops by itself
//               when the transport jumps (loop / stop / seek) or the buffer is full.
//   2. ANALYZE  A worker thread runs the real CounterWave Continuum scan (core/continuum, unchanged) on the
//               captured clip. Nothing is changed. The result is a plan: one action per engine that found something.
//   3. RENDER   The user approves the plan (pressing RENDER is the approval). The worker runs
//               continuum::execute on the whole clip: the unchanged engines, the Musical DNA guard and the
//               Correction Budget. The restored clip is stored in a second pre-allocated buffer.
//   4. PLAY     While the host plays inside the captured clip's time range, the audio thread outputs the restored
//               clip (or, with MONITOR = REMOVED, the difference restored - original) instead of the live input.
//               Outside that range the input passes through untouched.
//
// Real-time rules: process-side calls (captureBlock / playBlock) never allocate, never lock and never touch files.
// Every buffer is sized in prepare(). The worker only touches the buffers when the audio thread cannot.
#pragma once

#include "core/continuum/Continuum.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hem::render {

// Engine slots the Render plugin drives (spec: Gentle / Deep auto-chain, declick, declip, denoise, Hum Null).
enum Slot : int { kSlotDeclick = 0, kSlotDeclip, kSlotDenoise, kSlotHum, kSlotSpectral, kSlotSpace, kSlotCount };
const char* slotId(int slot) noexcept; // Continuum slot id ("declick", ...)

enum class State : int {
    Empty = 0,      // nothing captured
    Armed,          // waiting for the host to play
    Capturing,      // recording the incoming audio
    Captured,       // clip held, not analysed yet
    Analyzing,      // worker running the Continuum scan
    PlanReady,      // plan shown, waiting for RENDER (approval)
    Rendering,      // worker running the approved plan
    Rendered,       // restored clip ready, played back in the clip's time range
    Failed          // last job failed; message in status()
};
const char* toString(State s) noexcept;

struct Settings {
    double depth = 0.0;                         // master strength 0..1 (RESTORATION DEPTH); 0 = nothing changes
    std::array<double, kSlotCount> slot{};      // 0..1 per slot; 0 = slot switched off
    bool deep = false;                          // spectral slot uses Deep Clean instead of Gentle Clean
    bool budgetGuard = true;                    // Correction Budget on (Normal) or off (Musical DNA only)
    // ---- PRIVATE BUILD (Steve's PC only; not in the free release)
    int gapMethod = 0;   // DE-CLICK gap rebuild: 0 LSAR (app), 1 forward/backward AR, 2 referee (app contenders), 3 referee + F/B AR
    int aiRecipe = 0;    // AI REBUILD: 0 off, 1.. = cw::neural::recipes()[aiRecipe - 1] (vocals, guitar, bass, keys, synth,
                         // orchestral, drums, percussion). On: the clip is re-rendered by the app's AI Rebuild instead of
                         // the DSP modules (exactly like the app's stem session); RESTORATION DEPTH mixes it in (0 = no change)
};
inline constexpr int kGapMethods = 4;
inline constexpr int kAiChoices = 9; // off + 8 recipes

bool sameSettings(const Settings& a, const Settings& b) noexcept;

// Numbers the GUI shows. All measured, never invented.
struct Snapshot {
    State state = State::Empty;
    double capturedSeconds = 0.0;
    double clipStartSeconds = 0.0;
    int actionsProposed = 0;
    int stagesKept = 0;
    int dnaChecks = 0, dnaPassed = 0;          // Musical DNA checks judged / passed (final result)
    double dnaWorstRatio = 0.0;                 // largest measured / limit (1 = at the limit)
    double budgetWorstSpent = 0.0;              // largest share of any budget item spent (1 = at the limit)
    bool budgetJudged = false;
    double changeDbReSong = -400.0;             // energy of (restored - original) re the original, dB
    std::uint64_t jobMs = 0;                    // how long the last job took
    std::string status;                         // one plain-English line
    std::string planText;                       // continuum::toPlainText(plan) or (result)
    std::vector<float> spectrumIn, spectrumOut; // long-term spectrum, kSpectrumBands log bands, dB
    std::vector<float> removedWave;             // peak envelope of (restored - original), kWavePoints points, linear
    std::vector<float> scopeMid, scopeSide;     // stereo scope points (restored), kScopePoints
};
inline constexpr int kSpectrumBands = 96;
inline constexpr int kWavePoints = 256;
inline constexpr int kScopePoints = 512;

class RenderCore {
public:
    RenderCore();
    ~RenderCore();
    RenderCore(const RenderCore&) = delete;
    RenderCore& operator=(const RenderCore&) = delete;

    // Not real-time. Stores the format; the capture memory is taken when a capture is armed. Resets everything.
    void prepare(double sampleRate, int channels, double maxSeconds);
    void release();

    // ---- audio thread (no allocation, no locks) ----
    // pos = host project position of the first sample (samples), playing = host transport state.
    // hasTransport = false (no host info): capture runs while armed regardless of 'playing'.
    void captureBlock(const float* const* in, int numChannels, int frames, std::int64_t pos, bool playing, bool hasTransport) noexcept;
    // Writes the output for this block. Returns true when restored audio was played (any sample).
    // removed = true outputs (restored - original). gain is linear output gain applied after.
    bool playBlock(const float* const* in, float* const* out, int numChannels, int frames, std::int64_t pos, bool playing,
                   bool removed, float gain) noexcept;

    // ---- requests from the audio thread (lock-free; the worker thread acts on them within ~20 ms) ----
    void requestAnalyze(const Settings& s) noexcept;
    void requestRender(const Settings& s) noexcept;

    // ---- control (any non-audio thread; ANALYZE / RENDER buttons) ----
    // ANALYZE: empty / captured / plan / rendered -> arm a new capture; armed / capturing -> stop capture and analyse.
    void pressAnalyze(const Settings& s);
    // RENDER: plan ready -> approve every proposed action and render. Anything else: ignored (status says why).
    void pressRender(const Settings& s);
    // Re-runs the scan on the held clip with new settings (used when knobs change after the plan was made).
    void reanalyze(const Settings& s);
    void clear();

    State state() const noexcept { return static_cast<State>(state_.load(std::memory_order_acquire)); }
    Snapshot snapshot() const; // copy under the results mutex (non-audio threads only)
    std::uint64_t revision() const noexcept { return revision_.load(std::memory_order_acquire); }
    double sampleRate() const noexcept { return sampleRate_; }
    std::size_t capturedFrames() const noexcept { return capLen_.load(std::memory_order_acquire); }
    std::size_t capacityFrames() const noexcept { return capacity_; }
    std::size_t maxFrames() const noexcept { return maxFrames_; }

    // Measured results for the meters, readable from the audio thread (lock-free).
    // [0] DNA checks passed / judged, [1] DNA margin (1 - worst ratio), [2] budget worst spent, [3] change dB re song.
    float meter(int i) const noexcept { return meters_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed); }

    // Blocks until the worker is idle (tests and the standalone tool).
    void waitIdle() const;

    // Direct access for tests / the standalone tool (non-audio threads, worker idle).
    cw::AudioBuffer capturedClip() const;
    cw::AudioBuffer restoredClip() const;
    bool loadClip(const cw::AudioBuffer& clip, std::int64_t startPos); // standalone: put a file in as the "capture"

    static cw::continuum::Settings toContinuum(const Settings& s);

    // PRIVATE BUILD: the AI pack folder (model .onnx files + the ONNX Runtime library). Empty = search CW_AI_PACK,
    // then <plugin folder>/AI_PACK. Any non-audio thread.
    void setAiPackDir(const std::string& dir);
    std::string aiPackDir() const;
    // The folder actually used and a plain-English problem ("" when the runtime and the recipe's models are there).
    std::string aiPackProblem(int aiRecipe, std::string* usedDir = nullptr) const;

private:
    enum class Job { None, Analyze, Render };
    void workerLoop();
    void allocateCapture(std::size_t frames);
    void resetMeters() noexcept;
    void storeRequestSettings(const Settings& s) noexcept;
    Settings loadRequestSettings() const noexcept;
    void submit(Job j, const Settings& s);
    void runAnalyze(const Settings& s);
    void runRender(const Settings& s);
    void runAiRender(const Settings& s, const cw::AudioBuffer& clip, std::chrono::steady_clock::time_point t0);
    void storeRendered(const cw::AudioBuffer& out);
    void setState(State s) noexcept;
    void waitAudioOut() const noexcept;
    void publishVisuals(const cw::AudioBuffer& in, const cw::AudioBuffer* out, Snapshot& snap) const;

    double sampleRate_ = 0.0;
    int channels_ = 0;
    std::size_t capacity_ = 0;
    std::size_t maxFrames_ = 0;                    // longest clip (set in prepare)
    std::vector<std::unique_ptr<float[]>> cap_;    // captured clip, [channel][frame], capacity_ frames
    std::vector<std::unique_ptr<float[]>> ren_;    // restored clip, renLen_ frames
    std::size_t renLen_ = 0;
    std::atomic<std::size_t> capLen_{0};
    std::atomic<std::int64_t> clipStart_{0};
    std::atomic<std::int64_t> expectPos_{0};
    std::atomic<int> state_{static_cast<int>(State::Empty)};
    std::atomic<int> audioInside_{0}; // audio thread is reading ren_ / writing cap_
    std::atomic<std::uint64_t> revision_{0};

    mutable std::mutex mtx_;              // guards snap_, plan_, job queue
    mutable std::condition_variable cv_;
    mutable std::condition_variable idleCv_;
    Snapshot snap_;
    cw::continuum::Plan plan_;
    bool havePlan_ = false;
    Job job_ = Job::None;
    Settings jobSettings_{};
    Settings analyzedWith_{}; // settings the current plan was made with (worker thread only)
    bool busy_ = false;
    bool quit_ = false;
    // settings + request flags written by the audio thread
    std::atomic<double> reqDepth_{0.0};
    std::array<std::atomic<double>, kSlotCount> reqSlot_{};
    std::atomic<bool> reqDeep_{false}, reqGuard_{true};
    std::atomic<int> reqGap_{0}, reqAi_{0};
    std::string aiPackDir_; // guarded by mtx_
    std::atomic<int> request_{0}; // 0 none, 1 analyze, 2 render
    std::array<std::atomic<float>, 4> meters_{};
    std::thread worker_;
};

} // namespace hem::render
