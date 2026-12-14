// HEM Resonance Guard - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ResonanceProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::res {

namespace {
constexpr uint32 kStateVersion = 1;
}

ResonanceProcessor::ResonanceProcessor() : core_(std::make_unique<ResonanceCore>()) {
    setControllerClass(kControllerUID);
    for (int i = 0; i < kNumParams; ++i) p_[i].store(kDefaults[i]);
}

ResonanceProcessor::~ResonanceProcessor() = default;

tresult PLUGIN_API ResonanceProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    prepareCore(); // so the latency is known before the first setActive
    return kResultOk;
}

tresult PLUGIN_API ResonanceProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs,
                                                          int32 numOuts) {
    if (numIns != 1 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API ResonanceProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API ResonanceProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

void ResonanceProcessor::prepareCore() {
    SpeakerArrangement arr = SpeakerArr::kStereo;
    if (!audioInputs.empty())
        if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
    channels_ = std::max(1, SpeakerArr::getChannelCount(arr));
    core_->prepare(sampleRate_, channels_, halfWindowFromNorm(p_[kParamDetection].load()));
}

tresult PLUGIN_API ResonanceProcessor::setActive(TBool state) {
    if (state) prepareCore(); // allocates here, never in process(); picks up a new DETECTION (latency)
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API ResonanceProcessor::setProcessing(TBool state) {
    if (state) core_->reset();
    return AudioEffect::setProcessing(state);
}

uint32 PLUGIN_API ResonanceProcessor::getLatencySamples() { return static_cast<uint32>(core_->latencySamples()); }
uint32 PLUGIN_API ResonanceProcessor::getTailSamples() { return static_cast<uint32>(core_->latencySamples()); }

void ResonanceProcessor::readParameterChanges(IParameterChanges* changes) {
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

void ResonanceProcessor::writeOutputs(IParameterChanges* out, int frames) {
    if (!out) return;
    outCounter_ += frames;
    if (static_cast<double>(outCounter_) < sampleRate_ / 30.0) return; // about 30 meter updates per second
    outCounter_ = 0;
    const auto put = [out](ParamID id, double v) {
        int32 index = 0;
        if (IParamValueQueue* q = out->addParameterData(id, index)) {
            int32 pi = 0;
            q->addPoint(0, std::clamp(v, 0.0, 1.0), pi);
        }
    };
    put(kOutInputDb, (static_cast<double>(core_->inputPeakDb()) + 60.0) / 60.0);
    put(kOutGrDb, static_cast<double>(core_->reductionDb()) / kMaxCutDb);
    put(kOutBudgetUsed, static_cast<double>(core_->budgetUsed()));
    put(kOutCount, static_cast<double>(core_->resonanceCount()) / 32.0);
}

tresult PLUGIN_API ResonanceProcessor::process(ProcessData& data) {
    readParameterChanges(data.inputParameterChanges);
    if (data.numInputs < 1 || data.numOutputs < 1 || data.numSamples <= 0) return kResultOk;
    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    const int ch = std::min(in.numChannels, out.numChannels);
    float** ip = in.channelBuffers32;
    float** op = out.channelBuffers32;
    if (!ip || !op || ch <= 0) return kResultOk;

    std::array<double, kNumParams> pv{};
    for (int i = 0; i < kNumParams; ++i) pv[static_cast<std::size_t>(i)] = p_[i].load(std::memory_order_relaxed);
    const Settings s = settingsFromNorm(pv.data());
    const bool bypass = pv[kParamBypass] > 0.5;
    const bool listen = pv[kParamHear] > 0.5;
    // The delay line runs in every mode, so switching bypass never jumps in time (the host compensates the latency).
    core_->process(ip, op, ch, data.numSamples, s, listen, bypass);
    out.silenceFlags = 0;
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    writeOutputs(data.outputParameterChanges, data.numSamples);
    return kResultOk;
}

tresult PLUGIN_API ResonanceProcessor::setState(IBStream* state) {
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

tresult PLUGIN_API ResonanceProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumParams);
    for (int i = 0; i < kNumParams; ++i) s.writeDouble(p_[i].load());
    return kResultOk;
}

tresult PLUGIN_API ResonanceProcessor::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplayRequest) == 0) {
        // UI thread: copy the live spectrum + applied gain (seqlock) and send it with the latency actually in use
        std::array<float, kDispFloats> buf{};
        std::array<float, ResonanceCore::kDisplayBands> spec{}, gain{};
        if (!core_->readDisplay(spec, gain)) return kResultOk;
        std::copy(spec.begin(), spec.end(), buf.begin());
        std::copy(gain.begin(), gain.end(), buf.begin() + ResonanceCore::kDisplayBands);
        buf[2 * ResonanceCore::kDisplayBands] = static_cast<float>(core_->latencySamples());
        buf[2 * ResonanceCore::kDisplayBands + 1] = static_cast<float>(core_->halfWindow());
        buf[2 * ResonanceCore::kDisplayBands + 2] = static_cast<float>(sampleRate_);
        buf[2 * ResonanceCore::kDisplayBands + 3] = static_cast<float>(core_->resonanceCount());
        if (IMessage* reply = allocateMessage()) {
            reply->setMessageID(kMsgDisplay);
            reply->getAttributes()->setBinary("disp", buf.data(), static_cast<uint32>(buf.size() * sizeof(float)));
            sendMessage(reply);
            reply->release();
        }
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

} // namespace hem::res
