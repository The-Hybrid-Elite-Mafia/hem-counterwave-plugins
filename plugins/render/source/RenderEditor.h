// HEM CounterWave Render - faceplate editor (VSTGUI).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RenderController.h"

#include "HemViews.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <chrono>
#include <string>

namespace hem::render {

// Everything the panel shows comes from here: host parameters (controls + measured outputs) and the snapshot.
struct PanelData {
    virtual ~PanelData() = default;
    virtual double param(Steinberg::Vst::ParamID id) const = 0;
    virtual const Snapshot* snapshot() const = 0;
    virtual std::string aiPackDir() const { return {}; } // PRIVATE BUILD
};

class RenderScreen;
class RenderScope;
class RenderWave;
class RenderMeters;
class ChipSelector; // PRIVATE BUILD
class ChipButton;   // PRIVATE BUILD

// The faceplate: background, controls and live displays. Built by the editor, and by the snapshot tool (offscreen).
struct RenderPanel {
    VSTGUI::CViewContainer* root = nullptr; // owned by whoever adds it to a frame (or forgets it)
    std::array<VSTGUI::CControl*, 15> controls{}; // 13 faceplate controls + PRIVATE BUILD GAP METHOD, AI REBUILD
    hem::ui::LampButton* analyze = nullptr;
    hem::ui::LampButton* render = nullptr;
    hem::ui::NotBuiltKnob* space = nullptr;
    RenderScreen* screen = nullptr;
    RenderScope* scope = nullptr;
    RenderWave* wave = nullptr;
    RenderMeters* meters = nullptr;
    ChipButton* aiPack = nullptr; // PRIVATE BUILD

    static RenderPanel build(const PanelData& data, VSTGUI::IControlListener* listener);
    // Pulls the current values into every view (controls, lamps, screens, meters). blink = lamp blink phase.
    void refresh(const PanelData& data, bool blink);
    void showReadout(const std::string& text);
    void showMessage(const std::string& text);

    std::string readoutText, messageText;
    std::chrono::steady_clock::time_point readoutUntil{}, messageUntil{};
};

class RenderEditor final : public Steinberg::Vst::VSTGUIEditor, public VSTGUI::IControlListener, public PanelData {
public:
    explicit RenderEditor(RenderController* ctl);
    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
    void PLUGIN_API close() override;

    // IControlListener
    void valueChanged(VSTGUI::CControl* control) override;
    void controlBeginEdit(VSTGUI::CControl* control) override;
    void controlEndEdit(VSTGUI::CControl* control) override;

    // PanelData
    double param(Steinberg::Vst::ParamID id) const override;
    const Snapshot* snapshot() const override;
    std::string aiPackDir() const override;

private:
    void onTimer();
    RenderController* ctl_;
    RenderPanel panel_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    int tick_ = 0;
};

} // namespace hem::render
