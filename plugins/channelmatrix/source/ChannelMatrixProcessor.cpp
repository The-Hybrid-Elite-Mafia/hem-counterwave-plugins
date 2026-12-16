// HEM ChannelMatrix - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChannelMatrixProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::cmatrix {

// ------------------------------------------------------------------------------------------------ insert registry
namespace {
std::mutex& registryMutex() {
    static std::mutex m;
    return m;
}
std::map<std::int64_t, std::weak_ptr<HostedInsert>>& registry() {
    static std::map<std::int64_t, std::weak_ptr<HostedInsert>> r;
    return r;
}
std::int64_t& nextId() {
    static std::int64_t n = 1;
    return n;
}
constexpr uint32 kStateVersion = 1;

bool readBlob(IBStreamer& s, std::vector<char>& out) {
    int32 len = 0;
    if (!s.readInt32(len) || len < 0 || len > (64 << 20)) return false;
    out.resize(static_cast<std::size_t>(len));
    return len == 0 || s.readRaw(out.data(), len) == len;
}
void writeBlob(IBStreamer& s, const char* data, std::size_t len) {
    s.writeInt32(static_cast<int32>(len));
    if (len > 0) s.writeRaw(data, static_cast<int32>(len));
}
std::string attrString(IAttributeList* a, const char* key) {
    const void* data = nullptr;
    uint32 size = 0;
    if (a && a->getBinary(key, data, size) == kResultOk && data) return std::string(static_cast<const char*>(data), size);
    return {};
}
} // namespace

std::int64_t registerInsert(std::shared_ptr<HostedInsert> insert) {
    std::lock_guard<std::mutex> lock(registryMutex());
    const std::int64_t id = nextId()++;
    registry()[id] = insert;
    return id;
}
void unregisterInsert(std::int64_t id) {
    std::lock_guard<std::mutex> lock(registryMutex());
    registry().erase(id);
}
std::shared_ptr<HostedInsert> findInsert(std::int64_t id) {
    std::lock_guard<std::mutex> lock(registryMutex());
    const auto it = registry().find(id);
    return it == registry().end() ? nullptr : it->second.lock();
}

// ------------------------------------------------------------------------------------------------ processor
ChannelMatrixProcessor::ChannelMatrixProcessor() : engine_(std::make_unique<ChannelMatrixEngine>()) {
    setControllerClass(kControllerUID);
    const auto d = defaultParams();
    for (int i = 0; i < kNumParams; ++i) p_[i].store(d[static_cast<std::size_t>(i)]);
}

ChannelMatrixProcessor::~ChannelMatrixProcessor() { unloadInsert(); }

tresult PLUGIN_API ChannelMatrixProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioInput(STR16("Side-chain (EXT SIDECHAIN)"), SpeakerArr::kStereo, BusTypes::kAux, 0); // off until the host connects it
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    engine_->prepare(sampleRate_, channels_);
    return kResultOk;
}

tresult PLUGIN_API ChannelMatrixProcessor::terminate() {
    unloadInsert();
    return AudioEffect::terminate();
}

tresult PLUGIN_API ChannelMatrixProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns < 1 || numIns > 2 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    if (numIns == 2 && inputs[1] != SpeakerArr::kStereo && inputs[1] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API ChannelMatrixProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API ChannelMatrixProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    if (owned_) owned_->setSampleRate(sampleRate_);
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API ChannelMatrixProcessor::setActive(TBool state) {
    if (state) {
        SpeakerArrangement arr = SpeakerArr::kStereo;
        if (!audioInputs.empty())
            if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
        channels_ = std::clamp(SpeakerArr::getChannelCount(arr), 1, 2);
        engine_->prepare(sampleRate_, channels_);
        if (owned_) owned_->setSampleRate(sampleRate_);
    }
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API ChannelMatrixProcessor::setProcessing(TBool state) {
    if (state) engine_->reset();
    return AudioEffect::setProcessing(state);
}

uint32 PLUGIN_API ChannelMatrixProcessor::getLatencySamples() {
    auto* h = active_.load();
    return h ? static_cast<uint32>(h->latency()) : 0u;
}

// what rings on after the input stops: the dynamics' releases plus the insert's latency
uint32 PLUGIN_API ChannelMatrixProcessor::getTailSamples() {
    const double rel = std::max({logMap(p_[kParamCompRelease].load(), 5.0, 2000.0), logMap(p_[kParamGateRelease].load(), 10.0, 2000.0), 150.0});
    const uint32 own = static_cast<uint32>(sampleRate_ * std::min(2.0, 0.05 + rel / 1000.0));
    return own + getLatencySamples() + (owned_ ? static_cast<uint32>(sampleRate_) : 0u); // an inserted reverb / delay may ring on
}

void ChannelMatrixProcessor::readParameterChanges(IParameterChanges* changes) {
    if (!changes) return;
    const int32 n = changes->getParameterCount();
    for (int32 i = 0; i < n; ++i) {
        IParamValueQueue* q = changes->getParameterData(i);
        if (!q) continue;
        const ParamID id = q->getParameterId();
        const int32 points = q->getPointCount();
        if (points <= 0 || id >= static_cast<ParamID>(kNumParams)) continue;
        int32 offset = 0;
        ParamValue v = 0.0;
        if (q->getPoint(points - 1, offset, v) == kResultTrue) p_[id].store(v, std::memory_order_relaxed);
    }
}

void ChannelMatrixProcessor::writeOutputs(IParameterChanges* out, int frames) {
    for (int c = 0; c < 2; ++c) {
        inAcc_[c] = std::max(inAcc_[c], engine_->takeInputPeak(c < channels_ ? c : 0));
        outAcc_[c] = std::max(outAcc_[c], engine_->takeOutputPeak(c < channels_ ? c : 0));
        bandAcc_[c] = std::max(bandAcc_[c], engine_->takeBandGrDb(c));
    }
    compAcc_ = std::max(compAcc_, engine_->takeCompGrDb());
    gateAcc_ = std::max(gateAcc_, engine_->takeGateGrDb());
    outCounter_ += frames;
    if (!out || static_cast<double>(outCounter_) < sampleRate_ / 30.0) return; // about 30 meter updates per second
    outCounter_ = 0;
    const auto put = [out](ParamID id, double v) {
        int32 index = 0;
        if (IParamValueQueue* q = out->addParameterData(id, index)) {
            int32 pi = 0;
            q->addPoint(0, std::clamp(v, 0.0, 1.0), pi);
        }
    };
    const auto dbOf = [](float lin) { return lin > 1e-7f ? 20.0 * std::log10(static_cast<double>(lin)) : -140.0; };
    put(kOutInPeakL, meterNorm(dbOf(inAcc_[0])));
    put(kOutInPeakR, meterNorm(dbOf(inAcc_[1])));
    put(kOutOutPeakL, meterNorm(dbOf(outAcc_[0])));
    put(kOutOutPeakR, meterNorm(dbOf(outAcc_[1])));
    put(kOutB1Gr, grNorm(bandAcc_[0]));
    put(kOutB2Gr, grNorm(bandAcc_[1]));
    put(kOutCompGr, grNorm(compAcc_));
    put(kOutGateGr, grNorm(gateAcc_));
    put(kOutVu, vuNorm(engine_->vuDb()));
    put(kOutListening, engine_->listening() ? 1.0 : 0.0);
    inAcc_[0] = inAcc_[1] = outAcc_[0] = outAcc_[1] = bandAcc_[0] = bandAcc_[1] = compAcc_ = gateAcc_ = 0.0f;
}

tresult PLUGIN_API ChannelMatrixProcessor::process(ProcessData& data) {
    readParameterChanges(data.inputParameterChanges);
    if (data.numInputs < 1 || data.numOutputs < 1 || data.numSamples <= 0) return kResultOk;
    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    const int ch = std::min(in.numChannels, out.numChannels);
    float** ip = in.channelBuffers32;
    float** op = out.channelBuffers32;
    if (!ip || !op || ch <= 0) return kResultOk;
    // side-chain: only when the host connected and activated the bus and sent its buffers
    const float* const* sc = nullptr;
    int scCh = 0;
    if (data.numInputs > 1 && data.inputs[1].numChannels > 0 && data.inputs[1].channelBuffers32) {
        bool active = true;
        if (audioInputs.size() > 1)
            if (auto* bus = FCast<AudioBus>(audioInputs.at(1))) active = bus->isActive();
        if (active) {
            sc = data.inputs[1].channelBuffers32;
            scCh = data.inputs[1].numChannels;
        }
    }
    std::array<double, kNumParams> pv{};
    for (int i = 0; i < kNumParams; ++i) pv[static_cast<std::size_t>(i)] = p_[i].load(std::memory_order_relaxed);
    audioBusy_.store(true);
    HostedInsert* h = active_.load();
    if (h) h->setProcessContext(data.processContext);
    engine_->process(ip, op, ch, data.numSamples, settingsFromNorm(pv.data()), sc, scCh, h);
    audioBusy_.store(false);
    out.silenceFlags = 0;
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    writeOutputs(data.outputParameterChanges, data.numSamples);
    return kResultOk;
}

// ------------------------------------------------------------------------------------------------ INSERT
void ChannelMatrixProcessor::swapInsert(std::shared_ptr<HostedInsert> next) {
    HostedInsert* raw = next.get();
    if (raw) raw->setSampleRate(sampleRate_);
    active_.store(raw);
    for (int i = 0; i < 2000 && audioBusy_.load(); ++i) std::this_thread::sleep_for(std::chrono::microseconds(250)); // the block in flight
    if (insertId_ != 0) unregisterInsert(insertId_);
    insertId_ = next ? registerInsert(next) : 0;
    retired_ = std::move(owned_); // kept until the controller has heard (it closes the old editor window first)
    owned_ = std::move(next);
}

bool ChannelMatrixProcessor::loadInsert(const PluginEntry& entry, std::string& err) {
    std::shared_ptr<HostedInsert> h(HostedInsert::load(entry, sampleRate_, err).release());
    if (!h) {
        announceInsert(err);
        return false;
    }
    std::weak_ptr<HostedInsert> weak = h;
    h->onLatencyChanged = [this] { announceInsert(); };
    h->onEdited = [this] {
        if (auto* m = allocateMessage()) {
            m->setMessageID(kMsgDirty);
            sendMessage(m);
            m->release();
        }
    };
    swapInsert(std::move(h));
    announceInsert();
    retired_.reset();
    return true;
}

void ChannelMatrixProcessor::unloadInsert() {
    if (!owned_ && !active_.load()) return;
    if (owned_) {
        owned_->onLatencyChanged = nullptr;
        owned_->onEdited = nullptr;
    }
    swapInsert(nullptr);
    announceInsert();
    retired_.reset();
}

void ChannelMatrixProcessor::announceInsert(const std::string& error) {
    auto* m = allocateMessage();
    if (!m) return;
    m->setMessageID(kMsgInsert);
    if (auto* a = m->getAttributes()) {
        a->setInt("id", insertId_);
        const std::string name = owned_ ? owned_->entry().name : std::string();
        const std::string path = owned_ ? owned_->entry().path : std::string();
        a->setBinary("name", name.data(), static_cast<uint32>(name.size()));
        a->setBinary("path", path.data(), static_cast<uint32>(path.size()));
        a->setBinary("error", error.data(), static_cast<uint32>(error.size()));
        a->setInt("latency", owned_ ? owned_->latency() : 0);
    }
    sendMessage(m);
    m->release();
}

tresult PLUGIN_API ChannelMatrixProcessor::notify(IMessage* message) {
    if (!message || !message->getMessageID()) return kInvalidArgument;
    const char* id = message->getMessageID();
    if (std::strcmp(id, kMsgLoad) == 0) {
        auto* a = message->getAttributes();
        PluginEntry e{attrString(a, "path"), attrString(a, "uid"), attrString(a, "name"), {}};
        std::string err;
        loadInsert(e, err);
        return kResultOk;
    }
    if (std::strcmp(id, kMsgUnload) == 0) {
        unloadInsert();
        return kResultOk;
    }
    if (std::strcmp(id, kMsgHello) == 0) {
        announceInsert();
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

// ------------------------------------------------------------------------------------------------ state
tresult PLUGIN_API ChannelMatrixProcessor::setState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 version = 0;
    int32 count = 0;
    if (!s.readInt32u(version) || version < 1 || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i < kNumParams) p_[i].store(std::clamp(v, 0.0, 1.0));
    }
    int32 has = 0;
    if (!s.readInt32(has) || has == 0) {
        unloadInsert();
        return kResultOk;
    }
    std::vector<char> path, uid, name, comp, ctrl;
    if (!readBlob(s, path) || !readBlob(s, uid) || !readBlob(s, name) || !readBlob(s, comp) || !readBlob(s, ctrl)) return kResultFalse;
    const PluginEntry e{std::string(path.begin(), path.end()), std::string(uid.begin(), uid.end()), std::string(name.begin(), name.end()), {}};
    if (owned_ && owned_->entry().path == e.path && owned_->entry().uid == e.uid) {
        owned_->setState(comp, ctrl);
        announceInsert();
        return kResultOk;
    }
    std::string err;
    std::shared_ptr<HostedInsert> h(HostedInsert::load(e, sampleRate_, err).release());
    if (!h) { // the project's insert is not on this computer: keep the strip working without it
        unloadInsert();
        announceInsert(e.name + " is missing: " + err);
        return kResultOk;
    }
    h->setState(comp, ctrl);
    h->onLatencyChanged = [this] { announceInsert(); };
    h->onEdited = [this] {
        if (auto* m = allocateMessage()) {
            m->setMessageID(kMsgDirty);
            sendMessage(m);
            m->release();
        }
    };
    swapInsert(std::move(h));
    announceInsert();
    retired_.reset();
    return kResultOk;
}

tresult PLUGIN_API ChannelMatrixProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumParams);
    for (int i = 0; i < kNumParams; ++i) s.writeDouble(p_[i].load());
    if (!owned_) {
        s.writeInt32(0);
        return kResultOk;
    }
    s.writeInt32(1);
    std::vector<char> comp, ctrl;
    owned_->getState(comp, ctrl);
    const auto& e = owned_->entry();
    writeBlob(s, e.path.data(), e.path.size());
    writeBlob(s, e.uid.data(), e.uid.size());
    writeBlob(s, e.name.data(), e.name.size());
    writeBlob(s, comp.data(), comp.size());
    writeBlob(s, ctrl.data(), ctrl.size());
    return kResultOk;
}

} // namespace hem::cmatrix
