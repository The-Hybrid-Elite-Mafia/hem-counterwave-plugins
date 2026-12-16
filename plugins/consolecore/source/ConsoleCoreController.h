// HEM ConsoleCore - VST3 edit controller: parameters, factory + user presets, A/B compare, undo / redo.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ConsoleCoreIds.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <array>
#include <string>
#include <vector>

namespace hem::ccore {

class ConsoleCoreController final : public Steinberg::Vst::EditControllerEx1 {
public:
    static Steinberg::FUnknown* createInstance(void*) { return static_cast<Steinberg::Vst::IEditController*>(new ConsoleCoreController()); }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

    // ---- UI-thread helpers used by the faceplate
    void edit(Steinberg::Vst::ParamID id, double normalized); // begin / perform / end, like a knob move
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
    int saveUserPreset(); // returns the new preset's number, or -1 if the file could not be written
    std::string userPresetFolder() const;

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

} // namespace hem::ccore
