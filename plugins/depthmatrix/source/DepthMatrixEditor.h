// HEM DepthMatrix - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DepthMatrixController.h"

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

namespace hem::dmatrix {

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
    std::function<void()> save, ab, undo, redo;
    std::function<void(bool)> manual;    // TRIGGER MANUAL pressed (true) / released (false)
};

class Readout;
class LedMeter;
class PresetWindow;
class AbLabel;
class HelpOverlay;
class TriggerLamp;

struct DepthMatrixPanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::vector<std::pair<VSTGUI::CControl*, Steinberg::Vst::ParamID>> controls; // every control and the parameter it shows
    // delay editor: one knob set per delay (only the selected tab's is shown); TIME knobs swap to note knobs with SYNC
    struct DelaySet {
        VSTGUI::CControl *time1 = nullptr, *time2 = nullptr, *div1 = nullptr, *div2 = nullptr, *feedback = nullptr, *offset = nullptr,
                         *depth = nullptr, *rate = nullptr, *sync = nullptr, *menu = nullptr;
    };
    std::array<DelaySet, kDelays> delay{};
    std::array<std::array<VSTGUI::CControl*, kReverbStride>, kReverbs> reverb{};
    std::array<Readout*, 6> delayRead{};   // TIME 1, TIME 2, FEEDBACK, OFFSET, MOD DEPTH, MOD RATE
    Readout* divRead = nullptr;
    Readout* delayTitle = nullptr;
    std::array<Readout*, kReverbStride> reverbRead{};
    Readout* ensRead = nullptr;
    std::array<std::array<Readout*, kSends>, kDelays> matrixRead{};
    std::array<Readout*, kStrips> hpRead{}, lpRead{};
    std::array<Readout*, 3> ioRead{};      // INPUT, OUTPUT, WET / DRY
    std::array<LedMeter*, 4> meters{};     // input L R, output L R
    TriggerLamp* trigLamp = nullptr;
    PresetWindow* preset = nullptr;
    AbLabel* abLabel = nullptr;
    HelpOverlay* help = nullptr;

    static DepthMatrixPanel build(const PanelData& data, VSTGUI::IControlListener* listener, const PanelActions& actions);
    // dt: seconds since the last refresh (meter ballistics); <= 0 jumps the meters straight to the value
    void refresh(const PanelData& data, double dt);
    void showHelp(bool on);
    void flash(const std::string& text); // a short message in the PRESET window

    std::array<double, 4> meterLevel{-80.0, -80.0, -80.0, -80.0};
    std::string flashText;
    std::chrono::steady_clock::time_point flashUntil{};
};

// The text a readout box shows for a parameter (also used for the host's value display of the same values).
std::string readoutText(Steinberg::Vst::ParamID id, double normalized);

class DepthMatrixEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit DepthMatrixEditor(DepthMatrixController* ctl);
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
    DepthMatrixController* ctl_;
    DepthMatrixPanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    std::chrono::steady_clock::time_point lastTick_{};
};

} // namespace hem::dmatrix
