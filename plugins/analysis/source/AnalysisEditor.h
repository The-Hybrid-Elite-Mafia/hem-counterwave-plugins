// HEM Analysis Meters - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "AnalysisController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <string>

namespace hem::analysis {

// Everything the panel shows comes from here: host parameters and what the processor measured.
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual const DisplayData& display() const = 0;
};

class MapView;
class DnaView;
class NeedleView;
class ReadoutView;
class MetersView;

// The faceplate: background, controls and live displays. Built by the editor, and by the snapshot tool (offscreen).
struct AnalysisPanel {
    VSTGUI::CViewContainer* root = nullptr;
    std::array<VSTGUI::CControl*, kNumParams> controls{};
    hem::ui::LampButton* resetBtn = nullptr;
    MapView* map = nullptr;
    DnaView* dna = nullptr;
    NeedleView* needleL = nullptr;
    NeedleView* needleR = nullptr;
    ReadoutView* readL = nullptr;
    ReadoutView* readR = nullptr;
    MetersView* meters = nullptr;
    ReadoutView* budget = nullptr;
    ReadoutView* dnaUsed = nullptr;
    bool resetLit = false;

    static AnalysisPanel build(const PanelData& data, VSTGUI::IControlListener* listener);
    void refresh(const PanelData& data);
    void showReadout(const std::string& text);

    std::string readoutText;
    std::chrono::steady_clock::time_point readoutUntil{};
};

std::string formatValue(Steinberg::Vst::ParamID id, double normalized);
double snapNorm(Steinberg::Vst::ParamID id, double normalized); // stepped controls land on their positions

class AnalysisEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit AnalysisEditor(AnalysisController* ctl);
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
    AnalysisController* ctl_;
    AnalysisPanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    int tick_ = 0;
};

} // namespace hem::analysis
