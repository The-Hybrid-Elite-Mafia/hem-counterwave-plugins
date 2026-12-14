// HEM Analysis Meters - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AnalysisController.h"

#include "AnalysisEditor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <algorithm>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::analysis {

namespace {
void addList(ParameterContainer& pc, ParamID id, const char16* title, std::initializer_list<const char16*> items, int defIndex,
             int32 flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsList) {
    auto* p = new StringListParameter(title, id, nullptr, flags);
    for (const auto* s : items) p->appendString(s);
    p->setNormalized(p->toNormalized(defIndex));
    p->getInfo().defaultNormalizedValue = p->toNormalized(defIndex);
    pc.addParameter(p);
}
std::string bytes(IAttributeList* a, const char* key) {
    const void* d = nullptr;
    uint32 n = 0;
    if (a->getBinary(key, d, n) != kResultOk || !d) return {};
    return std::string(static_cast<const char*>(d), n);
}
} // namespace

tresult PLUGIN_API AnalysisController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    addList(parameters, kParamScale, STR16("Meter Scale"), {STR16("VU"), STR16("LUFS"), STR16("Peak"), STR16("K-14")}, 1);
    addList(parameters, kParamWindow, STR16("Time Window"), {STR16("Slow 3 s"), STR16("Fast 1 s"), STR16("Integrated"), STR16("Momentary")}, 0);
    addList(parameters, kParamWeighting, STR16("DNA Weighting"), {STR16("A-Weight"), STR16("C-Weight"), STR16("Flat"), STR16("Musical")}, 2);
    auto* t = new RangeParameter(STR16("Budget Target"), kParamTarget, STR16("dB"), kTargetMinDb, kTargetMaxDb, 1.0, 0,
                                 ParameterInfo::kCanAutomate);
    t->setPrecision(2);
    parameters.addParameter(t);
    addList(parameters, kParamDisplay, STR16("Display Mode"), {STR16("Map"), STR16("Spectrum")}, 0);
    addList(parameters, kParamBypass, STR16("Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamMonitor, STR16("Monitor"), {STR16("Output"), STR16("Residual Only")}, 0);
    auto* b = new RangeParameter(STR16("Ref Tone Balance"), kParamBalance, STR16("%"), 0.0, 100.0, 0.0, 0, ParameterInfo::kCanAutomate);
    b->setPrecision(0);
    parameters.addParameter(b);
    return kResultOk;
}

tresult PLUGIN_API AnalysisController::setComponentState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 version = 0;
    int32 count = 0;
    if (!s.readInt32u(version) || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i < kNumParams) EditControllerEx1::setParamNormalized(static_cast<ParamID>(i), v);
    }
    return kResultOk;
}

IPlugView* PLUGIN_API AnalysisController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new AnalysisEditor(this);
    return nullptr;
}

void AnalysisController::requestDisplay(bool withSnapshot) {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgDisplayRequest);
        m->getAttributes()->setInt("snap", withSnapshot ? 1 : 0);
        sendMessage(m);
        m->release();
    }
}

void AnalysisController::requestReset() {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgReset);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API AnalysisController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplay) == 0) {
        IAttributeList* a = message->getAttributes();
        if (!a) return kResultOk;
        const void* data = nullptr;
        uint32 size = 0;
        if (a->getBinary("live", data, size) == kResultOk && data && size == kLiveFloats * sizeof(float)) {
            disp_.live = unpackLive(static_cast<const float*>(data));
            double fs = 0.0;
            if (a->getFloat("fs", fs) == kResultOk && fs > 0.0) disp_.sampleRate = fs;
            disp_.valid = true;
        }
        if (a->getBinary("snap", data, size) == kResultOk && data && size % sizeof(float) == 0) {
            Snapshot s;
            if (unpackSnapshot(static_cast<const float*>(data), size / sizeof(float), s)) {
                s.dnaWorst = bytes(a, "dnaWorst");
                s.budgetOtherWorst = bytes(a, "otherWorst");
                s.text = bytes(a, "text");
                disp_.snap = std::move(s);
            }
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

} // namespace hem::analysis
