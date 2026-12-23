// HEM Hum Null - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HumController.h"

#include "HumEditor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::hum {

void DisplayData::fromFloats(const float* f) {
    std::copy(f, f + kDisplayBands, inDb.begin());
    std::copy(f + kDisplayBands, f + 2 * kDisplayBands, outDb.begin());
    const float* h = f + 2 * kDisplayBands;
    for (int k = 0; k < kMaxHarm; ++k) {
        harmDb[static_cast<std::size_t>(k)] = h[k];
        harmOn[static_cast<std::size_t>(k)] = h[kMaxHarm + k] > 0.5f;
    }
    const float* t = h + 2 * kMaxHarm;
    f0 = t[0];
    whineHz = t[1];
    whineDb = t[2];
    sampleRate = t[3];
    locked = static_cast<int>(t[4]);
    removedDb = t[5];
    lowTone = static_cast<int>(t[6]);
    valid = true;
}

namespace {
// A continuous parameter whose text is the real engine value (log-mapped knobs; WHINE FILTER has an OFF position).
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
        if (std::strstr(b, "Off") || std::strstr(b, "off") || std::strstr(b, "OFF")) {
            normValue = fromValue_(0.0);
            return true;
        }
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

void whineText(double n, char* b, std::size_t s) {
    const double hz = whineHzFromNorm(n);
    if (hz <= 0.0) std::snprintf(b, s, "Off");
    else std::snprintf(b, s, "%.0f", hz);
}
double whineFrom(double hz) { return normFromWhineHz(hz); }
void bandText(double n, char* b, std::size_t s) { std::snprintf(b, s, "%.2f", bandHzFromNorm(n)); }
double bandFrom(double hz) { return normFromBandHz(hz); }
void decayText(double n, char* b, std::size_t s) { std::snprintf(b, s, "%.2f", decaySecFromNorm(n)); }
double decayFrom(double sec) { return normFromDecaySec(sec); }

void addRange(ParameterContainer& pc, ParamID id, const char16* title, const char16* units, double lo, double hi, double def,
              int32 precision, int32 steps = 0) {
    auto* p = new RangeParameter(title, id, units, lo, hi, def, steps, ParameterInfo::kCanAutomate);
    p->setPrecision(precision);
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

tresult PLUGIN_API HumController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    addList(parameters, kParamBase, STR16("Base Freq"), {STR16("50 Hz"), STR16("60 Hz"), STR16("Auto")}, 2);
    addRange(parameters, kParamDepth, STR16("Hum Depth"), STR16("%"), 0.0, 100.0, 0.0, 0);
    addRange(parameters, kParamHarmonics, STR16("Harmonics"), nullptr, 1.0, 16.0, 8.0, 0, 15);
    parameters.addParameter(new MappedParameter(STR16("Whine Filter"), kParamWhine, STR16("Hz"), kDefaults[kParamWhine], whineText, whineFrom));
    parameters.addParameter(new MappedParameter(STR16("Bandwidth"), kParamBandwidth, STR16("+-Hz"), kDefaults[kParamBandwidth], bandText, bandFrom));
    parameters.addParameter(new MappedParameter(STR16("Decay / Smooth"), kParamDecay, STR16("s"), kDefaults[kParamDecay], decayText, decayFrom));
    addRange(parameters, kParamAdapt, STR16("Dynamic Adaptation"), STR16("%"), 0.0, 100.0, 50.0, 0);
    addList(parameters, kParamMode, STR16("Mode"), {STR16("Fixed"), STR16("Tracking")}, 1);
    addList(parameters, kParamBypass, STR16("Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamListen, STR16("Listen"), {STR16("Output"), STR16("Hum Only")}, 0);
    addList(parameters, kParamNullLock, STR16("Null Lock"), {STR16("Off"), STR16("On")}, 0);
    addReadOnly(parameters, kOutInputDb, STR16("Input Peak"));
    addReadOnly(parameters, kOutRemovedDb, STR16("Removed Level"));
    addReadOnly(parameters, kOutLocked, STR16("Locked Lines"));
    addReadOnly(parameters, kOutWhineDb, STR16("Whine Level"));
    return kResultOk;
}

tresult PLUGIN_API HumController::setComponentState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 version = 0;
    int32 count = 0;
    if (!s.readInt32u(version) || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i < kNumParams) setParamNormalized(static_cast<ParamID>(i), v);
    }
    return kResultOk;
}

IPlugView* PLUGIN_API HumController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new HumEditor(this);
    return nullptr;
}

void HumController::requestDisplay() {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgDisplayRequest);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API HumController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplay) == 0) {
        const void* data = nullptr;
        uint32 size = 0;
        if (message->getAttributes() && message->getAttributes()->getBinary("disp", data, size) == kResultOk && data &&
            size == kDisplayFloats * sizeof(float))
            disp_.fromFloats(static_cast<const float*>(data));
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

} // namespace hem::hum
