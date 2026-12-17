// HEM StackLock - one vocal track per instance, locked in time and pitch to the reference track of its REF GROUP.
//   CAP on + play: the track is captured against the song position (up to 10 minutes from where the capture
//   started; play over a part again to punch it in). CAP off or stop: a worker thread analyses the take, aligns it to
//   its group's reference (StackLockCore) and renders the aligned version. While the song plays over a captured part
//   the aligned render plays instead of the live input (a 5 ms crossfade at the edges); anywhere else, and on the
//   reference itself, the input passes through. LVL, MUTE and SOLO (solo-in-place over every linked track) always
//   act. No latency: the alignment is computed ahead, keyed to the song position. BYPASS = the input untouched.
// Audio thread: no allocation, no locks. Capture memory is handed out ahead of the write position by the worker;
// renders are swapped in with a hazard pointer so a render is never freed while the audio thread reads it.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "StackLockCore.h"
#include "StackLockParams.h"
#include "StackRegistry.h"
#include "dsp/Util.h"

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace hem::stacklock {

enum : int {
    kTSlot = 0, kTState, kTPlaySec, kTPlaying, kTMissed, kTProgress, kTBusy, kTExportOk, kTExportFail, kTOutL, kTOutR,
    kTRefSlot, kTWarn, kTInterval, kTShiftMs, kTCorrCents, kTUsingRender, kTCapStart, kTCapEnd
};
// warning bits (kTWarn)
enum : int { kWarnNoRef = 1, kWarnRefNoCapture = 2, kWarnDropouts = 4, kWarnFull = 8, kWarnNoTransport = 16 };

class StackLockEngine : public hem::rack::Engine {
public:
    StackLockEngine();
    ~StackLockEngine() override;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void setHostTransport(double projectSamples, bool playing) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    bool outputParam(int& index, double& plain) override;

    int slot() const { return slot_; }
    int captureState() const { return state_.load(); }
    int missedSamples() const { return missed_.load(); }
    double param(int i) const { return P(i); }
    // the worker has caught up with everything asked of it (tests)
    bool idle() const { return upToDate_.load() && seenGen_.load() == gen_.load(); }
    std::shared_ptr<const Render> render() const;
    std::string lastExport() const;

    static constexpr int kMaxSeconds = 600;

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    bool on(int k) const { return P(k) > 0.5; }
    void push(int i, double v);
    void sync();
    void startWorker();
    void stopWorker();
    void freeChunks();
    // worker
    void work();
    void ensureChunks();
    void doAnalyse();
    void doClear();
    void maybeRender();
    void linkPlayhead();
    void doExport();
    void publishRender(std::shared_ptr<Render> r);
    Settings settingsNow() const;

    double fs_ = 48000.0;
    int maxBlock_ = 512;
    std::array<double, kNumParams> p_{};
    std::array<std::atomic<double>, kNumParams> pa_{};   // the worker's copy
    int slot_ = -1;
    // transport
    double pos_ = 0.0;
    bool playing_ = false, transportSeen_ = false;
    std::atomic<double> playSec_{0.0};
    // capture
    int chunkLen_ = 48000, maxChunks_ = 600;
    std::unique_ptr<std::array<std::atomic<float*>, 2>[]> chunks_;
    std::atomic<int> state_{kCapNone}, capChans_{1};
    std::atomic<int64_t> origin_{0}, head_{0};
    std::atomic<bool> originSet_{false};
    std::atomic<int> missed_{0}, full_{0};
    // playback
    std::atomic<Render*> cur_{nullptr}, hazard_{nullptr};
    std::vector<std::shared_ptr<Render>> owned_;   // worker: current + retired renders
    double blend_ = 0.0, blendK_ = 0.01, gain_ = 1.0, gainK_ = 0.01;
    bool usingRender_ = false;
    double outPk_[2] = {0, 0};
    // linked instances
    uint64_t seenCapAll_ = 0, seenLink_ = 0;
    bool linkInit_ = false, adopting_ = false;
    int splitStage_ = 0;
    std::array<std::pair<int, double>, 64> q_{};
    int qn_ = 0, qr_ = 0;
    // worker
    std::thread th_;
    std::atomic<bool> quit_{false}, cancel_{false}, upToDate_{false};
    std::atomic<uint64_t> gen_{1}, seenGen_{0};
    std::atomic<int> reqClear_{0}, reqCache_{0}, reqExport_{0}, busy_{0};
    std::atomic<float> progress_{0.0f};
    static constexpr int kMaxMarkers = 1024;
    std::array<std::atomic<double>, kMaxMarkers> mk_{};
    std::atomic<int> mkN_{0};
    std::shared_ptr<const Capture> markerSrc_;   // worker
    std::atomic<int> refSlotUsed_{-1}, warn_{0}, interval_{0}, exportOk_{0}, exportFail_{0};
    std::atomic<double> shiftMs_{0.0}, corrCents_{0.0};
    std::shared_ptr<const Capture> myCap_;   // worker
    uint64_t capVersion_ = 0, renderedKey_ = 0, seenKey_ = 0;
    double keySince_ = 0.0;
    std::atomic<std::shared_ptr<const std::string>> exportPath_;
};

} // namespace hem::stacklock
