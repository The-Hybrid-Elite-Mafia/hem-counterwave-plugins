// HEM Hum Null - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HumProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::hum {

namespace {
constexpr uint32 kStateVersion = 1;
}

HumProcessor::HumProcessor() : core_(std::make_unique<HumCore>()) {
    setControllerClass(kControllerUID);
    for (int i = 0; i < kNumParams; ++i) p_[i].store(kDefaults[i]);
}

HumProcessor::~HumProcessor() = default;

tresult PLUGIN_API HumProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    prepareCore();
    return kResultOk;
}

tresult PLUGIN_API HumProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns != 1 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API HumProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API HumProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

void HumProcessor::prepareCore() {
    SpeakerArrangement arr = SpeakerArr::kStereo;
    if (!audioInputs.empty())
        if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
    channels_ = std::max(1, SpeakerArr::getChannelCount(arr));
    core_->prepare(sampleRate_, channels_);
    prepareDisplay();
}

void HumProcessor::prepareDisplay() {
    const std::size_t n = HumCore::kSpecPoints;
    if (fft_.size() != n) {
        fft_.prepare(n);
        win_ = rt::hannPeriodic(n);
        scopeIn_.assign(n, 0.0f);
        scopeOut_.assign(n, 0.0f);
        work_.assign(n, {});
    }
    if (displayFs_ == sampleRate_ && !bandLo_.empty()) return;
    displayFs_ = sampleRate_;
    bandLo_.assign(kDisplayBands, 0);
    bandHi_.assign(kDisplayBands, 0);
    const double binHz = sampleRate_ / static_cast<double>(n);
    const int maxBin = static_cast<int>(n / 2) - 1;
    for (int b = 0; b < kDisplayBands; ++b) {
        const double f0 = kDisplayLoHz * std::pow(kDisplayHiHz / kDisplayLoHz, static_cast<double>(b) / kDisplayBands);
        const double f1 = kDisplayLoHz * std::pow(kDisplayHiHz / kDisplayLoHz, static_cast<double>(b + 1) / kDisplayBands);
        int lo = std::clamp(static_cast<int>(std::lround(f0 / binHz)), 1, maxBin);
        int hi = std::clamp(static_cast<int>(std::lround(f1 / binHz)), 1, maxBin);
        if (hi < lo) hi = lo;
        bandLo_[static_cast<std::size_t>(b)] = lo;
        bandHi_[static_cast<std::size_t>(b)] = hi;
    }
}

tresult PLUGIN_API HumProcessor::setActive(TBool state) {
    if (state) prepareCore(); // allocates here, never in process()
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API HumProcessor::setProcessing(TBool state) {
    if (state) core_->reset();
    return AudioEffect::setProcessing(state);
}

void HumProcessor::readParameterChanges(IParameterChanges* changes) {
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

void HumProcessor::writeOutputs(IParameterChanges* out, int frames) {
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
    put(kOutRemovedDb, (static_cast<double>(core_->reductionDb()) + 60.0) / 60.0);
    put(kOutLocked, static_cast<double>(core_->lockedHarmonics()) / kMaxHarm);
    put(kOutWhineDb, (static_cast<double>(core_->whineDb()) + 90.0) / 90.0);
}

tresult PLUGIN_API HumProcessor::process(ProcessData& data) {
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
    const bool listen = pv[kParamListen] > 0.5;
    // The model keeps learning while bypassed, so switching bypass off never starts from nothing.
    core_->process(ip, op, ch, data.numSamples, s, listen, bypass);
    out.silenceFlags = 0;
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    writeOutputs(data.outputParameterChanges, data.numSamples);
    return kResultOk;
}

void HumProcessor::makeDisplay(float* o) {
    prepareDisplay();
    core_->readScope(scopeIn_, scopeOut_);
    const std::size_t n = HumCore::kSpecPoints;
    double wsum = 0.0;
    for (double w : win_) wsum += w;
    const double norm = 2.0 / wsum; // a full-scale sine reads 0 dBFS
    const auto spectrum = [&](const std::vector<float>& x, float* dst) {
        for (std::size_t i = 0; i < n; ++i) work_[i] = {static_cast<double>(x[i]) * win_[i], 0.0};
        fft_.forward(work_.data());
        for (int b = 0; b < kDisplayBands; ++b) {
            double m = 0.0;
            for (int k = bandLo_[static_cast<std::size_t>(b)]; k <= bandHi_[static_cast<std::size_t>(b)]; ++k)
                m = std::max(m, std::abs(work_[static_cast<std::size_t>(k)]) * norm);
            dst[b] = static_cast<float>(m > 1e-9 ? 20.0 * std::log10(m) : -180.0);
        }
    };
    spectrum(scopeIn_, o);
    spectrum(scopeOut_, o + kDisplayBands);
    float* h = o + 2 * kDisplayBands;
    for (int k = 1; k <= kMaxHarm; ++k) {
        h[k - 1] = core_->harmonicDb(k);
        h[kMaxHarm + k - 1] = core_->harmonicGated(k) ? 1.0f : 0.0f;
    }
    float* t = o + 2 * kDisplayBands + 2 * kMaxHarm;
    t[0] = core_->fundamentalHz();
    t[1] = core_->whineHzNow();
    t[2] = core_->whineDb();
    t[3] = static_cast<float>(sampleRate_);
    t[4] = static_cast<float>(core_->lockedHarmonics());
    t[5] = core_->reductionDb();
    t[6] = static_cast<float>(core_->lowTone());
}

tresult PLUGIN_API HumProcessor::setState(IBStream* state) {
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

tresult PLUGIN_API HumProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumParams);
    for (int i = 0; i < kNumParams; ++i) s.writeDouble(p_[i].load());
    return kResultOk;
}

tresult PLUGIN_API HumProcessor::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgDisplayRequest) == 0) {
        std::array<float, kDisplayFloats> buf{};
        makeDisplay(buf.data());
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

} // namespace hem::hum
