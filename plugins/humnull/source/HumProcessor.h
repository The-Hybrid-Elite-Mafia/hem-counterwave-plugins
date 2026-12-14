// HEM Hum Null - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HumCore.h"
#include "HumIds.h"
#include "RtFft.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <complex>
#include <memory>
#include <vector>

namespace hem::hum {

class HumProcessor final : public Steinberg::Vst::AudioEffect {
public:
    HumProcessor();
    ~HumProcessor() override;

    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IAudioProcessor*>(new HumProcessor()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 symbolicSampleSize) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override { return 0; }
    Steinberg::uint32 PLUGIN_API getTailSamples() override { return 0; }
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    HumCore& core() noexcept { return *core_; } // tests
    // Builds the display block (spectra in/out, harmonic lines, lock state) from the engine's scope. UI thread.
    void makeDisplay(float* out /* kDisplayFloats */);

private:
    void readParameterChanges(Steinberg::Vst::IParameterChanges* changes);
    void writeOutputs(Steinberg::Vst::IParameterChanges* out, int frames);
    void prepareCore();
    void prepareDisplay();

    std::unique_ptr<HumCore> core_;
    std::atomic<double> p_[kNumParams]{};
    double sampleRate_ = 48000.0;
    int channels_ = 2;
    int outCounter_ = 0;
    // display work buffers (UI thread; sized in prepareDisplay)
    rt::RtFft fft_;
    std::vector<double> win_;
    std::vector<float> scopeIn_, scopeOut_;
    std::vector<std::complex<double>> work_;
    std::vector<int> bandLo_, bandHi_;
    double displayFs_ = 0.0;
};

} // namespace hem::hum
