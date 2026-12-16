// HEM Elite Rack - generic VST3 audio processor: hosts one Engine, applies parameter changes, latency-matched bypass,
// answers the faceplate's telemetry polls.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackPlugin.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <memory>
#include <vector>

namespace hem::rack {

inline constexpr const char* kMsgPoll = "HEMRackPoll";     // controller -> processor (UI thread): send telemetry
inline constexpr const char* kMsgSnap = "HEMRackSnap";     // processor -> controller: binary "data" = float[n]
inline constexpr const char* kMsgAction = "HEMRackAction"; // controller -> processor: int "id"

class RackProcessor : public Steinberg::Vst::AudioEffect {
public:
    explicit RackProcessor(const PluginInfo& info);
    ~RackProcessor() override;

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 symbolicSampleSize) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // test access
    Engine& engine() { return *engine_; }
    double paramNorm(int i) const { return norm_[static_cast<std::size_t>(i)].load(); }

private:
    void prepareEngine();
    void applyChanged();

    const PluginInfo& info_;
    std::unique_ptr<Engine> engine_;
    std::unique_ptr<std::atomic<double>[]> norm_;   // params + bypass (last)
    std::vector<double> applied_;                   // value the engine last saw (audio thread)
    std::atomic<uint32_t> dirty_{1};
    std::atomic<int> pendingAction_{-1};
    int nParams_ = 0;
    double sampleRate_ = 48000.0;
    int maxBlock_ = 4096;
    int channels_ = 2;
    int latency_ = 0;
    // latency-matched dry path for the bypass crossfade
    std::vector<std::vector<float>> dryLine_;
    std::vector<std::vector<float>> wetBuf_;
    int dryPos_ = 0, dryLen_ = 1;
    float bypassMix_ = 0.0f;                        // 0 = engine, 1 = dry
    Telemetry telemetry_;
    std::vector<float> snap_;
};

} // namespace hem::rack
