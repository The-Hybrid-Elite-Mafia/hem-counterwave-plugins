// HEM ChannelMatrix - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChannelMatrixEngine.h"
#include "ChannelMatrixIds.h"
#include "InsertHost.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <memory>
#include <string>

namespace hem::cmatrix {

class ChannelMatrixProcessor final : public Steinberg::Vst::AudioEffect {
public:
    ChannelMatrixProcessor();
    ~ChannelMatrixProcessor() override;

    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IAudioProcessor*>(new ChannelMatrixProcessor()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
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

    // UI thread (also used by the tests): load / unload the INSERT plug-in
    bool loadInsert(const PluginEntry& entry, std::string& err);
    void unloadInsert();
    const ChannelMatrixEngine& engine() const noexcept { return *engine_; }
    std::shared_ptr<HostedInsert> insert() const { return owned_; }

private:
    void readParameterChanges(Steinberg::Vst::IParameterChanges* changes);
    void writeOutputs(Steinberg::Vst::IParameterChanges* out, int frames);
    void swapInsert(std::shared_ptr<HostedInsert> next); // audio-safe exchange
    void announceInsert(const std::string& error = {});  // tell the controller what is loaded

    std::unique_ptr<ChannelMatrixEngine> engine_;
    std::atomic<double> p_[kNumParams]{};
    double sampleRate_ = 48000.0;
    int channels_ = 2;
    int outCounter_ = 0;
    float inAcc_[2]{}, outAcc_[2]{}, bandAcc_[2]{}, compAcc_ = 0.0f, gateAcc_ = 0.0f;
    // the INSERT: the controller side owns nothing; the audio thread reads active_ while audioBusy_ is set
    std::shared_ptr<HostedInsert> owned_, retired_;
    std::int64_t insertId_ = 0;
    std::atomic<HostedInsert*> active_{nullptr};
    std::atomic<bool> audioBusy_{false};
};

} // namespace hem::cmatrix
