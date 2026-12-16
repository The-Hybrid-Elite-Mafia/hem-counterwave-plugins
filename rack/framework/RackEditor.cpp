// HEM Elite Rack - the faceplate editor window (VSTGUI): zooms the plate, polls telemetry ~30 times a second.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackController.h"
#include "RackUi.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cvstguitimer.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VSTGUI;

namespace hem::rack {

namespace {
constexpr double kZoom = 0.70; // 1676-wide plate -> 1173 px editor
}

// ------------------------------------------------------------------------------------------------ editor
class RackEditor : public VSTGUIEditor, public UiContext {
public:
    explicit RackEditor(RackController* c) : VSTGUIEditor(c), ctl_(c) {
        // the plate height is known only after building: build once to measure
        UiBuilder probe(*this, nullptr, nullptr);
        if (c->info().buildUi) c->info().buildUi(probe);
        height_ = probe.height();
        if (probe.plate()) probe.plate()->forget();
        ViewRect vr(0, 0, static_cast<int32>(kFrameW * kZoom + 0.5), static_cast<int32>(height_ * kZoom + 0.5));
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
        frame->setZoom(kZoom);
        frame->open(parent, type);
        timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) {
            ctl_->poll(Telemetry::kSlots);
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
    void beginEdit(int p) override { ctl_->beginEdit(static_cast<ParamID>(p)); }
    void performEdit(int p, double n) override {
        userEdited();
        ctl_->setParamNormalized(static_cast<ParamID>(p), n);
        ctl_->performEdit(static_cast<ParamID>(p), n);
    }
    void endEdit(int p) override { ctl_->endEdit(static_cast<ParamID>(p)); }
    void action(int id) override { ctl_->sendAction(id); }
private:
    RackController* ctl_;
    double height_ = kFrameH;
    Plate* plate_ = nullptr;
    SharedPointer<CVSTGUITimer> timer_;
};

IPlugView* makeRackEditor(RackController* c) { return new RackEditor(c); }

} // namespace hem::rack
