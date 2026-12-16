// HEM CounterWave Render - capture-then-render core.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RenderCore.h"

#include "core/numerics/Fft.h"
#include "engines/neural/AiRebuild.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstring>
#include <filesystem>

namespace hem::render {

namespace {
constexpr const char* kSlotIds[kSlotCount] = {"declick", "declip", "denoise", "hum", "spectral", "dereverb"};
// Continuum slots the Render plugin never runs (not part of the Render spec).
constexpr const char* kUnusedSlots[] = {"decrackle", "dethump", "defizz", "warble", "stereo", "air"};
} // namespace

bool sameSettings(const Settings& a, const Settings& b) noexcept {
    return a.depth == b.depth && a.slot == b.slot && a.deep == b.deep && a.budgetGuard == b.budgetGuard && a.gapMethod == b.gapMethod &&
           a.aiRecipe == b.aiRecipe;
}

const char* slotId(int slot) noexcept { return (slot >= 0 && slot < kSlotCount) ? kSlotIds[slot] : ""; }

const char* toString(State s) noexcept {
    switch (s) {
    case State::Empty: return "EMPTY";
    case State::Armed: return "ARMED";
    case State::Capturing: return "CAPTURING";
    case State::Captured: return "CAPTURED";
    case State::Analyzing: return "ANALYZING";
    case State::PlanReady: return "PLAN READY";
    case State::Rendering: return "RENDERING";
    case State::Rendered: return "RENDERED";
    case State::Failed: return "FAILED";
    }
    return "?";
}

RenderCore::RenderCore() { worker_ = std::thread([this] { workerLoop(); }); }

RenderCore::~RenderCore() {
    {
        std::lock_guard lk(mtx_);
        quit_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void RenderCore::setState(State s) noexcept {
    state_.store(static_cast<int>(s), std::memory_order_release);
    revision_.fetch_add(1, std::memory_order_acq_rel);
}

void RenderCore::waitAudioOut() const noexcept {
    // The audio thread holds audioInside_ for at most one block; this wait is on the worker / UI side only.
    while (audioInside_.load(std::memory_order_acquire) != 0) std::this_thread::yield();
}

void RenderCore::prepare(double sampleRate, int channels, double maxSeconds) {
    waitIdle();
    setState(State::Empty);
    waitAudioOut();
    sampleRate_ = sampleRate;
    channels_ = std::max(1, channels);
    maxFrames_ = static_cast<std::size_t>(std::max(1.0, sampleRate * maxSeconds));
    // Memory is taken only when a capture is armed (allocateCapture), so idle instances cost nothing.
    cap_.clear();
    ren_.clear();
    capacity_ = 0;
    renLen_ = 0;
    capLen_.store(0, std::memory_order_release);
    clipStart_.store(0, std::memory_order_release);
    resetMeters();
    std::lock_guard lk(mtx_);
    snap_ = Snapshot{};
    snap_.status = "Ready. Press ANALYZE, then play the clip in your DAW.";
    havePlan_ = false;
}

void RenderCore::release() {
    waitIdle();
    setState(State::Empty);
    waitAudioOut();
    cap_.clear();
    ren_.clear();
    capacity_ = 0;
    renLen_ = 0;
    capLen_.store(0, std::memory_order_release);
}

void RenderCore::allocateCapture(std::size_t frames) {
    // Only called while the state is Empty and the audio thread is out (it never touches cap_ / ren_ then).
    if (capacity_ < frames || cap_.size() != static_cast<std::size_t>(channels_)) {
        cap_.clear();
        for (int c = 0; c < channels_; ++c) cap_.emplace_back(new float[frames]); // pages are committed as they are written
        capacity_ = frames;
    }
    ren_.clear();
    renLen_ = 0;
}

// ------------------------------------------------------------------------------------------------ audio thread
void RenderCore::captureBlock(const float* const* in, int numChannels, int frames, std::int64_t pos, bool playing,
                              bool hasTransport) noexcept {
    const State s = state();
    if (s != State::Armed && s != State::Capturing) return;
    if (capacity_ == 0 || frames <= 0) return;
    const bool rolling = hasTransport ? playing : true;
    audioInside_.fetch_add(1, std::memory_order_acq_rel);
    if (state() == State::Armed) {
        int expected = static_cast<int>(State::Armed);
        if (rolling) {
            clipStart_.store(pos, std::memory_order_release);
            expectPos_.store(pos, std::memory_order_release);
            capLen_.store(0, std::memory_order_release);
            if (state_.compare_exchange_strong(expected, static_cast<int>(State::Capturing), std::memory_order_acq_rel))
                revision_.fetch_add(1, std::memory_order_acq_rel);
        }
    }
    if (state() == State::Capturing) {
        const bool contiguous = !hasTransport || pos == expectPos_.load(std::memory_order_acquire);
        std::size_t len = capLen_.load(std::memory_order_acquire);
        if (!rolling || !contiguous) {
            // transport stopped, looped or jumped: the clip is complete
            state_.store(static_cast<int>(len > 0 ? State::Captured : State::Armed), std::memory_order_release);
            revision_.fetch_add(1, std::memory_order_acq_rel);
        } else {
            const std::size_t room = capacity_ - len;
            const std::size_t n = std::min<std::size_t>(room, static_cast<std::size_t>(frames));
            for (int c = 0; c < channels_; ++c) {
                const float* src = in[std::min(c, numChannels - 1)];
                std::memcpy(cap_[static_cast<std::size_t>(c)].get() + len, src, n * sizeof(float));
            }
            len += n;
            capLen_.store(len, std::memory_order_release);
            expectPos_.store(pos + frames, std::memory_order_release);
            if (len >= capacity_) {
                state_.store(static_cast<int>(State::Captured), std::memory_order_release);
                revision_.fetch_add(1, std::memory_order_acq_rel);
            }
        }
    }
    audioInside_.fetch_sub(1, std::memory_order_acq_rel);
}

bool RenderCore::playBlock(const float* const* in, float* const* out, int numChannels, int frames, std::int64_t pos,
                           bool playing, bool removed, float gain) noexcept {
    bool used = false;
    audioInside_.fetch_add(1, std::memory_order_acq_rel);
    const bool rendered = state() == State::Rendered;
    const std::int64_t start = clipStart_.load(std::memory_order_acquire);
    const auto len = static_cast<std::int64_t>(capLen_.load(std::memory_order_acquire));
    for (int c = 0; c < numChannels; ++c) {
        const float* src = in[c];
        float* dst = out[c];
        const auto rc = static_cast<std::size_t>(std::min(c, channels_ - 1));
        for (int i = 0; i < frames; ++i) {
            const std::int64_t k = pos + i - start;
            float v = src[i];
            if (rendered && playing && k >= 0 && k < len && k < static_cast<std::int64_t>(renLen_)) {
                const float r = ren_[rc][static_cast<std::size_t>(k)];
                v = removed ? r - cap_[rc][static_cast<std::size_t>(k)] : r;
                used = true;
            } else if (removed) {
                v = 0.0f; // nothing removed outside the rendered clip
            }
            dst[i] = gain == 1.0f ? v : v * gain;
        }
    }
    audioInside_.fetch_sub(1, std::memory_order_acq_rel);
    return used;
}

// ------------------------------------------------------------------------------------------------ control
void RenderCore::pressAnalyze(const Settings& s) {
    const State st = state();
    if (st == State::Analyzing || st == State::Rendering) return; // busy, ignore
    if (st == State::Armed || st == State::Capturing) {
        if (capLen_.load(std::memory_order_acquire) == 0) {
            setState(State::Empty);
            std::lock_guard lk(mtx_);
            snap_.status = "Capture cancelled: nothing was recorded. Press ANALYZE and play the clip.";
            return;
        }
        setState(State::Captured);
        submit(Job::Analyze, s);
        return;
    }
    if (st == State::Captured) {
        submit(Job::Analyze, s);
        return;
    }
    // Empty / PlanReady / Rendered / Failed: start a new capture
    setState(State::Empty);
    waitAudioOut();
    capLen_.store(0, std::memory_order_release);
    if (maxFrames_ == 0) {
        std::lock_guard lk(mtx_);
        snap_.status = "Not ready: the host has not started audio processing yet.";
        return;
    }
    allocateCapture(maxFrames_);
    {
        std::lock_guard lk(mtx_);
        snap_ = Snapshot{};
        snap_.status = "Armed: play the clip in your DAW, then press ANALYZE again (or stop the transport).";
        havePlan_ = false;
    }
    setState(State::Armed);
}

void RenderCore::pressRender(const Settings& s) {
    const State st = state();
    if (st == State::PlanReady || st == State::Rendered) {
        submit(Job::Render, s);
        return;
    }
    if (st == State::Captured) { // captured but not analysed: analyse first, the user approves after
        submit(Job::Analyze, s);
        return;
    }
    std::lock_guard lk(mtx_);
    snap_.status = st == State::Empty ? "Nothing to render yet. Press ANALYZE and play the clip first."
                                      : std::string("RENDER ignored while ") + toString(st) + ".";
    revision_.fetch_add(1, std::memory_order_acq_rel);
}

void RenderCore::reanalyze(const Settings& s) {
    const State st = state();
    if (st == State::Captured || st == State::PlanReady || st == State::Rendered || st == State::Failed)
        if (capLen_.load(std::memory_order_acquire) > 0) submit(Job::Analyze, s);
}

void RenderCore::clear() {
    waitIdle();
    setState(State::Empty);
    waitAudioOut();
    capLen_.store(0, std::memory_order_release);
    std::lock_guard lk(mtx_);
    snap_ = Snapshot{};
    snap_.status = "Cleared.";
    havePlan_ = false;
}

void RenderCore::storeRequestSettings(const Settings& s) noexcept {
    reqDepth_.store(s.depth, std::memory_order_relaxed);
    for (int i = 0; i < kSlotCount; ++i) reqSlot_[static_cast<std::size_t>(i)].store(s.slot[static_cast<std::size_t>(i)], std::memory_order_relaxed);
    reqDeep_.store(s.deep, std::memory_order_relaxed);
    reqGuard_.store(s.budgetGuard, std::memory_order_relaxed);
    reqGap_.store(s.gapMethod, std::memory_order_relaxed);
    reqAi_.store(s.aiRecipe, std::memory_order_relaxed);
}

Settings RenderCore::loadRequestSettings() const noexcept {
    Settings s;
    s.depth = reqDepth_.load(std::memory_order_relaxed);
    for (int i = 0; i < kSlotCount; ++i) s.slot[static_cast<std::size_t>(i)] = reqSlot_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
    s.deep = reqDeep_.load(std::memory_order_relaxed);
    s.budgetGuard = reqGuard_.load(std::memory_order_relaxed);
    s.gapMethod = reqGap_.load(std::memory_order_relaxed);
    s.aiRecipe = reqAi_.load(std::memory_order_relaxed);
    return s;
}

void RenderCore::requestAnalyze(const Settings& s) noexcept {
    storeRequestSettings(s);
    request_.store(1, std::memory_order_release);
}

void RenderCore::requestRender(const Settings& s) noexcept {
    storeRequestSettings(s);
    request_.store(2, std::memory_order_release);
}

void RenderCore::submit(Job j, const Settings& s) {
    {
        std::lock_guard lk(mtx_);
        if (busy_ || job_ != Job::None) return;
        job_ = j;
        jobSettings_ = s;
        busy_ = true;
    }
    setState(j == Job::Analyze ? State::Analyzing : State::Rendering);
    waitAudioOut(); // the audio thread no longer reads ren_ or writes cap_ in these states
    cv_.notify_all();
}

void RenderCore::waitIdle() const {
    std::unique_lock lk(mtx_);
    idleCv_.wait(lk, [this] { return !busy_; });
}

Snapshot RenderCore::snapshot() const {
    std::lock_guard lk(mtx_);
    Snapshot s = snap_;
    s.state = state();
    s.capturedSeconds = sampleRate_ > 0 ? static_cast<double>(capLen_.load(std::memory_order_acquire)) / sampleRate_ : 0.0;
    s.clipStartSeconds = sampleRate_ > 0 ? static_cast<double>(clipStart_.load(std::memory_order_acquire)) / sampleRate_ : 0.0;
    return s;
}

cw::continuum::Settings RenderCore::toContinuum(const Settings& s) {
    cw::continuum::Settings c;
    c.strength = std::clamp(s.depth, 0.0, 1.0);
    c.deepSpectral = s.deep;
    c.allowGenerative = false;
    c.budget = s.budgetGuard ? cw::budget::Level::Normal : cw::budget::Level::Off;
    c.declickMethod = std::clamp(s.gapMethod, 0, kGapMethods - 1); // PRIVATE BUILD
    for (const char* id : kUnusedSlots) c.skip.insert(id);
    for (int i = 0; i < kSlotCount; ++i) {
        const double v = std::clamp(s.slot[static_cast<std::size_t>(i)], 0.0, 1.0);
        if (v <= 0.0) c.skip.insert(kSlotIds[i]);
        else c.slotStrength[kSlotIds[i]] = v;
    }
    if (c.strength <= 0.0)
        for (const char* id : kSlotIds) c.skip.insert(id);
    // SPACE RECLAIM: turning the knob up is the switch (the app keeps it off unless switched on), and Steve chose that it
    // cuts whenever it is up, even when the room sounds intended (the engine's 'force'). RENDER still asks first.
    if (!c.skip.count("dereverb")) {
        c.allowReverbReduction = true;
        c.forceReverbReduction = true;
    }
    return c;
}

cw::AudioBuffer RenderCore::capturedClip() const {
    const std::size_t n = capLen_.load(std::memory_order_acquire);
    cw::AudioBuffer b(channels_, n, sampleRate_);
    for (int c = 0; c < channels_; ++c) {
        auto& d = b.channel(c);
        const float* s = cap_[static_cast<std::size_t>(c)].get();
        for (std::size_t i = 0; i < n; ++i) d[i] = static_cast<double>(s[i]);
    }
    return b;
}

cw::AudioBuffer RenderCore::restoredClip() const {
    if (ren_.size() < static_cast<std::size_t>(channels_)) return capturedClip(); // nothing rendered (e.g. a failed job)
    const std::size_t n = capLen_.load(std::memory_order_acquire);
    cw::AudioBuffer b(channels_, n, sampleRate_);
    for (int c = 0; c < channels_; ++c) {
        auto& d = b.channel(c);
        const float* s = ren_[static_cast<std::size_t>(c)].get();
        for (std::size_t i = 0; i < n && i < renLen_; ++i) d[i] = static_cast<double>(s[i]);
    }
    return b;
}

bool RenderCore::loadClip(const cw::AudioBuffer& clip, std::int64_t startPos) {
    waitIdle();
    if (clip.frames() == 0 || clip.frames() > maxFrames_ || clip.channels() < 1) return false;
    setState(State::Empty);
    waitAudioOut();
    allocateCapture(clip.frames());
    for (int c = 0; c < channels_; ++c) {
        const auto& s = clip.channel(std::min(c, clip.channels() - 1));
        float* d = cap_[static_cast<std::size_t>(c)].get();
        for (std::size_t i = 0; i < clip.frames(); ++i) d[i] = static_cast<float>(s[i]);
    }
    capLen_.store(clip.frames(), std::memory_order_release);
    clipStart_.store(startPos, std::memory_order_release);
    {
        std::lock_guard lk(mtx_);
        snap_ = Snapshot{};
        snap_.status = "Clip loaded.";
        havePlan_ = false;
    }
    setState(State::Captured);
    return true;
}

// ------------------------------------------------------------------------------------------------ worker
void RenderCore::workerLoop() {
    for (;;) {
        Job j;
        Settings s;
        {
            std::unique_lock lk(mtx_);
            cv_.wait_for(lk, std::chrono::milliseconds(20),
                         [this] { return quit_ || job_ != Job::None || request_.load(std::memory_order_acquire) != 0; });
            if (quit_) return;
            j = job_;
            s = jobSettings_;
        }
        if (j == Job::None) {
            // a button press from the audio thread: act on it here (pressX may wait briefly and lock)
            const int r = request_.exchange(0, std::memory_order_acq_rel);
            if (r == 1) pressAnalyze(loadRequestSettings());
            else if (r == 2) pressRender(loadRequestSettings());
            continue;
        }
        try {
            if (j == Job::Analyze) runAnalyze(s);
            else runRender(s);
        } catch (const std::exception& e) {
            std::lock_guard lk(mtx_);
            snap_.status = std::string("Failed: ") + e.what();
            state_.store(static_cast<int>(State::Failed), std::memory_order_release);
        }
        {
            std::lock_guard lk(mtx_);
            job_ = Job::None;
            busy_ = false;
        }
        revision_.fetch_add(1, std::memory_order_acq_rel);
        idleCv_.notify_all();
    }
}

namespace {
// Long-term spectrum in kSpectrumBands log-spaced bands from 20 Hz to Nyquist, mid channel, dB.
std::vector<float> longTermSpectrum(const cw::AudioBuffer& b) {
    constexpr std::size_t N = 4096, hop = 2048;
    std::vector<float> out(kSpectrumBands, -120.0f);
    const std::size_t n = b.frames();
    if (n < N || b.sampleRate() <= 0) return out;
    const auto win = cw::fft::hann(N);
    std::vector<double> acc(N / 2 + 1, 0.0), frame(N), ps;
    std::size_t frames = 0;
    const std::size_t step = std::max<std::size_t>(hop, (n - N) / 400 + 1); // at most ~400 frames
    for (std::size_t p = 0; p + N <= n; p += step) {
        for (std::size_t i = 0; i < N; ++i) {
            double m = 0.0;
            for (int c = 0; c < b.channels(); ++c) m += b.channel(c)[p + i];
            frame[i] = m / b.channels();
        }
        cw::fft::powerSpectrum(frame, win, ps);
        for (std::size_t k = 0; k < acc.size() && k < ps.size(); ++k) acc[k] += ps[k];
        ++frames;
    }
    const double fs = b.sampleRate(), lo = 20.0, hi = fs / 2.0;
    for (int band = 0; band < kSpectrumBands; ++band) {
        const double f0 = lo * std::pow(hi / lo, static_cast<double>(band) / kSpectrumBands);
        const double f1 = lo * std::pow(hi / lo, static_cast<double>(band + 1) / kSpectrumBands);
        auto k0 = static_cast<std::size_t>(f0 / fs * N), k1 = static_cast<std::size_t>(f1 / fs * N);
        k1 = std::max(k1, k0 + 1);
        double e = 0.0;
        std::size_t cnt = 0;
        for (std::size_t k = k0; k < k1 && k < acc.size(); ++k, ++cnt) e += acc[k];
        e = cnt ? e / static_cast<double>(cnt) / static_cast<double>(frames) : 0.0;
        // Hann power normalisation: sum(w)^2 = (N/2)^2 for a full-scale sine -> 0 dB
        const double norm = (N / 2.0) * (N / 2.0) / 4.0;
        out[static_cast<std::size_t>(band)] = static_cast<float>(10.0 * std::log10(e / norm + 1e-14));
    }
    return out;
}
} // namespace

void RenderCore::publishVisuals(const cw::AudioBuffer& in, const cw::AudioBuffer* out, Snapshot& snap) const {
    snap.spectrumIn = longTermSpectrum(in);
    snap.spectrumOut = out ? longTermSpectrum(*out) : std::vector<float>{};
    snap.removedWave.assign(kWavePoints, 0.0f);
    snap.scopeMid.assign(kScopePoints, 0.0f);
    snap.scopeSide.assign(kScopePoints, 0.0f);
    const cw::AudioBuffer& src = out ? *out : in;
    const std::size_t n = in.frames();
    if (n == 0) return;
    if (out) {
        for (int p = 0; p < kWavePoints; ++p) {
            const std::size_t a = n * static_cast<std::size_t>(p) / kWavePoints, e = n * static_cast<std::size_t>(p + 1) / kWavePoints;
            double pk = 0.0, sgn = 0.0;
            for (std::size_t i = a; i < e; ++i)
                for (int c = 0; c < in.channels(); ++c) {
                    const double d = out->channel(c)[i] - in.channel(c)[i];
                    if (std::abs(d) > pk) { pk = std::abs(d); sgn = d; }
                }
            snap.removedWave[static_cast<std::size_t>(p)] = static_cast<float>(sgn);
        }
    }
    // Stereo scope: the loudest 0.1 s of the (restored) clip, decimated to kScopePoints points.
    const std::size_t win = std::min<std::size_t>(n, static_cast<std::size_t>(src.sampleRate() * 0.1));
    std::size_t best = 0;
    double bestE = -1.0;
    for (std::size_t p = 0; p + win <= n; p += std::max<std::size_t>(win, 1)) {
        double e = 0.0;
        for (std::size_t i = p; i < p + win; ++i) e += src.channel(0)[i] * src.channel(0)[i];
        if (e > bestE) { bestE = e; best = p; }
    }
    const int R = src.channels() > 1 ? 1 : 0;
    for (int k = 0; k < kScopePoints; ++k) {
        const std::size_t i = best + win * static_cast<std::size_t>(k) / kScopePoints;
        if (i >= n) break;
        const double l = src.channel(0)[i], r = src.channel(R)[i];
        snap.scopeMid[static_cast<std::size_t>(k)] = static_cast<float>((l + r) * 0.5);
        snap.scopeSide[static_cast<std::size_t>(k)] = static_cast<float>((l - r) * 0.5);
    }
}

void RenderCore::resetMeters() noexcept {
    for (auto& m : meters_) m.store(0.0f, std::memory_order_relaxed);
    meters_[3].store(-400.0f, std::memory_order_relaxed);
}

void RenderCore::runAnalyze(const Settings& s) {
    resetMeters();
    const auto t0 = std::chrono::steady_clock::now();
    const cw::AudioBuffer clip = capturedClip();
    if (s.aiRecipe > 0 && s.depth > 0.0) { // PRIVATE BUILD: AI REBUILD replaces the DSP modules (as in the app)
        Snapshot snap;
        std::string dir;
        const std::string problem = aiPackProblem(s.aiRecipe, &dir);
        const auto& rec = cw::neural::recipes()[static_cast<std::size_t>(std::clamp(s.aiRecipe, 1, kAiChoices - 1) - 1)];
        std::string steps;
        for (const auto& st : rec.steps) steps += (steps.empty() ? "" : ", ") + st.label;
        snap.planText = "AI REBUILD (" + rec.name + "): " + steps + "\nAI pack folder: " + (dir.empty() ? std::string("(not found)") : dir) +
                        "\nThe DSP modules are not run on this clip while AI REBUILD is on (as in the app's stem session).";
        if (!problem.empty()) {
            snap.status = "AI REBUILD can't run: " + problem;
            snap.planText += "\nProblem: " + problem;
        } else {
            snap.actionsProposed = 1;
            char buf[200];
            std::snprintf(buf, sizeof buf, "Plan: AI REBUILD (%s) on a %.1f s clip. Press RENDER to approve and render.", rec.name.c_str(),
                          clip.durationSeconds());
            snap.status = buf;
        }
        analyzedWith_ = s;
        publishVisuals(clip, nullptr, snap);
        std::lock_guard lk(mtx_);
        snap_ = std::move(snap);
        havePlan_ = problem.empty();
        state_.store(static_cast<int>(problem.empty() ? State::PlanReady : State::Captured), std::memory_order_release);
        return;
    }
    const auto cs = toContinuum(s);
    auto plan = cw::continuum::analyze(clip, cs);
    Snapshot snap;
    if (!plan) {
        snap.status = "Analyze failed: " + plan.error();
        publishVisuals(clip, nullptr, snap);
        std::lock_guard lk(mtx_);
        snap_ = std::move(snap);
        havePlan_ = false;
        state_.store(static_cast<int>(State::Failed), std::memory_order_release);
        return;
    }
    int proposed = 0;
    for (const auto& a : plan->actions) proposed += a.proposed ? 1 : 0;
    snap.actionsProposed = proposed;
    snap.planText = cw::continuum::toPlainText(*plan);
    analyzedWith_ = s;
    snap.jobMs = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    char buf[256];
    if (proposed == 0)
        std::snprintf(buf, sizeof buf, "Plan: nothing to repair with these settings (%.1f s clip). Turn up a module or RESTORATION DEPTH, then press ANALYZE.",
                      clip.durationSeconds());
    else
        std::snprintf(buf, sizeof buf, "Plan ready: %d action(s) on a %.1f s clip. Press RENDER to approve and render.", proposed,
                      clip.durationSeconds());
    snap.status = buf;
    publishVisuals(clip, nullptr, snap);
    std::lock_guard lk(mtx_);
    snap_ = std::move(snap);
    plan_ = std::move(*plan);
    havePlan_ = true;
    state_.store(static_cast<int>(proposed > 0 ? State::PlanReady : State::Captured), std::memory_order_release);
}

void RenderCore::runRender(const Settings& s) {
    const auto t0 = std::chrono::steady_clock::now();
    const cw::AudioBuffer clip = capturedClip();
    if (s.aiRecipe > 0 && s.depth > 0.0) {
        runAiRender(s, clip, t0);
        return;
    }
    const auto cs = toContinuum(s);
    cw::continuum::Plan plan;
    {
        std::lock_guard lk(mtx_);
        if (!havePlan_) {
            snap_.status = "No plan: press ANALYZE first.";
            state_.store(static_cast<int>(State::Captured), std::memory_order_release);
            return;
        }
        plan = plan_;
    }
    // The plan was made with the settings at ANALYZE time. If the knobs moved since, re-scan so the plan and
    // the render agree (the user still approves by pressing RENDER).
    if (!sameSettings(s, analyzedWith_)) {
        auto fresh = cw::continuum::analyze(clip, cs);
        if (!fresh) throw std::runtime_error(fresh.error());
        plan = std::move(*fresh);
    }
    if (auto ok = cw::continuum::approve(plan, "all"); !ok) {
        std::lock_guard lk(mtx_);
        snap_.status = "Nothing to render: " + ok.error();
        state_.store(static_cast<int>(State::Captured), std::memory_order_release);
        return;
    }
    auto res = cw::continuum::execute(clip, plan, cs);
    Snapshot snap;
    if (!res) {
        snap.status = "Render failed: " + res.error();
        publishVisuals(clip, nullptr, snap);
        std::lock_guard lk(mtx_);
        snap_ = std::move(snap);
        state_.store(static_cast<int>(State::Failed), std::memory_order_release);
        return;
    }
    const cw::AudioBuffer& out = res->restored;
    storeRendered(out);
    int proposed = 0, kept = 0;
    for (const auto& a : plan.actions) proposed += a.approved ? 1 : 0;
    for (const auto& st : res->stages) kept += st.status.rfind("kept", 0) == 0 ? 1 : 0;
    snap.actionsProposed = proposed;
    snap.stagesKept = kept;
    for (const auto& c : res->finalVerdict.criteria)
        if (c.applicable) {
            ++snap.dnaChecks;
            snap.dnaPassed += c.pass ? 1 : 0;
        }
    snap.dnaWorstRatio = res->finalVerdict.worstRatio;
    snap.budgetJudged = res->budgetOn;
    snap.budgetWorstSpent = res->budgetOn ? res->finalBudget.worstSpent : 0.0;
    double eIn = 0.0, eD = 0.0;
    for (int c = 0; c < clip.channels(); ++c)
        for (std::size_t i = 0; i < clip.frames(); ++i) {
            const double x = clip.channel(c)[i], d = out.channel(c)[i] - x;
            eIn += x * x;
            eD += d * d;
        }
    snap.changeDbReSong = eD > 0 && eIn > 0 ? 10.0 * std::log10(eD / eIn) : -400.0;
    snap.planText = cw::continuum::toPlainText(plan) + "\n" + cw::continuum::toPlainText(*res);
    snap.jobMs = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    char buf[256];
    std::snprintf(buf, sizeof buf, "Rendered: %d of %d stage(s) kept, change %.1f dB re song, DNA %d/%d%s. Play the clip to hear it.",
                  kept, proposed, snap.changeDbReSong, snap.dnaPassed, snap.dnaChecks, res->stopped ? " (Continuum stopped early)" : "");
    snap.status = buf;
    meters_[0].store(snap.dnaChecks > 0 ? static_cast<float>(snap.dnaPassed) / static_cast<float>(snap.dnaChecks) : 0.0f, std::memory_order_relaxed);
    meters_[1].store(static_cast<float>(std::clamp(1.0 - snap.dnaWorstRatio, 0.0, 1.0)), std::memory_order_relaxed);
    meters_[2].store(static_cast<float>(snap.budgetWorstSpent), std::memory_order_relaxed);
    meters_[3].store(static_cast<float>(snap.changeDbReSong), std::memory_order_relaxed);
    publishVisuals(clip, &out, snap);
    std::lock_guard lk(mtx_);
    snap_ = std::move(snap);
    plan_ = std::move(plan);
    state_.store(static_cast<int>(State::Rendered), std::memory_order_release);
}

void RenderCore::storeRendered(const cw::AudioBuffer& out) {
    // state is Rendering: the audio thread does not read ren_ now
    ren_.clear();
    for (int c = 0; c < channels_; ++c) {
        const auto& src = out.channel(std::min(c, out.channels() - 1));
        ren_.emplace_back(new float[out.frames()]);
        float* dst = ren_.back().get();
        for (std::size_t i = 0; i < out.frames(); ++i) dst[i] = static_cast<float>(src[i]);
    }
    renLen_ = out.frames();
}

// ================================================================================================ PRIVATE BUILD: AI REBUILD
void RenderCore::setAiPackDir(const std::string& dir) {
    std::lock_guard lk(mtx_);
    aiPackDir_ = dir;
}

std::string RenderCore::aiPackDir() const {
    std::lock_guard lk(mtx_);
    return aiPackDir_;
}

std::string RenderCore::aiPackProblem(int aiRecipe, std::string* usedDir) const {
    const std::string want = aiPackDir(); // UTF-8 (from the editor's folder chooser / the saved project)
    const std::filesystem::path dir = cw::neural::findPackDir(std::filesystem::path(std::u8string(want.begin(), want.end())));
    if (usedDir) {
        const std::u8string u = dir.u8string();
        *usedDir = std::string(u.begin(), u.end());
    }
    if (dir.empty()) return "no AI pack folder found (choose it with AI PACK, or set CW_AI_PACK)";
    if (aiRecipe < 1 || aiRecipe >= kAiChoices) return "AI REBUILD is off";
    return cw::neural::packProblem(dir, &cw::neural::recipes()[static_cast<std::size_t>(aiRecipe - 1)]);
}

void RenderCore::runAiRender(const Settings& s, const cw::AudioBuffer& clip, std::chrono::steady_clock::time_point t0) {
    const auto& rec = cw::neural::recipes()[static_cast<std::size_t>(std::clamp(s.aiRecipe, 1, kAiChoices - 1) - 1)];
    std::string dir;
    const std::string problem = aiPackProblem(s.aiRecipe, &dir);
    const auto fail = [&](const std::string& why) {
        Snapshot snap;
        snap.status = "AI REBUILD failed: " + why;
        publishVisuals(clip, nullptr, snap);
        std::lock_guard lk(mtx_);
        snap_ = std::move(snap);
        state_.store(static_cast<int>(State::Failed), std::memory_order_release);
    };
    if (!problem.empty()) return fail(problem);
    auto loader = cw::neural::openPack(std::filesystem::path(std::u8string(dir.begin(), dir.end())));
    if (!loader) return fail(loader.error());
    cw::AudioBuffer rebuilt;
    auto rep = cw::neural::rebuildStem(clip, rec, *loader, rebuilt, [this](double f, const std::string& text) {
        std::lock_guard lk(mtx_);
        char b[200];
        std::snprintf(b, sizeof b, "AI REBUILD %.0f %%: %s", 100.0 * f, text.c_str());
        snap_.status = b;
    });
    if (!rep) return fail(rep.error());
    if (rep->rejected) // the app's safety catch: the model did not recognise its instrument
        return fail("the " + rec.name + " model removed the audio (more than 10 dB quieter), so nothing was changed. Pick the right stem type.");
    // RESTORATION DEPTH mixes the rebuild in: 0 = the clip, 100 % = the app's AI Rebuild output
    const double w = std::clamp(s.depth, 0.0, 1.0);
    cw::AudioBuffer out = clip;
    if (w > 0.0)
        for (int c = 0; c < out.channels(); ++c) {
            auto& y = out.channel(c);
            const auto& r = rebuilt.channel(c);
            for (std::size_t i = 0; i < y.size(); ++i) y[i] = w >= 1.0 ? r[i] : y[i] + w * (r[i] - y[i]);
        }
    storeRendered(out);
    Snapshot snap;
    double eIn = 0.0, eD = 0.0;
    for (int c = 0; c < clip.channels(); ++c)
        for (std::size_t i = 0; i < clip.frames(); ++i) {
            const double x = clip.channel(c)[i], d = out.channel(c)[i] - x;
            eIn += x * x;
            eD += d * d;
        }
    snap.actionsProposed = 1;
    snap.stagesKept = 1;
    snap.changeDbReSong = eD > 0 && eIn > 0 ? 10.0 * std::log10(eD / eIn) : -400.0;
    snap.planText = "AI REBUILD (" + rec.name + ") from " + dir + "\n" + cw::neural::toPlainText(*rep) +
                    "\nMusical DNA and the Correction Budget do not judge AI-rebuilt audio (as in the app).";
    snap.jobMs = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    char buf[256];
    std::snprintf(buf, sizeof buf, "Rendered with AI REBUILD (%s) at %.0f %%: change %.1f dB re clip, %.0f s. Play the clip to hear it.", rec.name.c_str(),
                  100.0 * w, snap.changeDbReSong, rep->seconds);
    snap.status = buf;
    meters_[0].store(0.0f, std::memory_order_relaxed);
    meters_[1].store(0.0f, std::memory_order_relaxed);
    meters_[2].store(0.0f, std::memory_order_relaxed);
    meters_[3].store(static_cast<float>(snap.changeDbReSong), std::memory_order_relaxed);
    publishVisuals(clip, &out, snap);
    std::lock_guard lk(mtx_);
    snap_ = std::move(snap);
    state_.store(static_cast<int>(State::Rendered), std::memory_order_release);
}

} // namespace hem::render
