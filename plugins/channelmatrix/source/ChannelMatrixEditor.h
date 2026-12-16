// HEM ChannelMatrix - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChannelMatrixController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/cvstguitimer.h"

#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace hem::cmatrix {

// Everything the panel shows comes from here (host parameters, measured outputs, presets, channels, the INSERT).
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual std::string presetLabel() const = 0;
    virtual int abSlot() const = 0;
    virtual int channel() const = 0;                  // this ChannelMatrix's CH number
    virtual std::vector<int> channels() const = 0;    // every open ChannelMatrix, ascending
    virtual int partners() const = 0;                 // other channels linked with this one right now
    virtual std::string insertName() const = 0;       // empty = nothing loaded
    virtual std::string insertError() const = 0;
    virtual int insertLatency() const = 0;            // samples
};

// What the plate's own buttons do (the editor wires these to the controller; the snapshot tool leaves them empty).
struct PanelActions {
    std::function<void(int)> stepPreset;                          // -1 / +1
    std::function<std::vector<std::string>()> presetNames;        // the PRESET list
    std::function<void(int)> loadPreset;
    std::function<void()> save, ab, undo, redo;
    std::function<void(Steinberg::Vst::ParamID, double)> edit;    // a one-off change (with UNDO): dropdowns, GROUP, tabs
    std::function<std::vector<std::string>()> pluginNames;        // the INSERT list (scanned VST3 effects)
    std::function<void(int)> chooseInsert;                        // index into pluginNames, -1 = remove the insert
    std::function<int()> rescan;                                  // returns how many plug-ins were found
    std::function<bool()> openInsert;                             // the inserted plug-in's own window
    std::function<bool(int, int)> copy;                           // COPY: from CH, to CH
};

enum class HelpPage { None = -1, Guide = 0, Link, Copy, ExtSc };

class Readout;
class GrMeter;
class OutMeter;
class VuNeedle;
class OrderStrip;
class PresetWindow;
class AbLabel;
class HelpOverlay;
class HelpTab;
class DropBox;
class GroupButton;
class InsertBox;

struct PanelState {           // editor-only choices (not saved with the project)
    int copyFrom = 0, copyTo = 0; // 0 = not chosen yet (this channel / the next one)
    HelpPage page = HelpPage::None;
    bool peakReset = false;
    std::string flashText;        // a short message in the PRESET window
    std::chrono::steady_clock::time_point flashUntil{};
    void flash(const std::string& text) {
        flashText = text;
        flashUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1600);
    }
};

struct ChannelMatrixPanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::vector<std::pair<VSTGUI::CControl*, Steinberg::Vst::ParamID>> controls; // every control and the parameter it shows
    std::vector<std::pair<Readout*, Steinberg::Vst::ParamID>> readouts;
    std::vector<std::pair<VSTGUI::CView*, Steinberg::Vst::ParamID>> needsOn;     // greyed while that switch is off
    std::vector<VSTGUI::CView*> neverUsed;                                       // DUAL on PRE / EQ / INSERT
    DropBox *dropSlope = nullptr, *dropInsert = nullptr, *dropInsSc = nullptr, *dropFrom = nullptr, *dropTo = nullptr,
            *dropKeySource = nullptr, *dropKeyChannel = nullptr;
    std::array<GrMeter*, 2> gr{};
    OutMeter* outMeter = nullptr;
    VuNeedle* vu = nullptr;
    OrderStrip* order = nullptr;
    PresetWindow* preset = nullptr;
    AbLabel* abLabel = nullptr;
    HelpOverlay* help = nullptr;
    std::array<HelpTab*, 4> tabs{};
    GroupButton* group = nullptr;
    InsertBox* insert = nullptr;
    std::shared_ptr<PanelState> state;

    static ChannelMatrixPanel build(const PanelData& data, VSTGUI::IControlListener* listener, const PanelActions& actions);
    // dt: seconds since the last refresh (meter ballistics); <= 0 jumps the meters straight to the value
    void refresh(const PanelData& data, double dt);
    void showHelp(HelpPage page);
    void flash(const std::string& text); // a short message in the PRESET window

    std::array<double, 2> grLevel{0.0, 0.0};
    std::array<double, 2> outLevel{-80.0, -80.0};
    std::array<double, 2> outHold{-80.0, -80.0};
};

class ChannelMatrixEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit ChannelMatrixEditor(ChannelMatrixController* ctl);
    ~ChannelMatrixEditor() override;
    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
    void PLUGIN_API close() override;

    void valueChanged(VSTGUI::CControl* control) override;
    void controlBeginEdit(VSTGUI::CControl* control) override;
    void controlEndEdit(VSTGUI::CControl* control) override;

    double param(Steinberg::Vst::ParamID id) const override;
    std::string presetLabel() const override;
    int abSlot() const override;
    int channel() const override;
    std::vector<int> channels() const override;
    int partners() const override;
    std::string insertName() const override;
    std::string insertError() const override;
    int insertLatency() const override;

private:
    void onTimer();
    ChannelMatrixController* ctl_;
    ChannelMatrixPanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    std::chrono::steady_clock::time_point lastTick_{};
    void* parentWindow_ = nullptr;
};

} // namespace hem::cmatrix
