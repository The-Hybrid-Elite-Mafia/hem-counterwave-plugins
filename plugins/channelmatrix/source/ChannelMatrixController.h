// HEM ChannelMatrix - VST3 edit controller: parameters, presets, A/B, undo / redo, CHANNEL LINK + COPY between
// ChannelMatrix channels, and the INSERT slot (plug-in list, load / unload, the inserted plug-in's own editor).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChannelMatrixIds.h"
#include "InsertHost.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace hem::cmatrix {

class ChannelMatrixController final : public Steinberg::Vst::EditControllerEx1 {
public:
    ChannelMatrixController();
    ~ChannelMatrixController() override;
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new ChannelMatrixController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* other) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

    // ---- UI-thread helpers used by the faceplate
    void edit(Steinberg::Vst::ParamID id, double normalized); // begin / perform / end, like a knob move (follows CHANNEL LINK)
    void perform(Steinberg::Vst::ParamID id, double normalized); // one step of a drag inside begin / end edit (follows CHANNEL LINK)
    double value(Steinberg::Vst::ParamID id) const { return const_cast<ChannelMatrixController*>(this)->getParamNormalized(id); }
    Snapshot snapshot() const;
    void applySnapshot(const Snapshot& s);
    void recordUndo();
    bool undo();
    bool redo();
    void toggleAB();
    int activeSlot() const { return abSlot_; }
    void rescanUserPresets();
    int presetCount() const { return kNumFactory + static_cast<int>(user_.size()); }
    std::string presetName(int i) const;
    void loadPreset(int i);
    int currentPreset() const;
    bool presetModified() const;
    int saveUserPreset();
    std::string userPresetFolder() const;

    // ---- CHANNEL LINK / COPY (every ChannelMatrix open in this program)
    int channelNumber() const { return channel_; }                 // CH 1, CH 2 ... in the order they were opened
    static std::vector<int> openChannels();                         // their numbers, ascending
    bool linkedParam(Steinberg::Vst::ParamID id) const;             // inside this channel's LINK SCOPE + FOCUS
    int linkedPartners() const;                                     // how many other channels share the link group now
    bool copyChannel(int fromChannel, int toChannel) const;         // copies the LINK SCOPE settings (CH number; 0 = this one)

    // ---- INSERT
    const std::vector<PluginEntry>& pluginList() const { return plugins_; }
    std::string scanReport() const { return scanReport_; }
    void rescanPlugins();                                           // walks the VST3 folders, refreshes the cache
    void requestInsert(const PluginEntry& e);                       // the processor loads it (on this thread)
    void requestUnloadInsert();
    std::int64_t insertId() const { return insertId_; }
    const std::string& insertName() const { return insertName_; }
    const std::string& insertPath() const { return insertPath_; }
    const std::string& insertError() const { return insertError_; }
    int insertLatency() const { return insertLatency_; }
    bool openInsertEditor(void* ownerWindow);                       // Windows: the inserted plug-in's own editor
    void closeInsertEditor();
    bool insertEditorOpen() const { return insertWindow_.isOpen(); }
    void idle();                                                    // faceplate timer: meters of the inserted plug-in
    std::function<void()> onInsertChanged;                          // the faceplate refreshes the INSERT panel

private:
    struct UserPreset {
        std::string name;
        Snapshot values{};
    };
    Snapshot presetValues(int i) const;
    void sendSimple(const char* id);
    void linkOut(Steinberg::Vst::ParamID id, double v);

    std::vector<Snapshot> undo_, redo_;
    std::array<Snapshot, 2> ab_{};
    std::array<bool, 2> abValid_{};
    int abSlot_ = 0;
    std::vector<UserPreset> user_;
    int channel_ = 0;
    bool linking_ = false;
    std::vector<PluginEntry> plugins_;
    std::string scanReport_;
    std::int64_t insertId_ = 0;
    std::string insertName_, insertPath_, insertError_;
    int insertLatency_ = 0;
    InsertEditorWindow insertWindow_;
};

} // namespace hem::cmatrix
