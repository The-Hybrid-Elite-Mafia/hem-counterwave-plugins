// HEM Analysis Meters - VST3 audio processor (main input + optional "Original (side-chain)" input).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AnalysisProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::analysis {

namespace {
constexpr uint32 kStateVersion = 1;
}

AnalysisProcessor::AnalysisProcessor() : core_(std::make_unique<AnalysisCore>()) {
    setControllerClass(kControllerUID);
    for (int i = 0; i < kNumParams; ++i) p_[i].store(kDefaults[i]);
}

AnalysisProcessor::~AnalysisProcessor() { core_->shutdown(); }

tresult PLUGIN_API AnalysisProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    // The untouched original (before the cleaning chain): optional, the host routes it here as a side-chain.
    addAudioInput(STR16("Original (side-chain)"), SpeakerArr::kStereo, kAux, 0);
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    return kResultOk;
}

tresult PLUGIN_API AnalysisProcessor::terminate() {
    prepared_.store(false);
    core_->shutdown();
    return AudioEffect::terminate();
}

tresult PLUGIN_API AnalysisProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs,
                                                            int32 numOuts) {
    if (numIns < 1 || numIns > 2 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    if (numIns == 2 && inputs[1] != SpeakerArr::kStereo && inputs[1] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API AnalysisProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API AnalysisProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API AnalysisProcessor::setActive(TBool state) {
    if (state) {
        SpeakerArrangement arr = SpeakerArr::kStereo;
        if (!audioInputs.empty())
            if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
        prepared_.store(false);
        core_->prepare(sampleRate_, std::max(1, SpeakerArr::getChannelCount(arr))); // allocates + starts the analysis thread here
        prepared_.store(true);
    } else {
        prepared_.store(false);
        core_->shutdown();
    }
    return AudioEffect::setActive(state);
}

void AnalysisProcessor::readParameterChanges(IParameterChanges* changes) {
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

tresult PLUGIN_API AnalysisProcessor::process(ProcessData& data) {
    readParameterChanges(data.inputParameterChanges);
    if (data.numInputs < 1 || data.numOutputs < 1 || data.numSamples <= 0) return kResultOk;
    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    float** ip = in.channelBuffers32;
    float** op = out.channelBuffers32;
    if (!ip || !op || in.numChannels <= 0 || out.numChannels <= 0) return kResultOk;
    const float* const* sp = nullptr;
    int sc = 0;
    if (data.numInputs > 1 && data.inputs[1].channelBuffers32 && data.inputs[1].numChannels > 0) {
        if (auto* bus = FCast<AudioBus>(audioInputs.at(1)); bus && bus->isActive()) {
            sp = data.inputs[1].channelBuffers32;
            sc = data.inputs[1].numChannels;
        }
    }
    std::array<double, kNumParams> pv{};
    for (int i = 0; i < kNumParams; ++i) pv[static_cast<std::size_t>(i)] = p_[i].load(std::memory_order_relaxed);
    const Settings s = settingsFromNorm(pv.data());
    const bool bypass = pv[kParamBypass] > 0.5;
    if (!prepared_.load(std::memory_order_acquire)) {
        const int ch = std::min(in.numChannels, out.numChannels);
        for (int c = 0; c < ch; ++c)
            if (op[c] != ip[c]) std::memcpy(op[c], ip[c], static_cast<std::size_t>(data.numSamples) * sizeof(float));
        for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    } else {
        core_->process(ip, in.numChannels, sp, sc, op, out.numChannels, data.numSamples, s, bypass);
    }
    out.silenceFlags = 0;
    return kResultOk;
}

tresult PLUGIN_API AnalysisProcessor::setState(IBStream* state) {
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
    return kResultOk;
}

tresult PLUGIN_API AnalysisProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumParams);
    for (int i = 0; i < kNumParams; ++i) s.writeDouble(p_[i].load());
    return kResultOk;
}

tresult PLUGIN_API AnalysisProcessor::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    const char* id = message->getMessageID();
    if (std::strcmp(id, kMsgReset) == 0) {
        core_->reset(); // the audio thread applies it at the start of its next block
        return kResultOk;
    }
    if (std::strcmp(id, kMsgDisplayRequest) == 0) {
        // UI thread: live values (lock-free reads) and, when asked, the latest analysis (copied under the result mutex)
        int64 wantSnap = 0;
        if (message->getAttributes()) message->getAttributes()->getInt("snap", wantSnap);
        IMessage* reply = allocateMessage();
        if (!reply) return kResultOk;
        reply->setMessageID(kMsgDisplay);
        auto* a = reply->getAttributes();
        std::array<float, kLiveFloats> lv{};
        packLive(core_->live(), lv.data());
        a->setBinary("live", lv.data(), static_cast<uint32>(lv.size() * sizeof(float)));
        a->setFloat("fs", core_->sampleRate());
        if (wantSnap) {
            const Snapshot s = core_->snapshot();
            const std::vector<float> f = packSnapshot(s);
            a->setBinary("snap", f.data(), static_cast<uint32>(f.size() * sizeof(float)));
            a->setBinary("dnaWorst", s.dnaWorst.data(), static_cast<uint32>(s.dnaWorst.size()));
            a->setBinary("otherWorst", s.budgetOtherWorst.data(), static_cast<uint32>(s.budgetOtherWorst.size()));
            a->setBinary("text", s.text.data(), static_cast<uint32>(s.text.size()));
        }
        sendMessage(reply);
        reply->release();
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

} // namespace hem::analysis
