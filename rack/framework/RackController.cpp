// HEM Elite Rack - generic VST3 edit controller + editor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackController.h"
#include "RackProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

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
    if (info_.midiLearn)
        for (int cc = 0; cc < 128; ++cc) {
            char nm[32];
            std::snprintf(nm, sizeof nm, "MIDI CC %d", cc);
            String128 t{};
            UString(t, 128).fromAscii(nm);
            parameters.addParameter(t, nullptr, 0, 0, ParameterInfo::kIsHidden, static_cast<ParamID>(kMidiCcBase + static_cast<uint32_t>(cc)));
        }
    tele_.assign(Telemetry::kSlots, 0.0f);
    return kResultOk;
}

tresult PLUGIN_API RackController::getMidiControllerAssignment(int32 busIndex, int16, CtrlNumber cc, ParamID& id) {
    if (!info_.midiLearn || busIndex != 0 || cc < 0 || cc > 127) return kResultFalse;
    id = static_cast<ParamID>(kMidiCcBase + static_cast<uint32_t>(cc));
    return kResultTrue;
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

tresult PLUGIN_API RackController::terminate() {
    if (exp_.joinable()) exp_.join();
    return EditControllerEx1::terminate();
}

bool RackController::loadAudio(const std::string& path, std::string& err) {
    if (expBusy_.load()) { err = "wait for the export to finish"; return false; }
    if (exp_.joinable()) exp_.join();
    WavAudio a;
    if (!readWavFile(path, a, err)) return false;
    const double hostRate = tele(Telemetry::kRateSlot) > 1000.0f ? tele(Telemetry::kRateSlot) : 48000.0;
    std::vector<float> l = resampleCubic(a.l, a.rate, hostRate), r = resampleCubic(a.r, a.rate, hostRate);
    IMessage* m = allocateMessage();
    if (!m) { err = "the host didn't let the plugin send the audio"; return false; }
    m->setMessageID(kMsgAudio);
    m->getAttributes()->setBinary("l", l.data(), static_cast<uint32>(l.size() * sizeof(float)));
    m->getAttributes()->setBinary("r", r.data(), static_cast<uint32>(r.size() * sizeof(float)));
    sendMessage(m);
    m->release();
    src_ = std::move(a);
    const std::filesystem::path p = utf8Path(path);
    const std::u8string fn = p.filename().u8string(), dir = p.parent_path().u8string();
    srcName_.assign(reinterpret_cast<const char*>(fn.data()), fn.size());
    srcDir_.assign(reinterpret_cast<const char*>(dir.data()), dir.size());
    return true;
}

void RackController::transport(int cmd) {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgTransport);
        m->getAttributes()->setInt("cmd", cmd);
        sendMessage(m);
        m->release();
    }
}

bool RackController::startExport(const std::string& path, bool delta, std::string& err) {
    if (src_.l.empty()) { err = "load a WAV first (LOAD AUDIO)"; return false; }
    if (expBusy_.load()) { err = "an export is already running"; return false; }
    if (exp_.joinable()) exp_.join();
    std::vector<double> plain(info_.params.size());
    for (std::size_t i = 0; i < plain.size(); ++i) plain[i] = info_.params[i].toPlain(getParamNormalized(static_cast<ParamID>(i)));
    expBusy_.store(true);
    expProgress_.store(0.0f);
    exp_ = std::thread(&RackController::exportJob, this, path, delta, std::move(plain));
    return true;
}

void RackController::exportJob(std::string path, bool delta, std::vector<double> plain) {
    auto eng = info_.makeEngine();
    constexpr int kBlock = 1024;
    eng->prepare(src_.rate, kBlock, 2);
    for (std::size_t i = 0; i < plain.size(); ++i) eng->setParam(static_cast<int>(i), plain[i]);
    eng->reset();
    const std::size_t n = src_.frames();
    const std::size_t total = n + static_cast<std::size_t>(std::max(0, eng->maxLatencySamples())) + kBlock;
    std::vector<float> ol(total), orr(total), il(kBlock), ir(kBlock), side(kBlock, 0.0f);
    for (std::size_t pos = 0; pos < total; pos += kBlock) {
        const int len = static_cast<int>(std::min<std::size_t>(kBlock, total - pos));
        for (int i = 0; i < len; ++i) {
            const std::size_t k = pos + static_cast<std::size_t>(i);
            il[static_cast<std::size_t>(i)] = k < n ? src_.l[k] : 0.0f;
            ir[static_cast<std::size_t>(i)] = k < n ? src_.r[k] : 0.0f;
        }
        const float* in[2] = {il.data(), ir.data()};
        float* out[2] = {ol.data() + pos, orr.data() + pos};
        const float* sd[2] = {side.data(), side.data()};
        eng->process(in, out, 2, len, info_.sidechain ? sd : nullptr, info_.sidechain ? 2 : 0);
        expProgress_.store(static_cast<float>(static_cast<double>(pos) / static_cast<double>(total)));
    }
    const std::size_t L = static_cast<std::size_t>(std::max(0, eng->latencySamples()));
    std::vector<float> l(ol.begin() + static_cast<long>(L), ol.begin() + static_cast<long>(L + n));
    std::vector<float> r(orr.begin() + static_cast<long>(L), orr.begin() + static_cast<long>(L + n));
    std::string err, msg;
    bool ok = writeWav24(path, l, r, src_.rate, err);
    if (ok && delta) {
        for (std::size_t i = 0; i < n; ++i) {
            l[i] -= src_.l[i];
            r[i] -= src_.r[i];
        }
        std::filesystem::path dp = utf8Path(path);
        dp.replace_filename(dp.stem().u8string() + u8"_delta" + dp.extension().u8string());
        const std::u8string ds = dp.u8string();
        ok = writeWav24(std::string(reinterpret_cast<const char*>(ds.data()), ds.size()), l, r, src_.rate, err);
    }
    {
        std::lock_guard<std::mutex> lk(expMx_);
        expMsg_ = ok ? (delta ? "SAVED MASTER + DELTA STEM" : "SAVED MASTER") : "EXPORT FAILED: " + err;
    }
    expProgress_.store(1.0f);
    expBusy_.store(false);
}

std::string RackController::exportStatus() const {
    if (expBusy_.load()) {
        char b[48];
        std::snprintf(b, sizeof b, "EXPORTING %d%%", static_cast<int>(expProgress_.load() * 100.0f));
        return b;
    }
    std::lock_guard<std::mutex> lk(expMx_);
    return expMsg_;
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
