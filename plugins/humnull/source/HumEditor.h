// HEM Hum Null - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "HumController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <string>

namespace hem::hum {

// Everything the panel shows comes from here: host parameters (controls + measured outputs) and the live display data.
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual const DisplayData& display() const = 0;
};

class HumScreen;
class HumMeters;
class HumLines;
class HumLamp;

// The faceplate: background, controls and live displays. Built by the editor, and by the snapshot tool (offscreen).
struct HumPanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::array<VSTGUI::CControl*, kNumParams> controls{};
    hem::ui::LampButton* lockBtn = nullptr;
    HumScreen* screen = nullptr;
    HumMeters* meters = nullptr;
    HumLines* lines = nullptr;
    HumLamp* whineLamp = nullptr;

    static HumPanel build(const PanelData& data, VSTGUI::IControlListener* listener);
    void refresh(const PanelData& data);
    void showReadout(const std::string& text);

    std::string readoutText;
    std::chrono::steady_clock::time_point readoutUntil{};
};

std::string formatValue(Steinberg::Vst::ParamID id, double normalized);
// Stepped parameters (BASE FREQ, HARMONICS) snap to their steps.
double snapValue(Steinberg::Vst::ParamID id, double normalized);

class HumEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit HumEditor(HumController* ctl);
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
    HumController* ctl_;
    HumPanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace hem::hum
