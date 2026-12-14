// HEM Declip Live - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "DeclipController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <string>

namespace hem::declip {

// Everything the panel shows comes from here: host parameters (controls + measured outputs) and the live display data.
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual const DisplayData& display() const = 0;
};

class DeclipScreen;
class DeclipMetersIn;
class DeclipMetersOut;
class DeclipLatency;

// The faceplate: background, controls and live displays. Built by the editor, and by the snapshot tool (offscreen).
struct DeclipPanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::array<VSTGUI::CControl*, kNumParams> controls{};
    hem::ui::LampButton* lockBtn = nullptr;
    DeclipScreen* screen = nullptr;
    DeclipMetersIn* metersIn = nullptr;
    DeclipMetersOut* metersOut = nullptr;
    DeclipLatency* latency = nullptr;

    static DeclipPanel build(const PanelData& data, VSTGUI::IControlListener* listener);
    void refresh(const PanelData& data);
    void showReadout(const std::string& text);

    std::string readoutText;
    std::chrono::steady_clock::time_point readoutUntil{};
};

std::string formatValue(Steinberg::Vst::ParamID id, double normalized);

class DeclipEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit DeclipEditor(DeclipController* ctl);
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
    DeclipController* ctl_;
    DeclipPanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace hem::declip
