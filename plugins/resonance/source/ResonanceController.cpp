// HEM Resonance Guard - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ResonanceController.h"

#include "ResonanceEditor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::res {

namespace {
RangeParameter* addRange(ParameterContainer& pc, ParamID id, const char16* title, const char16* units, double lo, double hi, double def,
                         int32 precision, int32 steps = 0) {
    auto* p = new RangeParameter(title, id, units, lo, hi, def, steps, ParameterInfo::kCanAutomate);
    p->setPrecision(precision);
    pc.addParameter(p);
    return p;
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

tresult PLUGIN_API ResonanceController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    addRange(parameters, kParamThreshold, STR16("Threshold"), STR16("dB"), kThrMinDb, kThrMaxDb, 8.0, 1);
    addRange(parameters, kParamSensitivity, STR16("Sensitivity"), STR16("%"), 0.0, 100.0, 50.0, 0);
    addList(parameters, kParamBand, STR16("Band Select"),
            {STR16("All 2-12 kHz"), STR16("Low 2-4 kHz"), STR16("Mid 4-8 kHz"), STR16("High 8-12 kHz"), STR16("Wide 0.5-16 kHz")}, 0);
    addRange(parameters, kParamSharpness, STR16("Sharpness / Q"), STR16("%"), 0.0, 100.0, 50.0, 0);
    addRange(parameters, kParamRecovery, STR16("Recovery / Release"), STR16("%"), 0.0, 100.0, 50.0, 0);
    addRange(parameters, kParamBudget, STR16("Budget Limit"), STR16("dB"), kBudgetMinDb, kBudgetMaxDb, kBudgetMaxDb, 1);
    addRange(parameters, kParamDepth, STR16("Depth"), STR16("%"), 0.0, 100.0, 0.0, 0);
    addList(parameters, kParamDetection, STR16("Detection"), {STR16("Fast"), STR16("Smooth")}, 1);
    addList(parameters, kParamBypass, STR16("Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamHear, STR16("Hear / Monitor"), {STR16("Output"), STR16("Resonances Only")}, 0);
    addList(parameters, kParamLock, STR16("Lock"), {STR16("Off"), STR16("On")}, 0);
    addReadOnly(parameters, kOutInputDb, STR16("Input Peak"));
    addReadOnly(parameters, kOutGrDb, STR16("Gain Reduction"));
    addReadOnly(parameters, kOutBudgetUsed, STR16("Budget Used"));
    addReadOnly(parameters, kOutCount, STR16("Resonance Count"));
    return kResultOk;
}

tresult PLUGIN_API ResonanceController::setComponentState(IBStream* state) {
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

tresult PLUGIN_API ResonanceController::setParamNormalized(ParamID tag, ParamValue value) {
    const int before = tag == kParamDetection ? halfWindowFromNorm(getParamNormalized(tag)) : 0;
    const tresult r = EditControllerEx1::setParamNormalized(tag, value);
    // DETECTION changes the look-ahead and so the latency: ask the host to restart the processor and read the new value.
    if (tag == kParamDetection && r == kResultOk && halfWindowFromNorm(value) != before && componentHandler)
        componentHandler->restartComponent(kLatencyChanged);
    return r;
}

IPlugView* PLUGIN_API ResonanceController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new ResonanceEditor(this);
    return nullptr;
}

void ResonanceController::requestDisplay() {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgDisplayRequest);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API ResonanceController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplay) == 0) {
        const void* data = nullptr;
        uint32 size = 0;
        constexpr int B = ResonanceCore::kDisplayBands;
        if (message->getAttributes() && message->getAttributes()->getBinary("disp", data, size) == kResultOk && data &&
            size == (2 * B + 4) * sizeof(float)) {
            const auto* f = static_cast<const float*>(data);
            std::copy(f, f + B, disp_.specDb.begin());
            std::copy(f + B, f + 2 * B, disp_.gainDb.begin());
            disp_.latencySamples = f[2 * B];
            disp_.halfWindow = f[2 * B + 1];
            disp_.sampleRate = f[2 * B + 2];
            disp_.count = f[2 * B + 3];
            disp_.valid = true;
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

} // namespace hem::res
