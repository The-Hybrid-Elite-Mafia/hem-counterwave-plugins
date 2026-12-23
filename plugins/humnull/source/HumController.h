// HEM Hum Null - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HumIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <array>

namespace hem::hum {

// What the processor last reported for the screen (UI thread).
struct DisplayData {
    std::array<float, kDisplayBands> inDb{}, outDb{};
    std::array<float, kMaxHarm> harmDb{};
    std::array<bool, kMaxHarm> harmOn{};
    double f0 = 0.0, whineHz = 0.0, whineDb = -120.0, sampleRate = 48000.0, removedDb = -120.0;
    int locked = 0;
    int lowTone = 0; // HumCore::Low: 0 not sure yet, 1 hum, 2 moves like a bass note
    bool valid = false;
    void fromFloats(const float* f);
};

class HumController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new HumController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    void requestDisplay();
    const DisplayData& display() const noexcept { return disp_; }

private:
    DisplayData disp_;
};

} // namespace hem::hum
