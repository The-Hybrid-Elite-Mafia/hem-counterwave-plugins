// HEM Haze Clean - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HazeIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <array>
#include <functional>

namespace hem::haze {

// What the processor last reported for the screen (UI thread).
struct DisplayData {
    std::array<float, HazeCore::kDisplayBands> inDb{}, outDb{}, floorDb{};
    double latencySamples = 0.0, sampleRate = 48000.0;
    bool valid = false;
};

class HazeController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new HazeController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    void requestDisplay();
    const DisplayData& display() const noexcept { return disp_; }

private:
    DisplayData disp_;
};

} // namespace hem::haze
