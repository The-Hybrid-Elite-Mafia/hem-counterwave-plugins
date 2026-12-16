// HEM Elite Rack - generic VST3 edit controller + editor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackController.h"
#include "RackProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"

#include <algorithm>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::rack {

namespace {
class RackParameter : public Parameter {
public:
    RackParameter(const Param& p, ParamID id) : p_(p) {
        UString(info.title, str16BufferSize(String128)).fromAscii(p.name.c_str());
        UString(info.shortTitle, str16BufferSize(String128)).fromAscii(p.name.c_str());
        UString(info.units, str16BufferSize(String128)).fromAscii(p.unit.c_str());
        info.id = id;
        info.stepCount = p.steps();
        info.defaultNormalizedValue = p.defNorm();
        info.flags = ParameterInfo::kCanAutomate;
        if (p.kind == Kind::List) info.flags |= ParameterInfo::kIsList;
        if (p.hidden) info.flags = ParameterInfo::kIsHidden | ParameterInfo::kIsReadOnly;
        setNormalized(info.defaultNormalizedValue);
    }
    void toString(ParamValue n, String128 s) const override {
        UString(s, 128).fromAscii(p_.format(p_.toPlain(n)).c_str());
    }
    bool fromString(const TChar* s, ParamValue& n) const override {
        char a[128] = {};
        UString(const_cast<TChar*>(s), 128).toAscii(a, 128);
        double plain = 0.0;
        if (!p_.parse(a, plain)) return false;
        n = p_.toNorm(plain);
        return true;
    }
    ParamValue toPlain(ParamValue n) const override { return p_.toPlain(n); }
    ParamValue toNormalized(ParamValue v) const override { return p_.toNorm(v); }
private:
    const Param& p_;
};
} // namespace

// ------------------------------------------------------------------------------------------------ controller
tresult PLUGIN_API RackController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    const int n = static_cast<int>(info_.params.size());
    for (int i = 0; i < n; ++i) parameters.addParameter(new RackParameter(info_.params[static_cast<std::size_t>(i)], static_cast<ParamID>(i)));
    parameters.addParameter(STR16("Bypass"), nullptr, 1, 0, ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, static_cast<ParamID>(n));
    tele_.assign(Telemetry::kSlots, 0.0f);
    return kResultOk;
}

tresult PLUGIN_API RackController::setComponentState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 magic = 0, version = 0;
    int32 count = 0;
    if (!s.readInt32u(magic) || magic != 0x48454D52 || !s.readInt32u(version) || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i <= static_cast<int32>(info_.params.size())) setParamNormalized(static_cast<ParamID>(i), std::clamp(v, 0.0, 1.0));
    }
    return kResultOk;
}

IPlugView* PLUGIN_API RackController::createView(FIDString name) {
    if (FIDStringsEqual(name, ViewType::kEditor) && info_.buildUi) {
        return makeRackEditor(this);
    }
    return nullptr;
}

void RackController::poll(int count) {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgPoll);
        m->getAttributes()->setInt("count", count);
        sendMessage(m);
        m->release();
    }
}

void RackController::sendAction(int id) {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgAction);
        m->getAttributes()->setInt("id", id);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API RackController::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgSnap) == 0) {
        const void* data = nullptr;
        uint32 size = 0;
        if (message->getAttributes() && message->getAttributes()->getBinary("data", data, size) == kResultOk && data) {
            const std::size_t n = std::min<std::size_t>(size / sizeof(float), tele_.size());
            std::memcpy(tele_.data(), data, n * sizeof(float));
            if (n == tele_.size()) {
                // a mode switch changed the engine's latency: ask the host to re-read it (keeps tracks in time)
                const int lat = static_cast<int>(tele_[Telemetry::kLatencySlot]);
                if (knownLatency_ >= 0 && lat != knownLatency_ && componentHandler)
                    componentHandler->restartComponent(Steinberg::Vst::kLatencyChanged);
                knownLatency_ = lat;
            }
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

} // namespace hem::rack
