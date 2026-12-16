// HEM GraphicForge - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "GraphicForgeController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <functional>
#include <string>

namespace hem::gforge {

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
    std::function<void()> save, ab, undo, redo, flat, trim, trimReset, clipReset;
};

class BandReadout;
class ValueReadout;
class PeakReadout;
class VuNeedle;
class PresetWindow;
class AbLabel;
class HelpOverlay;

struct GraphicForgePanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::array<VSTGUI::CControl*, kNumParams> controls{};      // one control per parameter (the IN / ON halves)
    std::array<VSTGUI::CControl*, 3> partners{};               // EQ OUT, ANALOG OFF (second half of a pair)
    std::array<BandReadout*, kBands> readouts{};
    ValueReadout* output = nullptr;
    PeakReadout* trim = nullptr;
    std::array<VuNeedle*, 2> vu{};
    PresetWindow* preset = nullptr;
    AbLabel* abLabel = nullptr;
    HelpOverlay* help = nullptr;
    hem::ui::HotSpot* saveSpot = nullptr;

    static GraphicForgePanel build(const PanelData& data, VSTGUI::IControlListener* listener, const PanelActions& actions);
    // dt: seconds since the last refresh (meter ballistics); <= 0 jumps the needles straight to the value
    void refresh(const PanelData& data, double dt);
    void showHelp(bool on);
    void flash(const std::string& text); // a short message in the PRESET window (saved, nothing to undo...)

    std::array<double, 2> needleDb{-80.0, -80.0};
    std::string flashText;
    std::chrono::steady_clock::time_point flashUntil{};
};

std::string formatValue(Steinberg::Vst::ParamID id, double normalized);

class GraphicForgeEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit GraphicForgeEditor(GraphicForgeController* ctl);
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
    GraphicForgeController* ctl_;
    GraphicForgePanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    std::chrono::steady_clock::time_point lastTick_{};
};

} // namespace hem::gforge
