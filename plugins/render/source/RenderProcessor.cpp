// HEM CounterWave Render - VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RenderProcessor.h"

#include "SnapshotCodec.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::render {

namespace {
constexpr int kNumControls = 16;  // 13 + PRIVATE BUILD gap method and AI recipe + SPACE RECLAIM
constexpr uint32 kStateVersion = 2; // 2 = + AI pack folder (UTF-8)
// default (normalised) values: everything dead flat. Gain 0 dB = 0.5, Budget Guard on.
constexpr double kDefaults[kNumControls] = {0, 0, 0, 0, 0, 0, 0, 0.5, 1.0, 0, 0, 0, 0, 0, 0, 0};
} // namespace

RenderProcessor::RenderProcessor() : core_(std::make_unique<RenderCore>()) {
    setControllerClass(kControllerUID);
    for (int i = 0; i < kNumControls; ++i) p_[i].store(kDefaults[i]);
}

RenderProcessor::~RenderProcessor() = default;

tresult PLUGIN_API RenderProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    return kResultOk;
}

tresult PLUGIN_API RenderProcessor::terminate() {
    core_->release();
    return AudioEffect::terminate();
}

tresult PLUGIN_API RenderProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs,
                                                       int32 numOuts) {
    if (numIns != 1 || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API RenderProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API RenderProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API RenderProcessor::setActive(TBool state) {
    if (state) {
        SpeakerArrangement arr = SpeakerArr::kStereo;
        if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
        channels_ = SpeakerArr::getChannelCount(arr);
        // A new sample rate or channel count invalidates a held clip; same format keeps it (host stop / start).
        if (core_->sampleRate() != sampleRate_ || core_->maxFrames() == 0)
            core_->prepare(sampleRate_, channels_, kMaxCaptureSeconds);
    }
    return AudioEffect::setActive(state);
}

Settings RenderProcessor::currentSettings() const noexcept {
    Settings s;
    s.slot[kSlotDenoise] = p_[kParamDenoise].load(std::memory_order_relaxed);
    s.slot[kSlotDeclip] = p_[kParamDeclip].load(std::memory_order_relaxed);
    s.slot[kSlotDeclick] = p_[kParamDeclick].load(std::memory_order_relaxed);
    s.slot[kSlotHum] = p_[kParamHum].load(std::memory_order_relaxed);
    s.slot[kSlotSpectral] = p_[kParamSpectral].load(std::memory_order_relaxed);
    s.slot[kSlotSpace] = p_[kParamSpace].load(std::memory_order_relaxed);
    s.deep = p_[kParamDeep].load(std::memory_order_relaxed) > 0.5;
    s.depth = p_[kParamDepth].load(std::memory_order_relaxed);
    s.budgetGuard = p_[kParamGuard].load(std::memory_order_relaxed) > 0.5;
    s.gapMethod = listIndex(p_[kParamGapMethod].load(std::memory_order_relaxed), kGapMethods);
    s.aiRecipe = listIndex(p_[kParamAiRecipe].load(std::memory_order_relaxed), kAiChoices);
    return s;
}

void RenderProcessor::readParameterChanges(IParameterChanges* changes) {
    if (!changes) return;
    const int32 n = changes->getParameterCount();
    for (int32 i = 0; i < n; ++i) {
        IParamValueQueue* q = changes->getParameterData(i);
        if (!q) continue;
        const ParamID id = q->getParameterId();
        const int32 points = q->getPointCount();
        if (points <= 0 || id >= static_cast<ParamID>(kNumControls)) continue;
        int32 offset = 0;
        ParamValue v = 0.0;
        if (id == kParamAnalyze || id == kParamRender) {
            // momentary buttons: act on every rising edge in the block
            bool& down = id == kParamAnalyze ? analyzeDown_ : renderDown_;
            for (int32 k = 0; k < points; ++k) {
                if (q->getPoint(k, offset, v) != kResultTrue) continue;
                const bool now = v > 0.5;
                if (now && !down) {
                    if (id == kParamAnalyze) core_->requestAnalyze(currentSettings());
                    else core_->requestRender(currentSettings());
                }
                down = now;
            }
            p_[id].store(v, std::memory_order_relaxed);
            continue;
        }
        if (q->getPoint(points - 1, offset, v) == kResultTrue) p_[id].store(v, std::memory_order_relaxed);
    }
}

void RenderProcessor::writeOutputs(IParameterChanges* out, bool playing) {
    if (!out) return;
    // about 20 updates per second is plenty for lamps and meters
    const int every = std::max(1, static_cast<int>(sampleRate_ / 20.0 / 256.0));
    if (++outCounter_ < every) return;
    outCounter_ = 0;
    const auto put = [out](ParamID id, double v) {
        int32 index = 0;
        if (IParamValueQueue* q = out->addParameterData(id, index)) {
            int32 pi = 0;
            q->addPoint(0, std::clamp(v, 0.0, 1.0), pi);
        }
    };
    const double sr = core_->sampleRate() > 0 ? core_->sampleRate() : sampleRate_;
    put(kOutState, static_cast<double>(static_cast<int>(core_->state())) / 8.0);
    put(kOutCaptured, static_cast<double>(core_->capturedFrames()) / sr / kMaxCaptureSeconds);
    put(kOutDnaPass, core_->meter(0));
    put(kOutDnaMargin, core_->meter(1));
    put(kOutBudgetUsed, core_->meter(2));
    put(kOutChange, (static_cast<double>(core_->meter(3)) + 60.0) / 60.0);
    put(kOutPlaying, playing ? 1.0 : 0.0);
}

tresult PLUGIN_API RenderProcessor::process(ProcessData& data) {
    readParameterChanges(data.inputParameterChanges);
    if (data.numInputs < 1 || data.numOutputs < 1 || data.numSamples <= 0) {
        writeOutputs(data.outputParameterChanges, false);
        return kResultOk;
    }
    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    const int ch = std::min(in.numChannels, out.numChannels);
    const int frames = data.numSamples;
    float** ip = in.channelBuffers32;
    float** op = out.channelBuffers32;
    if (!ip || !op || ch <= 0) return kResultOk;

    const ProcessContext* ctx = data.processContext;
    const bool hasTransport = ctx != nullptr;
    const bool playing = ctx ? (ctx->state & ProcessContext::kPlaying) != 0 : true;
    const std::int64_t pos = ctx ? static_cast<std::int64_t>(ctx->projectTimeSamples) : 0;

    // capture always sees the untouched input (before anything is written to the output)
    core_->captureBlock(ip, ch, frames, pos, playing, hasTransport);

    bool used = false;
    const bool bypass = p_[kParamBypass].load(std::memory_order_relaxed) > 0.5;
    if (bypass) {
        // bit-identical pass-through
        for (int c = 0; c < ch; ++c)
            if (op[c] != ip[c]) std::memcpy(op[c], ip[c], static_cast<std::size_t>(frames) * sizeof(float));
        out.silenceFlags = in.silenceFlags;
    } else {
        const bool removed = p_[kParamMonitor].load(std::memory_order_relaxed) > 0.5;
        const double db = gainDbFromNorm(p_[kParamGain].load(std::memory_order_relaxed));
        const float gain = std::abs(db) < 1e-9 ? 1.0f : static_cast<float>(std::pow(10.0, db / 20.0));
        used = core_->playBlock(ip, op, ch, frames, pos, playing, removed, gain);
        out.silenceFlags = (used || removed || gain != 1.0f) ? 0 : in.silenceFlags;
    }
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(frames) * sizeof(float));
    writeOutputs(data.outputParameterChanges, used);
    return kResultOk;
}

tresult PLUGIN_API RenderProcessor::setState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 version = 0;
    if (!s.readInt32u(version) || version < 1) return kResultFalse;
    int32 count = 0;
    if (!s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        // buttons are momentary: never restore them pressed
        if (i < kNumControls && i != kParamAnalyze && i != kParamRender) p_[i].store(std::clamp(v, 0.0, 1.0));
    }
    if (version >= 2) { // PRIVATE BUILD: AI pack folder
        int32 len = 0;
        if (s.readInt32(len) && len > 0 && len < 32768) {
            std::string dir(static_cast<std::size_t>(len), '\0');
            if (state->read(dir.data(), len, nullptr) == kResultOk) core_->setAiPackDir(dir);
        }
    }
    return kResultOk;
}

tresult PLUGIN_API RenderProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateVersion);
    s.writeInt32(kNumControls);
    for (int i = 0; i < kNumControls; ++i) {
        const bool button = i == kParamAnalyze || i == kParamRender;
        s.writeDouble(button ? 0.0 : p_[i].load());
    }
    const std::string dir = core_->aiPackDir(); // PRIVATE BUILD
    s.writeInt32(static_cast<int32>(dir.size()));
    if (!dir.empty()) state->write(const_cast<char*>(dir.data()), static_cast<int32>(dir.size()), nullptr);
    return kResultOk;
}

tresult PLUGIN_API RenderProcessor::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgSnapshotRequest) == 0) {
        // UI thread: copy the measured snapshot and send it to the controller when it changed
        int64 known = -1;
        if (message->getAttributes()) message->getAttributes()->getInt("rev", known);
        const std::uint64_t rev = core_->revision();
        if (known >= 0 && static_cast<std::uint64_t>(known) == rev) return kResultOk;
        const auto bytes = codec::encode(core_->snapshot(), rev);
        if (IMessage* reply = allocateMessage()) {
            reply->setMessageID(kMsgSnapshot);
            reply->getAttributes()->setBinary("snap", bytes.data(), static_cast<uint32>(bytes.size()));
            sendMessage(reply);
            reply->release();
        }
        return kResultOk;
    }
    if (std::strcmp(message->getMessageID(), kMsgAiPack) == 0) { // PRIVATE BUILD: the editor chose the AI pack folder
        const void* data = nullptr;
        uint32 size = 0;
        if (message->getAttributes() && message->getAttributes()->getBinary("path", data, size) == kResultOk)
            core_->setAiPackDir(data && size ? std::string(static_cast<const char*>(data), size) : std::string());
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

} // namespace hem::render
