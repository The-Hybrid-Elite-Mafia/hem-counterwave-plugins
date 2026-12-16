// HEM Elite Rack - the faceplate editor window (VSTGUI): zooms the plate, polls telemetry ~30 times a second.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackController.h"
#include "RackUi.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cfileselector.h"
#include "vstgui/lib/cvstguitimer.h"

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VSTGUI;

namespace hem::rack {

// ------------------------------------------------------------------------------------------------ editor
class RackEditor : public VSTGUIEditor, public UiContext {
public:
    explicit RackEditor(RackController* c) : VSTGUIEditor(c), ctl_(c) {
        // the plate height is known only after building: build once to measure
        UiBuilder probe(*this, nullptr, nullptr);
        if (c->info().buildUi) c->info().buildUi(probe);
        height_ = probe.height();
        if (probe.plate()) probe.plate()->forget();
        ViewRect vr(0, 0, static_cast<int32>(kFrameW * c->editorZoom + 0.5), static_cast<int32>(height_ * c->editorZoom + 0.5));
        setRect(vr);
    }
    bool PLUGIN_API open(void* parent, const PlatformType& type) override {
        if (frame) return false;
        frame = new CFrame(CRect(0, 0, kFrameW, height_), this);
        auto frameBmp = makeOwned<CBitmap>("rack_frame.png");
        auto knobBmp = makeOwned<CBitmap>("rack_knob.png");
        UiBuilder b(*this, frameBmp, knobBmp);
        ctl_->info().buildUi(b);
        plate_ = b.plate();
        frame->addView(plate_);
        frame->setZoom(ctl_->editorZoom);
        frame->open(parent, type);
        timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) {
            ctl_->poll(Telemetry::kSlots);
            if (noteTicks_ > 0 && --noteTicks_ == 0) note_.clear(); // messages fade after ~4 s
            if (plate_) plate_->tickAll();
        }, 33);
        return true;
    }
    void PLUGIN_API close() override {
        timer_ = nullptr;
        plate_ = nullptr;
        if (frame) {
            frame->forget();
            frame = nullptr;
        }
    }

    // UiContext
    const PluginInfo& info() const override { return ctl_->info(); }
    double norm(int p) const override { return ctl_->getParamNormalized(static_cast<ParamID>(p)); }
    float tele(int slot) const override { return ctl_->tele(slot); }
    void beginEdit(int p) override {
        recordUndo();
        ctl_->beginEdit(static_cast<ParamID>(p));
    }
    void performEdit(int p, double n) override {
        userEdited();
        const double old = plain(p);
        ctl_->setParamNormalized(static_cast<ParamID>(p), n);
        ctl_->performEdit(static_cast<ParamID>(p), n);
        afterEdit(p, old);
    }
    void endEdit(int p) override { ctl_->endEdit(static_cast<ParamID>(p)); }
    void action(int id) override { ctl_->sendAction(id); }

    // studio bar
    void savePresetFile() override {
        const std::string text = presetText();
        choose(CNewFileSelector::kSelectSaveFile, "Save preset", "HEM preset", "hempreset", [this, text](const std::string& path) {
            std::ofstream f(utf8Path(path), std::ios::binary);
            f << text;
            note(f ? "PRESET SAVED" : "COULD NOT SAVE THE PRESET");
        });
    }
    void loadPresetFile() override {
        choose(CNewFileSelector::kSelectFile, "Load preset", "HEM preset", "hempreset", [this](const std::string& path) {
            std::ifstream f(utf8Path(path), std::ios::binary);
            std::stringstream ss;
            ss << f.rdbuf();
            note(applyPresetText(ss.str()) ? "PRESET LOADED" : "NOT A PRESET FOR THIS PLUGIN");
        });
    }
    void loadAudio() override {
        choose(CNewFileSelector::kSelectFile, "Load audio to play through the plugin", "WAV audio", "wav", [this](const std::string& path) {
            std::string err;
            if (ctl_->loadAudio(path, err)) {
                note("");
                ctl_->transport(1);
            } else {
                note("LOAD FAILED: " + err);
            }
        });
    }
    void transport(int cmd) override {
        if (!ctl_->hasAudio()) {
            if (cmd == 1) loadAudio();
            return;
        }
        ctl_->transport(cmd);
    }
    void exportAudio(bool delta) override {
        if (!ctl_->hasAudio()) {
            note("LOAD AUDIO FIRST, THEN EXPORT");
            return;
        }
        std::string name = ctl_->audioName();
        const auto dot = name.rfind('.');
        if (dot != std::string::npos) name.resize(dot);
        std::string plugin = ctl_->info().name;
        for (char& ch : plugin)
            if (ch == ' ') ch = '_';
        choose(CNewFileSelector::kSelectSaveFile, "Export processed audio", "WAV audio", "wav", [this, delta](const std::string& path) {
            std::string err;
            note(ctl_->startExport(path, delta, err) ? "" : "EXPORT FAILED: " + err);
        }, name + "_" + plugin + ".wav", ctl_->audioDir());
    }
    std::string audioName() const override { return ctl_->audioName(); }
    void cycleSize() override {
        if (!frame) return;
        static constexpr double sizes[4] = {0.55, 0.70, 0.85, 1.0};
        int i = 0;
        while (i < 3 && sizes[i] < ctl_->editorZoom - 1e-6) ++i;
        ctl_->editorZoom = sizes[(i + 1) % 4];
        frame->setZoom(ctl_->editorZoom);
        ViewRect vr(0, 0, static_cast<int32>(frame->getWidth() + 0.5), static_cast<int32>(frame->getHeight() + 0.5));
        setRect(vr);
        if (plugFrame) plugFrame->resizeView(this, &vr);
    }
    double sizeNow() const override { return ctl_->editorZoom; }
    std::string statusText() const override {
        const std::string e = ctl_->exportStatus();
        return note_.empty() ? e : note_;
    }
private:
    void note(const std::string& s) { note_ = s; noteTicks_ = s.empty() ? 0 : 120; }
    template <class F>
    void choose(CNewFileSelector::Style style, const char* title, const char* desc, const char* ext, F done,
                const std::string& defName = {}, const std::string& dir = {}) {
        if (!frame) return;
        CNewFileSelector* sel = CNewFileSelector::create(frame, style);
        if (!sel) return;
        sel->setTitle(title);
        const CFileExtension fe(desc, ext);
        sel->addFileExtension(fe);
        sel->setDefaultExtension(fe);
        if (!defName.empty()) sel->setDefaultSaveName(defName.c_str());
        if (!dir.empty()) sel->setInitialDirectory(dir.c_str());
        sel->run([done](CNewFileSelector* s) {
            if (s->getNumSelectedFiles() > 0 && s->getSelectedFile(0)) done(std::string(s->getSelectedFile(0)));
        });
        sel->forget();
    }
    std::string note_;
    int noteTicks_ = 0;
    RackController* ctl_;
    double height_ = kFrameH;
    Plate* plate_ = nullptr;
    SharedPointer<CVSTGUITimer> timer_;
};

IPlugView* makeRackEditor(RackController* c) { return new RackEditor(c); }

} // namespace hem::rack
