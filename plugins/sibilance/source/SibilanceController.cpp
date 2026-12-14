// HEM Sibilance Zero - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SibilanceController.h"

#include "SibilanceEditor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::sib {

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

tresult PLUGIN_API SibilanceController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    addRange(parameters, kParamThreshold, STR16("Threshold"), STR16("dB"), 0.0, kThresholdMaxDb, 6.0, 1);
    addRange(parameters, kParamRange, STR16("Range"), STR16("dB"), 0.0, kRangeMaxDb, 0.0, 1);
    addRange(parameters, kParamFrequency, STR16("Frequency"), STR16("Hz"), kFreqMinHz, kFreqMaxHz, kFreqMinHz, 0);
    addRange(parameters, kParamShape, STR16("Shape"), STR16("%"), 0.0, 100.0, 0.0, 0);
    addRange(parameters, kParamSpeed, STR16("Speed / Release"), STR16("%"), 0.0, 100.0, kDefaults[kParamSpeed] * 100.0, 0);
    addList(parameters, kParamLookahead, STR16("Lookahead"),
            {STR16("11 ms"), STR16("21 ms"), STR16("32 ms"), STR16("43 ms"), STR16("53 ms"), STR16("64 ms")}, 5);
    addList(parameters, kParamVoiceGate, STR16("Voice Gate"), {STR16("Off"), STR16("On")}, 1);
    addList(parameters, kParamBypass, STR16("Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamListen, STR16("Listen"), {STR16("Output"), STR16("Removed")}, 0);
    addList(parameters, kParamAuto, STR16("Auto Budget"), {STR16("Off"), STR16("On")}, 1);
    addRange(parameters, kParamBudget, STR16("Budget Limit"), STR16("dB"), kBudgetMinDb, kBudgetMaxDb, 2.4, 1);
    addRange(parameters, kParamBurstCredit, STR16("Burst Credit"), STR16("dB"), 0.0, kBurstMaxDb, 0.0, 1);
    addReadOnly(parameters, kOutInputDb, STR16("Input Peak"));
    addReadOnly(parameters, kOutGrDb, STR16("Gain Reduction"));
    addReadOnly(parameters, kOutBudgetUsed, STR16("Budget Used"));
    return kResultOk;
}

tresult PLUGIN_API SibilanceController::setComponentState(IBStream* state) {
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

tresult PLUGIN_API SibilanceController::setParamNormalized(ParamID tag, ParamValue value) {
    const int before = tag == kParamLookahead ? lookaheadFromNorm(getParamNormalized(tag)) : 0;
    const tresult r = EditControllerEx1::setParamNormalized(tag, value);
    // A new look-ahead changes the latency: ask the host to restart the processor and read the new value.
    if (tag == kParamLookahead && r == kResultOk && lookaheadFromNorm(value) != before && componentHandler)
        componentHandler->restartComponent(kLatencyChanged);
    return r;
}

IPlugView* PLUGIN_API SibilanceController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new SibilanceEditor(this);
    return nullptr;
}

void SibilanceController::requestDisplay() {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgDisplayRequest);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API SibilanceController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplay) == 0) {
        const void* data = nullptr;
        uint32 size = 0;
        constexpr int B = SibilanceCore::kDisplayBands;
        if (message->getAttributes() && message->getAttributes()->getBinary("disp", data, size) == kResultOk && data &&
            size == (2 * B + 4) * sizeof(float)) {
            const auto* f = static_cast<const float*>(data);
            std::copy(f, f + B, disp_.specDb.begin());
            std::copy(f + B, f + 2 * B, disp_.gainDb.begin());
            disp_.latencySamples = f[2 * B];
            disp_.lookahead = f[2 * B + 1];
            disp_.sampleRate = f[2 * B + 2];
            disp_.framesCut = f[2 * B + 3];
            disp_.valid = true;
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

} // namespace hem::sib
