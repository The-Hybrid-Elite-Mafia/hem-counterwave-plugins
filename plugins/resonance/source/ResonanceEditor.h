// HEM Resonance Guard - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ResonanceController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <string>

namespace hem::res {

// Everything the panel shows comes from here: host parameters (controls + measured outputs) and the live display data.
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual const DisplayData& display() const = 0;
};

class ResScreen;
class ResMeters;
class ResBudget;
class ResCount;

// The faceplate: background, controls and live displays. Built by the editor, and by the snapshot tool (offscreen).
struct ResonancePanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::array<VSTGUI::CControl*, kNumParams> controls{};
    hem::ui::LampButton* lockBtn = nullptr;
    ResScreen* screen = nullptr;
    ResMeters* meters = nullptr;
    ResBudget* budget = nullptr;
    ResCount* count = nullptr;

    static ResonancePanel build(const PanelData& data, VSTGUI::IControlListener* listener);
    void refresh(const PanelData& data);
    void showReadout(const std::string& text);

    std::string readoutText;
    std::chrono::steady_clock::time_point readoutUntil{};
};

std::string formatValue(Steinberg::Vst::ParamID id, double normalized);

class ResonanceEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit ResonanceEditor(ResonanceController* ctl);
    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
    void PLUGIN_API close() override;

    void valueChanged(VSTGUI::CControl* control) override;
    void controlBeginEdit(VSTGUI::CControl* control) override;
    void controlEndEdit(VSTGUI::CControl* control) override;

    double param(Steinberg::Vst::ParamID id) const override;
    const DisplayData& display() const override;

private:
    void onTimer();
    void setParam(Steinberg::Vst::ParamID id, double v);
    ResonanceController* ctl_;
    ResonancePanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace hem::res
