// HEM ChannelMatrix - the INSERT slot: finds VST3 effects on this computer and runs one inside the strip.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Everything here runs on the computer only (no network). Finding plug-ins reads each bundle's moduleinfo.json when
// it has one and only loads the plug-in's library when it does not. Loading, unloading, state and the editor run on
// the UI thread; process() runs on the audio thread and never allocates or locks (parameter moves made in the
// hosted plug-in's own editor reach its processor through a lock-free queue).
#pragma once

#include "ChannelMatrixEngine.h"

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hem::cmatrix {

struct PluginEntry {
    std::string path;   // the .vst3 bundle (or file)
    std::string uid;    // the effect's class id, 32 hex digits
    std::string name;
    std::string vendor;
};

// VST3 effects in the standard folders (Windows: Program Files\Common Files\VST3, Program Files\VST3 and the user
// folder; Linux: ~/.vst3, /usr/lib/vst3, /usr/local/lib/vst3) plus any extra folders. Instruments and HEM
// ChannelMatrix itself are left out. report gets one line per bundle that could not be read.
std::vector<PluginEntry> scanPlugins(const std::vector<std::string>& extraFolders, std::string& report);
std::string pluginCachePath();
bool savePluginCache(const std::vector<PluginEntry>& list);
std::vector<PluginEntry> loadPluginCache();

// single-producer / single-consumer queue of parameter moves (no locks, no allocation)
struct ParamMove {
    Steinberg::Vst::ParamID id;
    double value;
};
class MoveQueue {
public:
    bool push(const ParamMove& m) noexcept {
        const auto h = head_.load(std::memory_order_relaxed), n = (h + 1) % kSize;
        if (n == tail_.load(std::memory_order_acquire)) return false;
        buf_[h] = m;
        head_.store(n, std::memory_order_release);
        return true;
    }
    bool pop(ParamMove& m) noexcept {
        const auto t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire)) return false;
        m = buf_[t];
        tail_.store((t + 1) % kSize, std::memory_order_release);
        return true;
    }
private:
    static constexpr std::size_t kSize = 2048;
    std::array<ParamMove, kSize> buf_{};
    std::atomic<std::size_t> head_{0}, tail_{0};
};

class HostedInsert final : public InsertHook {
public:
    ~HostedInsert() override;
    // UI thread. Returns null (and err) when the plug-in cannot be loaded or has no stereo / mono audio in and out.
    static std::unique_ptr<HostedInsert> load(const PluginEntry& entry, double sampleRate, std::string& err);

    // audio thread
    int latency() const noexcept override { return latency_.load(std::memory_order_relaxed); }
    void process(double* const* io, int frames, const double* const* sc) noexcept override;
    void setProcessContext(Steinberg::Vst::ProcessContext* ctx) noexcept { ctx_ = ctx; }

    // UI thread
    bool setSampleRate(double sampleRate);
    bool getState(std::vector<char>& component, std::vector<char>& controller);
    bool setState(const std::vector<char>& component, const std::vector<char>& controller);
    void drainToController();                           // meters / moves the plug-in's processor reports
    Steinberg::Vst::IEditController* controller() const noexcept { return controller_.get(); }
    const PluginEntry& entry() const noexcept { return entry_; }
    std::function<void()> onLatencyChanged;             // the hosted plug-in asked for a restart with a new latency
    std::function<void()> onEdited;                     // a control was moved in the hosted plug-in's editor

    // the hosted controller's view of us (IComponentHandler) and of its editor window (IPlugFrame)
    struct Handler;
    void handleEdit(Steinberg::Vst::ParamID id, double v);
    void handleRestart(Steinberg::int32 flags);

private:
    HostedInsert() = default;
    bool setup(double sampleRate);
    void shutdown();

    PluginEntry entry_;
    VST3::Hosting::Module::Ptr module_;
    Steinberg::IPtr<Steinberg::Vst::IComponent> component_;
    Steinberg::IPtr<Steinberg::Vst::IAudioProcessor> processor_;
    Steinberg::IPtr<Steinberg::Vst::IEditController> controller_;
    Steinberg::IPtr<Steinberg::Vst::IConnectionPoint> cpComponent_, cpController_;
    bool separateController_ = false;
    std::unique_ptr<Handler> handler_;
    std::atomic<int> latency_{0};
    double fs_ = 48000.0;
    bool active_ = false;
    // buses: main in / out and the first side-chain input
    int numIn_ = 0, numOut_ = 0, inCh_ = 2, outCh_ = 2, scBus_ = -1, scCh_ = 0;
    std::array<int, 8> inBusCh_{}, outBusCh_{};
    static constexpr int kMaxCh = 8;
    std::vector<float> scratch_;                        // kMaxCh x kBlock per bus slot
    std::array<std::array<float*, kMaxCh>, 8> inPtr_{}, outPtr_{};
    std::array<Steinberg::Vst::AudioBusBuffers, 8> inBufs_{}, outBufs_{};
    Steinberg::Vst::ParameterChanges inChanges_{64}, outChanges_{64};
    MoveQueue toAudio_, toUi_;
    Steinberg::Vst::ProcessContext* ctx_ = nullptr;
};

// The hosted plug-in's own editor in a window of its own (Windows). Elsewhere open() returns false.
class InsertEditorWindow {
public:
    InsertEditorWindow();
    ~InsertEditorWindow();
    InsertEditorWindow(const InsertEditorWindow&) = delete;
    InsertEditorWindow& operator=(const InsertEditorWindow&) = delete;
    bool open(HostedInsert& insert, void* ownerWindow, const std::string& title);
    void close();
    bool isOpen() const noexcept;
    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

} // namespace hem::cmatrix
