// HEM Elite Rack - everything that defines one rack plugin: name, ids, parameters, presets, engine, faceplate.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "RackParams.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hem::rack {

class UiBuilder; // RackEditor.h (VSTGUI side only)

inline constexpr uint32_t kMidiCcBase = 0x10000; // ParamID of MIDI CC 0 when PluginInfo::midiLearn

struct PluginInfo {
    std::string name;                  // "HEM Parametric EQ"
    std::string category;              // VST3 sub-category string, e.g. "Fx|EQ"
    uint32_t processorUid[4]{};
    uint32_t controllerUid[4]{};
    std::vector<Param> params;         // index = parameter id (append only: saved projects store by index)
    std::vector<Preset> presets;
    bool sidechain = false;            // second stereo input bus "Side-chain"
    bool midiIn = false;               // a MIDI input (event bus "MIDI In"): notes reach Engine::midiEvent()
    bool midiOut = false;              // a MIDI output (event bus "MIDI Out"): notes from Engine::midiOutEvent()
    // MIDI LEARN: a MIDI input bus whose 128 controllers (CC 0-127, any channel) the controller maps (IMidiMapping) to
    // hidden parameters kMidiCcBase + cc; their moves reach Engine::midiCC(cc, 0..1)
    bool midiLearn = false;
    std::function<std::unique_ptr<Engine>()> makeEngine;
    void (*buildUi)(UiBuilder&) = nullptr;
    // the faceplate's HELP page: one line per entry ("" = blank line); also the source for the manual's quick guide
    std::vector<std::string> help;
    // generic "every control does something" test: settings applied first (so e.g. a band's FREQ is audible because
    // its GAIN is up), and parameters proven by the plugin's own engine tests instead (with the reason in a comment)
    std::vector<std::pair<int, double>> testSetup;
    std::vector<int> testSkip;
};

// Each plugin defines this once (Plugin.cpp).
const PluginInfo& pluginInfo();

// Engine-side helper: push every parameter's default to a fresh engine (tests and prepare()).
inline void applyDefaults(const PluginInfo& info, Engine& e) {
    for (std::size_t i = 0; i < info.params.size(); ++i) e.setParam(static_cast<int>(i), info.params[i].def);
}

} // namespace hem::rack
