// HEM Declip Live - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DeclipController.h"

#include "DeclipEditor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::declip {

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

class MappedParameter final : public Parameter {
public:
    using ToText = void (*)(double normalized, char* buf, std::size_t size);
    using FromValue = double (*)(double value);
    MappedParameter(const char16* title, ParamID id, const char16* units, double defNorm, ToText toText, FromValue fromValue)
        : Parameter(title, id, units, defNorm, 0, ParameterInfo::kCanAutomate), toText_(toText), fromValue_(fromValue) {}
    void toString(ParamValue normValue, String128 string) const override {
        char b[64];
        toText_(normValue, b, sizeof b);
        UString(string, 128).fromAscii(b);
    }
    bool fromString(const TChar* string, ParamValue& normValue) const override {
        char b[64];
        UString(const_cast<TChar*>(string), 128).toAscii(b, sizeof b);
        char* end = nullptr;
        const double v = std::strtod(b, &end);
        if (end == b) return false;
        normValue = std::clamp(fromValue_(v), 0.0, 1.0);
        return true;
    }
private:
    ToText toText_;
    FromValue fromValue_;
};

void hfText(double n, char* b, std::size_t s) { std::snprintf(b, s, "%.1f (order %d)", hfFromNorm(n), orderFromNorm(n)); }
double hfFrom(double v) { return std::clamp(v / 10.0, 0.0, 1.0); }

tresult PLUGIN_API DeclipController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    addRange(parameters, kParamThreshold, STR16("Clip Threshold"), STR16("dBFS"), kThrMinDb, kThrMaxDb, kThrMaxDb, 1);
    addList(parameters, kParamCurve, STR16("Repair Curve"), {STR16("Soft"), STR16("Linear"), STR16("Hard")}, 2);
    addRange(parameters, kParamPunch, STR16("Punch / Transient"), STR16("%"), 0.0, 100.0, 100.0, 0);
    parameters.addParameter(new MappedParameter(STR16("HF Restore"), kParamHf, nullptr, kDefaults[kParamHf], hfText, hfFrom));
    addRange(parameters, kParamTrim, STR16("Output Trim"), STR16("dB"), kTrimMinDb, kTrimMaxDb, 0.0, 1);
    addRange(parameters, kParamBudget, STR16("Budget Limit"), STR16("dB"), kBudgetMinDb, kBudgetMaxDb, kBudgetMaxDb, 1);
    addRange(parameters, kParamMix, STR16("Dry / Wet Mix"), STR16("%"), 0.0, 100.0, 0.0, 0);
    addList(parameters, kParamAuto, STR16("Auto Thresh"), {STR16("Off"), STR16("On")}, 1);
    addList(parameters, kParamBypass, STR16("Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamDelta, STR16("Delta Listen"), {STR16("Output"), STR16("Change Only")}, 0);
    addList(parameters, kParamLock, STR16("Peak Lock"), {STR16("Off"), STR16("On")}, 0);
    addReadOnly(parameters, kOutInputDb, STR16("Input Peak"));
    addReadOnly(parameters, kOutRepairDb, STR16("Declip Repair"));
    addReadOnly(parameters, kOutOutputDb, STR16("Output Peak"));
    addReadOnly(parameters, kOutBudgetUsed, STR16("Budget Used"));
    return kResultOk;
}

tresult PLUGIN_API DeclipController::setComponentState(IBStream* state) {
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

IPlugView* PLUGIN_API DeclipController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new DeclipEditor(this);
    return nullptr;
}

void DeclipController::requestDisplay() {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgDisplayRequest);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API DeclipController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplay) == 0) {
        const void* data = nullptr;
        uint32 size = 0;
        constexpr int B = DeclipCore::kScopeLen;
        if (message->getAttributes() && message->getAttributes()->getBinary("disp", data, size) == kResultOk && data &&
            size == kDispFloats * sizeof(float)) {
            const auto* f = static_cast<const float*>(data);
            std::copy(f, f + B, disp_.scopeIn.begin());
            std::copy(f + B, f + 2 * B, disp_.scopeOut.begin());
            disp_.level = f[2 * B];
            disp_.threshold = f[2 * B + 1];
            disp_.latencySamples = f[2 * B + 2];
            disp_.sampleRate = f[2 * B + 3];
            disp_.clipLevelDb = f[2 * B + 4];
            disp_.runsPerSec = f[2 * B + 5];
            disp_.scopeValid = f[2 * B + 6] > 0.5f;
            disp_.valid = true;
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

} // namespace hem::declip
