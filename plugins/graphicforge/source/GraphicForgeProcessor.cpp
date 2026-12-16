// HEM GraphicForge - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GraphicForgeProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::gforge {

namespace {
constexpr uint32 kStateVersion = 1;
}

GraphicForgeProcessor::GraphicForgeProcessor() : core_(std::make_unique<GraphicForgeCore>()) {
    setControllerClass(kControllerUID);
    for (int i = 0; i < kNumParams; ++i) p_[i].store(kDefaults[i]);
}

GraphicForgeProcessor::~GraphicForgeProcessor() = default;

tresult PLUGIN_API GraphicForgeProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    core_->prepare(sampleRate_, channels_);
    return kResultOk;
}

tresult PLUGIN_API GraphicForgeProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs,
                                                             int32 numOuts) {
    if (numIns != 1 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API GraphicForgeProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API GraphicForgeProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API GraphicForgeProcessor::setActive(TBool state) {
    if (state) {
        SpeakerArrangement arr = SpeakerArr::kStereo;
        if (!audioInputs.empty())
            if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
        channels_ = std::clamp(SpeakerArr::getChannelCount(arr), 1, 2);
        core_->prepare(sampleRate_, channels_);
    }
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API GraphicForgeProcessor::setProcessing(TBool state) {
    if (state) core_->reset();
    return AudioEffect::setProcessing(state);
}

// the bells ring a little after the input stops (the 31 Hz band the longest): report 0.5 s
uint32 PLUGIN_API GraphicForgeProcessor::getTailSamples() { return static_cast<uint32>(sampleRate_ * 0.5); }

void GraphicForgeProcessor::readParameterChanges(IParameterChanges* changes) {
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

void GraphicForgeProcessor::writeOutputs(IParameterChanges* out, int frames) {
    for (int c = 0; c < 2; ++c) peakAcc_[c] = std::max(peakAcc_[c], core_->takeBlockPeak(c < channels_ ? c : 0));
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
    put(kOutPeakL, meterNorm(dbOf(peakAcc_[0])));
    put(kOutPeakR, meterNorm(dbOf(peakAcc_[1])));
    put(kOutHeld, meterNorm(static_cast<double>(core_->heldPeakDb())));
    put(kOutClipL, core_->clipped(0) ? 1.0 : 0.0);
    put(kOutClipR, core_->clipped(channels_ > 1 ? 1 : 0) ? 1.0 : 0.0);
    peakAcc_[0] = peakAcc_[1] = 0.0f;
}

tresult PLUGIN_API GraphicForgeProcessor::process(ProcessData& data) {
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
    core_->process(ip, op, ch, data.numSamples, settingsFromNorm(pv.data()));
    out.silenceFlags = 0;
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    writeOutputs(data.outputParameterChanges, data.numSamples);
    return kResultOk;
}

tresult PLUGIN_API GraphicForgeProcessor::setState(IBStream* state) {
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

tresult PLUGIN_API GraphicForgeProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumParams);
    for (int i = 0; i < kNumParams; ++i) s.writeDouble(p_[i].load());
    return kResultOk;
}

tresult PLUGIN_API GraphicForgeProcessor::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgReset) == 0) {
        int64 what = 0;
        if (message->getAttributes()) message->getAttributes()->getInt("what", what);
        if (what & 1) core_->resetHold();
        if (what & 2) core_->resetClip();
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

} // namespace hem::gforge
