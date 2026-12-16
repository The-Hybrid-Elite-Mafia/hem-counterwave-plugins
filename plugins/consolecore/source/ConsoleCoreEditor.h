// HEM ConsoleCore - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ConsoleCoreController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace hem::ccore {

// Everything the panel shows comes from here (host parameters, measured outputs, preset / A-B state).
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual std::string presetLabel() const = 0;
    virtual int abSlot() const = 0;
};

// What the plate's own buttons do (the editor wires these to the controller; the snapshot tool leaves them empty).
struct PanelActions {
    std::function<void(int)> stepPreset; // -1 / +1
    std::function<void()> save, ab, undo, redo, clipReset;
    std::function<void(int)> setOrder;   // POST EQ: a new SIGNAL ORDER index
};

class Readout;
class GrMeter;
class OutMeter;
class VuNeedle;
class ClipLamp;
class OrderStrip;
class LitButton;
class PresetWindow;
class AbLabel;
class HelpOverlay;

struct ConsoleCorePanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::vector<std::pair<VSTGUI::CControl*, Steinberg::Vst::ParamID>> controls; // every control and the parameter it shows
    std::vector<std::pair<Readout*, Steinberg::Vst::ParamID>> readouts;
    VSTGUI::CControl* driveKnob = nullptr;
    VSTGUI::CControl* widthKnob = nullptr;
    std::array<GrMeter*, 2> gr{};
    OutMeter* outMeter = nullptr;
    VuNeedle* vu = nullptr;
    ClipLamp* clip = nullptr;
    OrderStrip* order = nullptr;
    LitButton* postEq = nullptr;
    LitButton* reset = nullptr;
    PresetWindow* preset = nullptr;
    AbLabel* abLabel = nullptr;
    HelpOverlay* help = nullptr;

    static ConsoleCorePanel build(const PanelData& data, VSTGUI::IControlListener* listener, const PanelActions& actions);
    // dt: seconds since the last refresh (meter ballistics); <= 0 jumps the meters straight to the value
    void refresh(const PanelData& data, double dt);
    void showHelp(bool on);
    void flash(const std::string& text); // a short message in the PRESET window

    std::array<double, 2> grLevel{0.0, 0.0};
    double outLevel = -80.0;
    std::string flashText;
    std::chrono::steady_clock::time_point flashUntil{};
};

// The text a readout box shows for a parameter (also the host's value display of the same values).
std::string readoutText(Steinberg::Vst::ParamID id, double normalized);

class ConsoleCoreEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit ConsoleCoreEditor(ConsoleCoreController* ctl);
    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
    void PLUGIN_API close() override;

    void valueChanged(VSTGUI::CControl* control) override;
    void controlBeginEdit(VSTGUI::CControl* control) override;
    void controlEndEdit(VSTGUI::CControl* control) override;

    double param(Steinberg::Vst::ParamID id) const override;
    std::string presetLabel() const override;
    int abSlot() const override;

private:
    void onTimer();
    ConsoleCoreController* ctl_;
    ConsoleCorePanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    std::chrono::steady_clock::time_point lastTick_{};
};

} // namespace hem::ccore
