// HEM CounterWave Render - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RenderController.h"

#include "RenderEditor.h"
#include "SnapshotCodec.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::render {

namespace {
void addPercent(ParameterContainer& pc, ParamID id, const char16* title, const char16* shortTitle) {
    auto* p = new RangeParameter(title, id, STR16("%"), 0.0, 100.0, 0.0, 0, ParameterInfo::kCanAutomate);
    p->setPrecision(0);
    UString(p->getInfo().shortTitle, str16BufferSize(String128)).assign(shortTitle);
    pc.addParameter(p);
}
void addList(ParameterContainer& pc, ParamID id, const char16* title, std::initializer_list<const char16*> items, int defIndex,
             int32 flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsList) {
    auto* p = new StringListParameter(title, id, nullptr, flags);
    for (const auto* s : items) p->appendString(s);
    p->setNormalized(p->toNormalized(defIndex));
    p->getInfo().defaultNormalizedValue = p->toNormalized(defIndex);
    pc.addParameter(p);
}
void addReadOnly(ParameterContainer& pc, ParamID id, const char16* title) {
    pc.addParameter(title, nullptr, 0, 0.0, ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, id);
}
} // namespace

tresult PLUGIN_API RenderController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    addPercent(parameters, kParamDenoise, STR16("De-Noise"), STR16("DeNoise"));
    addPercent(parameters, kParamDeclip, STR16("De-Clip"), STR16("DeClip"));
    addPercent(parameters, kParamDeclick, STR16("De-Click"), STR16("DeClick"));
    addPercent(parameters, kParamHum, STR16("De-Hum"), STR16("DeHum"));
    addPercent(parameters, kParamSpectral, STR16("Spectral Clean"), STR16("Spectral"));
    addList(parameters, kParamDeep, STR16("Clean Mode"), {STR16("Gentle"), STR16("Deep")}, 0);
    addPercent(parameters, kParamDepth, STR16("Restoration Depth"), STR16("Depth"));
    {
        auto* g = new RangeParameter(STR16("Output Gain"), kParamGain, STR16("dB"), kGainMinDb, kGainMaxDb, 0.0, 0,
                                     ParameterInfo::kCanAutomate);
        g->setPrecision(1);
        parameters.addParameter(g);
    }
    addList(parameters, kParamGuard, STR16("Budget Guard"), {STR16("Off"), STR16("On")}, 1);
    addList(parameters, kParamBypass, STR16("Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamMonitor, STR16("Monitor"), {STR16("Restored"), STR16("Removed")}, 0);
    parameters.addParameter(STR16("Analyze"), nullptr, 1, 0.0, 0, kParamAnalyze);
    parameters.addParameter(STR16("Render"), nullptr, 1, 0.0, 0, kParamRender);
    // PRIVATE BUILD
    addList(parameters, kParamGapMethod, STR16("Gap Method"),
            {STR16("LSAR (app)"), STR16("Forward/Backward AR"), STR16("Referee"), STR16("Referee + Fwd/Bwd AR")}, 0);
    addList(parameters, kParamAiRecipe, STR16("AI Rebuild"),
            {STR16("Off"), STR16("Vocals"), STR16("Guitar"), STR16("Bass"), STR16("Keys"), STR16("Synth"), STR16("Orchestral"),
             STR16("Drums"), STR16("Percussion")}, 0);
    addPercent(parameters, kParamSpace, STR16("Space Reclaim"), STR16("Space"));
    addReadOnly(parameters, kOutState, STR16("State"));
    addReadOnly(parameters, kOutCaptured, STR16("Captured"));
    addReadOnly(parameters, kOutDnaPass, STR16("DNA Passed"));
    addReadOnly(parameters, kOutDnaMargin, STR16("DNA Margin"));
    addReadOnly(parameters, kOutBudgetUsed, STR16("Budget Used"));
    addReadOnly(parameters, kOutChange, STR16("Change"));
    addReadOnly(parameters, kOutPlaying, STR16("Playing Restored"));
    return kResultOk;
}

tresult PLUGIN_API RenderController::setComponentState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 version = 0;
    int32 count = 0;
    if (!s.readInt32u(version) || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i != kParamAnalyze && i != kParamRender) setParamNormalized(static_cast<ParamID>(i), v);
    }
    aiPackDir_.clear();
    if (version >= 2) { // PRIVATE BUILD: AI pack folder
        int32 len = 0;
        if (s.readInt32(len) && len > 0 && len < 32768) {
            std::string dir(static_cast<std::size_t>(len), '\0');
            if (state->read(dir.data(), len, nullptr) == kResultOk) aiPackDir_ = dir;
        }
    }
    return kResultOk;
}

IPlugView* PLUGIN_API RenderController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new RenderEditor(this);
    return nullptr;
}

void RenderController::requestSnapshot() {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgSnapshotRequest);
        m->getAttributes()->setInt("rev", haveSnap_ ? static_cast<int64>(rev_) : -1);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API RenderController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgSnapshot) == 0) {
        const void* data = nullptr;
        uint32 size = 0;
        if (message->getAttributes() && message->getAttributes()->getBinary("snap", data, size) == kResultOk && data) {
            Snapshot s;
            std::uint64_t rev = 0;
            if (codec::decode(data, size, s, rev)) {
                snap_ = std::move(s);
                rev_ = rev;
                haveSnap_ = true;
                if (onSnapshot_) onSnapshot_();
            }
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

void RenderController::setAiPackDir(const std::string& dir) { // PRIVATE BUILD
    aiPackDir_ = dir;
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgAiPack);
        m->getAttributes()->setBinary("path", dir.data(), static_cast<uint32>(dir.size()));
        sendMessage(m);
        m->release();
    }
}

void RenderController::pressButton(ParamID id, bool down) {
    if (down) {
        beginEdit(id);
        setParamNormalized(id, 1.0);
        performEdit(id, 1.0);
    } else {
        setParamNormalized(id, 0.0);
        performEdit(id, 0.0);
        endEdit(id);
    }
}

} // namespace hem::render
