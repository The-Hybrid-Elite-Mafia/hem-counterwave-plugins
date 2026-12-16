// HEM GraphicForge - VST3 edit controller: parameters, factory + user presets, A/B compare, undo / redo.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "GraphicForgeIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <array>
#include <string>
#include <vector>

namespace hem::gforge {

using Snapshot = std::array<double, kSnapshotParams>;

class GraphicForgeController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new GraphicForgeController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

    // ---- UI-thread helpers used by the faceplate
    void edit(Steinberg::Vst::ParamID id, double normalized);   // begin / perform / end, like a knob move
    Snapshot snapshot() const;
    void applySnapshot(const Snapshot& s);
    // undo / redo: the editor records the state before every gesture
    void recordUndo();
    bool undo();
    bool redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    // A / B compare: two independent settings; pressing A/B stores the current one and recalls the other
    void toggleAB();
    int activeSlot() const { return abSlot_; }
    // presets: the factory list first, then the user's saved ones (files in the user preset folder)
    void rescanUserPresets();
    int presetCount() const { return kNumFactory + static_cast<int>(user_.size()); }
    std::string presetName(int i) const;
    void loadPreset(int i);
    int currentPreset() const;
    bool presetModified() const;
    int saveUserPreset(); // returns the new preset's number, or -1 if the file could not be written
    std::string userPresetFolder() const;
    void sendReset(int what);

private:
    struct UserPreset {
        std::string name;
        Snapshot values{};
    };
    Snapshot presetValues(int i) const;
    std::vector<Snapshot> undo_, redo_;
    std::array<Snapshot, 2> ab_{};
    std::array<bool, 2> abValid_{};
    int abSlot_ = 0;
    std::vector<UserPreset> user_;
};

} // namespace hem::gforge
