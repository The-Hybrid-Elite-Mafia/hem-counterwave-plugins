// HEM CounterWave Render - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RenderCore.h"
#include "RenderIds.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <memory>

namespace hem::render {

class RenderProcessor final : public Steinberg::Vst::AudioEffect {
public:
    RenderProcessor();
    ~RenderProcessor() override;

    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IAudioProcessor*>(new RenderProcessor()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 symbolicSampleSize) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override { return 0; }
    Steinberg::uint32 PLUGIN_API getTailSamples() override { return 0; }
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    RenderCore& core() noexcept { return *core_; } // tests
    Settings settingsForTest() const noexcept { return currentSettings(); } // tests (PRIVATE BUILD state check)

private:
    Settings currentSettings() const noexcept;
    void readParameterChanges(Steinberg::Vst::IParameterChanges* changes);
    void writeOutputs(Steinberg::Vst::IParameterChanges* out, bool playing);

    std::unique_ptr<RenderCore> core_;
    // parameter values (normalised), written and read on the audio thread; setState may run on the UI thread
    std::atomic<double> p_[16]{}; // 13 + PRIVATE BUILD gap method, AI recipe + SPACE RECLAIM
    bool analyzeDown_ = false, renderDown_ = false;
    int outCounter_ = 0;
    double sampleRate_ = 48000.0;
    int channels_ = 2;
};

} // namespace hem::render
