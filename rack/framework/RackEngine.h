// HEM Elite Rack - the DSP engine interface every rack plugin implements, and the lock-free telemetry it publishes
// for the faceplate (meters, curves, spectra). No VST3 / GUI headers: engines are tested on their own.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace hem::rack {

// Values the audio thread publishes and the faceplate reads (relaxed atomics: a torn frame only means one meter is
// one block newer than its neighbour, which nobody can see). Slot layout is up to each plugin.
class Telemetry {
public:
    static constexpr int kSlots = 2048;
    static constexpr int kLatencySlot = kSlots - 1; // written by the processor: the engine's current latency
    // also written by the processor (the faceplate's audition player); engines keep their own slots below kFirstFrameworkSlot
    static constexpr int kRateSlot = kSlots - 2;     // host sample rate
    static constexpr int kAudPosSlot = kSlots - 3;   // audition play position (seconds)
    static constexpr int kAudLenSlot = kSlots - 4;   // loaded audition clip length (seconds, 0 = none)
    static constexpr int kAudPlaySlot = kSlots - 5;  // 1 = audition playing
    static constexpr int kFirstFrameworkSlot = kSlots - 16;
    void set(int i, float v) {
        if (i >= 0 && i < kSlots) v_[static_cast<std::size_t>(i)].store(v, std::memory_order_relaxed);
    }
    float get(int i) const { return (i >= 0 && i < kSlots) ? v_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed) : 0.0f; }
    void bump() { seq_.fetch_add(1, std::memory_order_release); }
    uint32_t seq() const { return seq_.load(std::memory_order_acquire); }
private:
    std::array<std::atomic<float>, kSlots> v_{};
    std::atomic<uint32_t> seq_{0};
};

class Engine {
public:
    virtual ~Engine() = default;
    // Called off the audio thread. All memory the engine needs is allocated here.
    virtual void prepare(double sampleRate, int maxBlock, int channels) = 0;
    // Clear filter memories / envelopes (transport start).
    virtual void reset() = 0;
    // Audio thread, before process(), only when the value changed. `plain` is in the parameter's own units.
    virtual void setParam(int index, double plain) = 0;
    // Audio thread. in/out may alias. side = optional side-chain bus (nullptr when not connected).
    virtual void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideChannels) = 0;
    // current latency (may change with a mode switch: the faceplate then asks the host to re-read it)
    virtual int latencySamples() const { return 0; }
    // the most latency any setting can have (sizes the bypass delay line)
    virtual int maxLatencySamples() const { return latencySamples(); }
    virtual double tailSeconds() const { return 0.0; }
    // Audio thread, after process(): write meters / curves for the faceplate.
    virtual void publish(Telemetry&) {}
    // UI thread: the faceplate pressed a momentary action (reset peak hold, learn, capture...). Must be lock-free.
    virtual void action(int /*id*/) {}
    // audio thread, once per processed block: an engine that drives one of its own parameters (automation WRITE)
    // returns true with the parameter index and plain value; the processor sends it to the host as an output
    // parameter change so the host can record it
    virtual bool outputParam(int& /*index*/, double& /*plain*/) { return false; }
    // audio thread, before process(), when the host reports its tempo (beats per minute)
    virtual void setHostTempo(double /*bpm*/) {}
    // host transport at the start of the block: project position in samples and whether the song is playing
    virtual void setHostTransport(double /*projectSamples*/, bool /*playing*/) {}
    // audio thread, before process(): a MIDI note for the coming block (PluginInfo::midiIn). offset = sample within
    // the block, velocity 0..1, on = note-on (a note-on with velocity 0 arrives as a note-off)
    virtual void midiEvent(int /*offset*/, int /*note*/, float /*velocity*/, bool /*on*/) {}
    // audio thread, after process(): notes the engine wants to send (PluginInfo::midiOut), called until it returns false
    virtual bool midiOutEvent(int& /*offset*/, int& /*note*/, float& /*velocity*/, bool& /*on*/) { return false; }
    // MIDI LEARN (PluginInfo::midiLearn): controller number 0-127 moved to value 0..1 (the last value of the block)
    virtual void midiCC(int /*cc*/, double /*value*/) {}
};

} // namespace hem::rack
