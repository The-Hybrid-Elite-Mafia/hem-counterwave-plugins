// HEM Elite Rack - generic VST3 audio processor.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackProcessor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::rack {

namespace {
constexpr uint32 kStateMagic = 0x48454D52; // "HEMR"
constexpr uint32 kStateVersion = 1;
}

RackProcessor::RackProcessor(const PluginInfo& info) : info_(info) {
    setControllerClass(FUID(info.controllerUid[0], info.controllerUid[1], info.controllerUid[2], info.controllerUid[3]));
    nParams_ = static_cast<int>(info.params.size());
    norm_ = std::make_unique<std::atomic<double>[]>(static_cast<std::size_t>(nParams_ + 1));
    for (int i = 0; i < nParams_; ++i) norm_[static_cast<std::size_t>(i)].store(info.params[static_cast<std::size_t>(i)].defNorm());
    norm_[static_cast<std::size_t>(nParams_)].store(0.0);
    applied_.assign(static_cast<std::size_t>(nParams_), -1.0);
    engine_ = info.makeEngine();
    snap_.assign(Telemetry::kSlots, 0.0f);
}

RackProcessor::~RackProcessor() {
    freeRetired();
    delete pendingClip_.exchange(nullptr);
    delete clip_;
}


void RackProcessor::freeRetired() { delete retiredClip_.exchange(nullptr, std::memory_order_acq_rel); }

tresult PLUGIN_API RackProcessor::initialize(FUnknown* context) {
    const tresult r = AudioEffect::initialize(context);
    if (r != kResultOk) return r;
    addAudioInput(STR16("Input"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
    if (info_.sidechain) addAudioInput(STR16("Side-chain"), SpeakerArr::kStereo, BusTypes::kAux, 0);
    if (info_.midiIn || info_.midiLearn) addEventInput(STR16("MIDI In"), 16);
    if (info_.midiOut) addEventOutput(STR16("MIDI Out"), 16);
    prepareEngine();
    return kResultOk;
}

tresult PLUGIN_API RackProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs, int32 numOuts) {
    const int32 wantIns = info_.sidechain ? 2 : 1;
    if (numIns != wantIns || numOuts != 1) return kResultFalse;
    if (inputs[0] != outputs[0]) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo && inputs[0] != SpeakerArr::kMono) return kResultFalse;
    if (info_.sidechain && inputs[1] != SpeakerArr::kStereo && inputs[1] != SpeakerArr::kMono) return kResultFalse;
    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API RackProcessor::canProcessSampleSize(int32 symbolicSampleSize) {
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API RackProcessor::setupProcessing(ProcessSetup& setup) {
    sampleRate_ = setup.sampleRate;
    maxBlock_ = std::max(1, setup.maxSamplesPerBlock);
    return AudioEffect::setupProcessing(setup);
}

void RackProcessor::prepareEngine() {
    engine_->prepare(sampleRate_, maxBlock_, channels_);
    for (int i = 0; i < nParams_; ++i) {
        const double plain = info_.params[static_cast<std::size_t>(i)].toPlain(norm_[static_cast<std::size_t>(i)].load());
        engine_->setParam(i, plain);
        applied_[static_cast<std::size_t>(i)] = norm_[static_cast<std::size_t>(i)].load();
    }
    engine_->reset();
    latency_ = std::max(0, engine_->latencySamples());
    dryLen_ = std::max(engine_->maxLatencySamples(), latency_) + 1;
    dryLine_.assign(2, std::vector<float>(static_cast<std::size_t>(dryLen_), 0.0f));
    wetBuf_.assign(2, std::vector<float>(static_cast<std::size_t>(maxBlock_), 0.0f));
    audIn_.assign(2, std::vector<float>(static_cast<std::size_t>(maxBlock_), 0.0f));
    dryPos_ = 0;
    bypassMix_ = norm_[static_cast<std::size_t>(nParams_)].load() >= 0.5 ? 1.0f : 0.0f;
}

tresult PLUGIN_API RackProcessor::setActive(TBool state) {
    if (state) {
        SpeakerArrangement arr = SpeakerArr::kStereo;
        if (!audioInputs.empty())
            if (auto* bus = FCast<AudioBus>(audioInputs.at(0))) arr = bus->getArrangement();
        channels_ = std::clamp(SpeakerArr::getChannelCount(arr), 1, 2);
        prepareEngine();
    }
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API RackProcessor::setProcessing(TBool state) {
    if (state) engine_->reset();
    return AudioEffect::setProcessing(state);
}

uint32 PLUGIN_API RackProcessor::getLatencySamples() { return static_cast<uint32>(std::max(0, engine_->latencySamples())); }
uint32 PLUGIN_API RackProcessor::getTailSamples() { return static_cast<uint32>(std::max(0.0, engine_->tailSeconds()) * sampleRate_); }

void RackProcessor::applyChanged() {
    for (int i = 0; i < nParams_; ++i) {
        const double n = norm_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
        if (n != applied_[static_cast<std::size_t>(i)]) {
            applied_[static_cast<std::size_t>(i)] = n;
            engine_->setParam(i, info_.params[static_cast<std::size_t>(i)].toPlain(n));
        }
    }
}

tresult PLUGIN_API RackProcessor::process(ProcessData& data) {
    if (IParameterChanges* ch = data.inputParameterChanges) {
        const int32 n = ch->getParameterCount();
        for (int32 i = 0; i < n; ++i) {
            IParamValueQueue* q = ch->getParameterData(i);
            if (!q) continue;
            const ParamID id = q->getParameterId();
            const int32 pts = q->getPointCount();
            int32 off = 0;
            ParamValue v = 0.0;
            if (pts > 0 && id <= static_cast<ParamID>(nParams_) && q->getPoint(pts - 1, off, v) == kResultTrue)
                norm_[id].store(std::clamp(v, 0.0, 1.0), std::memory_order_relaxed);
            else if (info_.midiLearn && pts > 0 && id >= kMidiCcBase && id < kMidiCcBase + 128 && q->getPoint(pts - 1, off, v) == kResultTrue)
                engine_->midiCC(static_cast<int>(id - kMidiCcBase), std::clamp(v, 0.0, 1.0));
        }
    }
    applyChanged();
    // host tempo for tempo-synced engines (delay times)
    if (data.processContext && (data.processContext->state & ProcessContext::kTempoValid) && data.processContext->tempo > 0.0)
        engine_->setHostTempo(data.processContext->tempo);
    if (data.processContext)
        engine_->setHostTransport(static_cast<double>(data.processContext->projectTimeSamples),
                                  (data.processContext->state & ProcessContext::kPlaying) != 0);
    const int act = pendingAction_.exchange(-1, std::memory_order_acq_rel);
    if (act >= 0) engine_->action(act);
    // audition player: take a newly loaded clip once the retired slot is free to park the old one in (the message
    // thread frees it at the next poll); nothing is allocated or freed here
    if (!retiredClip_.load(std::memory_order_acquire)) {
        if (AuditionClip* nc = pendingClip_.exchange(nullptr, std::memory_order_acq_rel)) {
            retiredClip_.store(clip_, std::memory_order_release);
            clip_ = nc;
            playPos_ = 0;
            playing_ = false;
        }
    }
    const int tcmd = transport_.exchange(-1, std::memory_order_acq_rel);
    if (tcmd == 0) playing_ = false;
    else if (tcmd == 1) playing_ = clip_ != nullptr && !clip_->l.empty();
    else if (tcmd == 2) playPos_ = 0;
    else if (tcmd == 3) {
        playing_ = false;
        if (clip_ && !retiredClip_.load(std::memory_order_acquire)) {
            retiredClip_.store(clip_, std::memory_order_release);
            clip_ = nullptr;
        }
    }

    if (data.numInputs < 1 || data.numOutputs < 1 || data.numSamples <= 0) return kResultOk;
    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    const int ch = std::min({in.numChannels, out.numChannels, 2});
    float** ip = in.channelBuffers32;
    float** op = out.channelBuffers32;
    if (!ip || !op || ch <= 0) return kResultOk;
    const float* const* side = nullptr;
    int sideCh = 0;
    if (info_.sidechain && data.numInputs > 1 && data.inputs[1].channelBuffers32 && data.inputs[1].numChannels > 0) {
        side = data.inputs[1].channelBuffers32;
        sideCh = std::min(2, data.inputs[1].numChannels);
    }

    const bool bypass = norm_[static_cast<std::size_t>(nParams_)].load(std::memory_order_relaxed) >= 0.5;
    const int L = std::min(engine_->latencySamples(), dryLen_ - 1);
    const float step = 1.0f / std::max(1.0f, static_cast<float>(sampleRate_ * 0.01)); // 10 ms crossfade
    int done = 0;
    while (done < data.numSamples) {
        const int n = std::min(maxBlock_, data.numSamples - done);
        const float* inP[2] = {ip[0] + done, ip[ch > 1 ? 1 : 0] + done};
        if (playing_ && clip_) { // audition: the loaded file replaces the track's input (looping)
            const std::size_t len = clip_->l.size();
            for (int i = 0; i < n; ++i) {
                audIn_[0][static_cast<std::size_t>(i)] = clip_->l[playPos_];
                audIn_[1][static_cast<std::size_t>(i)] = clip_->r[playPos_];
                if (++playPos_ >= len) playPos_ = 0;
            }
            if (ch == 1)
                for (int i = 0; i < n; ++i) audIn_[0][static_cast<std::size_t>(i)] = 0.5f * (audIn_[0][static_cast<std::size_t>(i)] + audIn_[1][static_cast<std::size_t>(i)]);
            inP[0] = audIn_[0].data();
            inP[1] = audIn_[ch > 1 ? 1 : 0].data();
        }
        float* wetP[2] = {wetBuf_[0].data(), wetBuf_[1].data()};
        // MIDI notes that fall inside this slice, offsets made relative to it
        if (info_.midiIn && data.inputEvents) {
            const int32 ne = data.inputEvents->getEventCount();
            for (int32 k = 0; k < ne; ++k) {
                Event e{};
                if (data.inputEvents->getEvent(k, e) != kResultOk || e.sampleOffset < done || e.sampleOffset >= done + n) continue;
                if (e.type == Event::kNoteOnEvent)
                    engine_->midiEvent(e.sampleOffset - done, e.noteOn.pitch, e.noteOn.velocity, e.noteOn.velocity > 0.0f);
                else if (e.type == Event::kNoteOffEvent)
                    engine_->midiEvent(e.sampleOffset - done, e.noteOff.pitch, 0.0f, false);
            }
        }
        // the engine writes to its own buffer, so the input is still intact for the dry (bypass) path
        engine_->process(inP, wetP, ch, n, side, sideCh);
        if (info_.midiOut) {
            int mo = 0, mn = 0;
            float mv = 0.0f;
            bool mon = false;
            while (engine_->midiOutEvent(mo, mn, mv, mon)) {
                if (!data.outputEvents) continue;
                Event e{};
                e.busIndex = 0;
                e.sampleOffset = done + std::clamp(mo, 0, n - 1);
                if (mon) {
                    e.type = Event::kNoteOnEvent;
                    e.noteOn.channel = 0;
                    e.noteOn.pitch = static_cast<int16>(mn);
                    e.noteOn.velocity = mv;
                    e.noteOn.noteId = -1;
                } else {
                    e.type = Event::kNoteOffEvent;
                    e.noteOff.channel = 0;
                    e.noteOff.pitch = static_cast<int16>(mn);
                    e.noteOff.velocity = 0.0f;
                    e.noteOff.noteId = -1;
                }
                data.outputEvents->addEvent(e);
            }
        }
        {
            int oi = -1;
            double ov = 0.0;
            // several per slice (MIDI LEARN writes its map and the learned control together); capped so a busy engine can't spin
            for (int guard = 0; guard < 32 && engine_->outputParam(oi, ov); ++guard) {
                if (oi < 0 || oi >= nParams_) continue;
                const double on = info_.params[static_cast<std::size_t>(oi)].toNorm(ov);
                int32 qi = 0;
                if (data.outputParameterChanges)
                    if (IParamValueQueue* q = data.outputParameterChanges->addParameterData(static_cast<ParamID>(oi), qi)) {
                        int32 pi = 0;
                        q->addPoint(done, on, pi);
                    }
                norm_[static_cast<std::size_t>(oi)].store(on, std::memory_order_relaxed);
                applied_[static_cast<std::size_t>(oi)] = on;
            }
        }
        const bool fading = bypass || bypassMix_ > 0.0f;
        float mixEnd = bypassMix_;
        for (int c = 0; c < ch; ++c) {
            auto& dl = dryLine_[static_cast<std::size_t>(c)];
            int pos = dryPos_;
            float mix = bypassMix_;
            for (int i = 0; i < n; ++i) {
                dl[static_cast<std::size_t>(pos)] = inP[c][i];
                float o = wetP[c][i];
                if (fading) {
                    int rd = pos - L;
                    if (rd < 0) rd += dryLen_;
                    const float dry = dl[static_cast<std::size_t>(rd)];
                    mix = bypass ? std::min(1.0f, mix + step) : std::max(0.0f, mix - step);
                    o = mix >= 1.0f ? dry : o + (dry - o) * mix; // fully bypassed = the dry input, bit for bit
                }
                op[c][done + i] = o;
                if (++pos >= dryLen_) pos = 0;
            }
            mixEnd = mix;
        }
        bypassMix_ = mixEnd;
        dryPos_ = (dryPos_ + n) % dryLen_;
        done += n;
    }
    out.silenceFlags = 0;
    for (int c = ch; c < out.numChannels; ++c) std::memset(op[c], 0, static_cast<std::size_t>(data.numSamples) * sizeof(float));
    engine_->publish(telemetry_);
    telemetry_.set(Telemetry::kLatencySlot, static_cast<float>(engine_->latencySamples()));
    telemetry_.set(Telemetry::kRateSlot, static_cast<float>(sampleRate_));
    telemetry_.set(Telemetry::kAudLenSlot, clip_ ? static_cast<float>(static_cast<double>(clip_->l.size()) / sampleRate_) : 0.0f);
    telemetry_.set(Telemetry::kAudPosSlot, static_cast<float>(static_cast<double>(playPos_) / sampleRate_));
    telemetry_.set(Telemetry::kAudPlaySlot, playing_ ? 1.0f : 0.0f);
    telemetry_.bump();
    return kResultOk;
}

tresult PLUGIN_API RackProcessor::setState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 magic = 0, version = 0;
    int32 count = 0;
    if (!s.readInt32u(magic) || magic != kStateMagic || !s.readInt32u(version) || version < 1 || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i <= nParams_) norm_[static_cast<std::size_t>(i)].store(std::clamp(v, 0.0, 1.0));
    }
    return kResultOk;
}

tresult PLUGIN_API RackProcessor::getState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    s.writeInt32u(kStateMagic);
    s.writeInt32u(kStateVersion);
    s.writeInt32(nParams_ + 1);
    for (int i = 0; i <= nParams_; ++i) s.writeDouble(norm_[static_cast<std::size_t>(i)].load());
    return kResultOk;
}

tresult PLUGIN_API RackProcessor::notify(IMessage* message) {
    if (!message) return kInvalidArgument;
    if (std::strcmp(message->getMessageID(), kMsgPoll) == 0) {
        freeRetired();
        int64 count = 0;
        if (message->getAttributes()) message->getAttributes()->getInt("count", count);
        const int n = std::clamp(static_cast<int>(count), 0, Telemetry::kSlots);
        for (int i = 0; i < n; ++i) snap_[static_cast<std::size_t>(i)] = telemetry_.get(i);
        if (IMessage* reply = allocateMessage()) {
            reply->setMessageID(kMsgSnap);
            reply->getAttributes()->setBinary("data", snap_.data(), static_cast<uint32>(n * sizeof(float)));
            sendMessage(reply);
            reply->release();
        }
        return kResultOk;
    }
    if (std::strcmp(message->getMessageID(), kMsgAction) == 0) {
        int64 id = -1;
        if (message->getAttributes()) message->getAttributes()->getInt("id", id);
        pendingAction_.store(static_cast<int>(id), std::memory_order_release);
        return kResultOk;
    }
    if (std::strcmp(message->getMessageID(), kMsgAudio) == 0) {
        const void* l = nullptr;
        const void* r = nullptr;
        uint32 nl = 0, nr = 0;
        IAttributeList* a = message->getAttributes();
        if (a && a->getBinary("l", l, nl) == kResultOk && a->getBinary("r", r, nr) == kResultOk && l && r && nl == nr && nl >= sizeof(float)) {
            freeRetired();
            auto* c = new AuditionClip;
            c->l.assign(static_cast<const float*>(l), static_cast<const float*>(l) + nl / sizeof(float));
            c->r.assign(static_cast<const float*>(r), static_cast<const float*>(r) + nr / sizeof(float));
            delete pendingClip_.exchange(c, std::memory_order_acq_rel); // a clip the audio thread never took
        }
        return kResultOk;
    }
    if (std::strcmp(message->getMessageID(), kMsgTransport) == 0) {
        int64 cmd = -1;
        if (message->getAttributes()) message->getAttributes()->getInt("cmd", cmd);
        transport_.store(static_cast<int>(cmd), std::memory_order_release);
        return kResultOk;
    }
    return AudioEffect::notify(message);
}

} // namespace hem::rack
