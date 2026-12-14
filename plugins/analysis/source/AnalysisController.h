// HEM Analysis Meters - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "AnalysisIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

namespace hem::analysis {

// What the processor last reported (UI thread).
struct DisplayData {
    Live live;
    Snapshot snap;
    double sampleRate = 48000.0;
    bool valid = false;
};

class AnalysisController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new AnalysisController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    void requestDisplay(bool withSnapshot);
    void requestReset();
    const DisplayData& display() const noexcept { return disp_; }

private:
    DisplayData disp_;
};

} // namespace hem::analysis
