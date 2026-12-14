// HEM Sibilance Zero - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "SibilanceIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <array>
#include <functional>

namespace hem::sib {

// What the processor last reported for the screen (UI thread).
struct DisplayData {
    std::array<float, SibilanceCore::kDisplayBands> specDb{}, gainDb{};
    double latencySamples = 0.0, lookahead = 0.0, sampleRate = 48000.0, framesCut = 0.0;
    bool valid = false;
};

class SibilanceController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new SibilanceController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) override;

    void requestDisplay();
    const DisplayData& display() const noexcept { return disp_; }

private:
    DisplayData disp_;
};

} // namespace hem::sib
