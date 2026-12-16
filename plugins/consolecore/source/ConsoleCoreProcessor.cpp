// HEM ConsoleCore - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ConsoleCoreProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::ccore {

namespace {
constexpr uint32 kStateVersion = 1;
}

ConsoleCoreProcessor::ConsoleCoreProcessor() : engine_(std::make_unique<ConsoleCoreEngine>()) {
    setControllerClass(kControllerUID);
    const auto d = defaultParams();
    for (int i = 0; i < kNumParams; ++i) p_[i].store(d[static_cast<std::size_t>(i)]);
    lastClipReset_ = d[kParamClipReset];
}

ConsoleCoreProcessor::~ConsoleCoreProcessor() = default;

tresult PLUGIN_API ConsoleCoreProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioInput(STR16("Side-chain (EXT SC)"), SpeakerArr::kStereo, BusTypes::kAux, 0); // off until the host connects it
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    engine_->prepare(sampleRate_, channels_);
    return kResultOk;
}

tresult PLUGIN_API ConsoleCoreProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns < 1 || numIns > 2 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    if (numIns == 2 && inputs[1] != SpeakerArr::kStereo && inputs[1] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API ConsoleCoreProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API ConsoleCoreProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API ConsoleCoreProcessor::setActive(TBool state) {
    if (state) {
        SpeakerArrangement arr = SpeakerArr::kStereo;
        if (!audioInputs.empty())
            if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
        channels_ = std::clamp(SpeakerArr::getChannelCount(arr), 1, 2);
        engine_->prepare(sampleRate_, channels_);
    }
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API ConsoleCoreProcessor::setProcessing(TBool state) {
    if (state) engine_->reset();
    return AudioEffect::setProcessing(state);
}

// the gate / compressor release is the only thing that rings on after the input stops
uint32 PLUGIN_API ConsoleCoreProcessor::getTailSamples() {
    const double rel = std::max(releaseFromNorm(p_[kParamCompRelease].load()), releaseFromNorm(p_[kParamGateRelease].load()));
    return static_cast<uint32>(sampleRate_ * std::min(2.0, 0.05 + rel / 1000.0));
}

void ConsoleCoreProcessor::readParameterChanges(IParameterChanges* changes) {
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

void ConsoleCoreProcessor::writeOutputs(IParameterChanges* out, int frames) {
    for (int c = 0; c < 2; ++c) outAcc_[c] = std::max(outAcc_[c], engine_->takeOutputPeak(c < channels_ ? c : 0));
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
    put(kOutCompGr, grNorm(compAcc_));
    put(kOutGateGr, grNorm(gateAcc_));
    put(kOutPeakL, meterNorm(dbOf(outAcc_[0])));
    put(kOutPeakR, meterNorm(dbOf(outAcc_[1])));
    put(kOutVu, vuNorm(engine_->vuDb()));
    put(kOutClip, engine_->clipped() ? 1.0 : 0.0);
    outAcc_[0] = outAcc_[1] = compAcc_ = gateAcc_ = 0.0f;
}

tresult PLUGIN_API ConsoleCoreProcessor::process(ProcessData& data) {
    readParameterChanges(data.inputParameterChanges);
    const double reset = p_[kParamClipReset].load(std::memory_order_relaxed);
    if (reset != lastClipReset_) { // CLIP RESET: every change of the hidden parameter clears the lamp
        lastClipReset_ = reset;
        engine_->resetClip();
    }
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
    engine_->process(ip, op, ch, data.numSamples, settingsFromNorm(pv.data()), sc, scCh);
    out.silenceFlags = 0;
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    writeOutputs(data.outputParameterChanges, data.numSamples);
    return kResultOk;
}

tresult PLUGIN_API ConsoleCoreProcessor::setState(IBStream* state) {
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
    lastClipReset_ = p_[kParamClipReset].load();
    return kResultOk;
}

tresult PLUGIN_API ConsoleCoreProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumParams);
    for (int i = 0; i < kNumParams; ++i) s.writeDouble(p_[i].load());
    return kResultOk;
}

} // namespace hem::ccore
