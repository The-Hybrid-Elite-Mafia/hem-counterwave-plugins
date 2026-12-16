// HEM Elite Rack - generic VST3 edit controller + editor (faceplate).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackPlugin.h"

#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include "RackWav.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hem::rack {

class RackController;
// the faceplate window (RackEditor.cpp; tests link a stub that returns nullptr)
Steinberg::IPlugView* makeRackEditor(RackController* c);

class RackController : public Steinberg::Vst::EditControllerEx1, public Steinberg::Vst::IMidiMapping {
public:
    // MIDI LEARN plugins: CC 0-127 on any channel -> hidden parameter kMidiCcBase + cc
    Steinberg::tresult PLUGIN_API getMidiControllerAssignment(Steinberg::int32 busIndex, Steinberg::int16 channel,
                                                              Steinberg::Vst::CtrlNumber midiControllerNumber, Steinberg::Vst::ParamID& id) override;
    OBJ_METHODS(RackController, EditControllerEx1)
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IMidiMapping)
    END_DEFINE_INTERFACES(EditControllerEx1)
    REFCOUNT_METHODS(EditControllerEx1)

    explicit RackController(const PluginInfo& info) : info_(info) {}
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;
    Steinberg::tresult PLUGIN_API terminate() override;

    const PluginInfo& info() const { return info_; }
    float tele(int slot) const { return (slot >= 0 && slot < static_cast<int>(tele_.size())) ? tele_[static_cast<std::size_t>(slot)] : 0.0f; }
    void poll(int count);
    void sendAction(int id);

    // faceplate studio bar: audition a WAV through the plugin, render it to a file with the current settings
    bool loadAudio(const std::string& path, std::string& err);
    void transport(int cmd);                    // 0 pause, 1 play, 2 rewind
    bool hasAudio() const { return !src_.l.empty(); }
    std::string audioName() const { return srcName_; }
    std::string audioDir() const { return srcDir_; }
    // renders the loaded file through a fresh engine on a worker thread; delta = also write what the plugin changed
    bool startExport(const std::string& path, bool delta, std::string& err);
    std::string exportStatus() const;           // "" when idle
    double editorZoom = 0.70;                   // SIZE button choice (kept while the plugin is loaded)
private:
    void exportJob(std::string path, bool delta, std::vector<double> plain);
    const PluginInfo& info_;
    std::vector<float> tele_;
    int knownLatency_ = -1;
    WavAudio src_;
    std::string srcName_, srcDir_;
    std::thread exp_;
    std::atomic<bool> expBusy_{false};
    std::atomic<float> expProgress_{0.0f};
    mutable std::mutex expMx_;
    std::string expMsg_;
};

} // namespace hem::rack
