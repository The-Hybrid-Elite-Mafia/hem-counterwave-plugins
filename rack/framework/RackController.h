// HEM Elite Rack - generic VST3 edit controller + editor (faceplate).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackPlugin.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <vector>

namespace hem::rack {

class RackController;
// the faceplate window (RackEditor.cpp; tests link a stub that returns nullptr)
Steinberg::IPlugView* makeRackEditor(RackController* c);

class RackController : public Steinberg::Vst::EditControllerEx1 {
public:
    explicit RackController(const PluginInfo& info) : info_(info) {}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    const PluginInfo& info() const { return info_; }
    float tele(int slot) const { return (slot >= 0 && slot < static_cast<int>(tele_.size())) ? tele_[static_cast<std::size_t>(slot)] : 0.0f; }
    void poll(int count);
    void sendAction(int id);
private:
    const PluginInfo& info_;
    std::vector<float> tele_;
    int knownLatency_ = -1;
};

} // namespace hem::rack
