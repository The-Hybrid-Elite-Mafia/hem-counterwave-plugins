// HEM CounterWave Render - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RenderCore.h"
#include "RenderIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <cstdint>
#include <functional>
#include <string>

namespace hem::render {

class RenderController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new RenderController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // editor side
    void requestSnapshot();                      // UI thread, sends the request to the processor
    const Snapshot& snapshot() const noexcept { return snap_; }
    std::uint64_t snapshotRevision() const noexcept { return rev_; }
    bool hasSnapshot() const noexcept { return haveSnap_; }
    void editorClosed() { onSnapshot_ = nullptr; }
    void setSnapshotListener(std::function<void()> fn) { onSnapshot_ = std::move(fn); }
    // starts a host edit gesture for a parameter and sets it (used by the momentary buttons)
    void pressButton(Steinberg::Vst::ParamID id, bool down);
    // PRIVATE BUILD: AI pack folder (UTF-8), kept with the project and sent to the processor
    void setAiPackDir(const std::string& dir);
    const std::string& aiPackDir() const noexcept { return aiPackDir_; }

private:
    Snapshot snap_;
    std::uint64_t rev_ = 0;
    bool haveSnap_ = false;
    std::function<void()> onSnapshot_;
    std::string aiPackDir_;
};

} // namespace hem::render
