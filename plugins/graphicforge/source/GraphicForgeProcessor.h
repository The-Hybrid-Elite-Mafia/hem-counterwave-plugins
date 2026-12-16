// HEM GraphicForge - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "GraphicForgeCore.h"
#include "GraphicForgeIds.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <memory>

namespace hem::gforge {

class GraphicForgeProcessor final : public Steinberg::Vst::AudioEffect {
public:
    GraphicForgeProcessor();
    ~GraphicForgeProcessor() override;

    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IAudioProcessor*>(new GraphicForgeProcessor()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 symbolicSampleSize) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override { return 0; }
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    GraphicForgeCore& core() noexcept { return *core_; } // tests

private:
    void readParameterChanges(Steinberg::Vst::IParameterChanges* changes);
    void writeOutputs(Steinberg::Vst::IParameterChanges* out, int frames);

    std::unique_ptr<GraphicForgeCore> core_;
    std::atomic<double> p_[kNumParams]{};
    double sampleRate_ = 48000.0;
    int channels_ = 2;
    int outCounter_ = 0;
    float peakAcc_[2]{};
};

} // namespace hem::gforge
