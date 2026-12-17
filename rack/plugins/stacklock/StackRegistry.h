// HEM StackLock - the shared table through which the StackLock instances of one session see each other.
// Every instance owns one slot: it publishes its track name, ref group, REF / CAP / SOLO / MUTE / LVL, capture state
// and meter there, plus (off the audio thread) its analysed capture and the overview of its aligned render, which the
// other instances read to align against and to draw. The track list leaves requests for other tracks in their slot.
// Audio-thread fields are plain atomics; the shared_ptr fields are only touched by worker and UI threads.
// Instances only meet when the host runs them in one process (the normal case); a sandboxed one works alone.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "StackLockCore.h"
#include "StackLockParams.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>

namespace hem::stacklock {

struct Request {
    std::atomic<int> pending{0};
    std::atomic<float> value{0.0f};
    void post(float v) {
        value.store(v, std::memory_order_relaxed);
        pending.store(1, std::memory_order_release);
    }
    bool take(float& v) {
        if (pending.exchange(0, std::memory_order_acquire) == 0) return false;
        v = value.load(std::memory_order_relaxed);
        return true;
    }
};

// capture states (Slot::state and the engine's own)
enum CapState : int { kCapNone = 0, kCapRecording, kCapAnalysing, kCapReady, kCapClearing };

struct Slot {
    std::atomic<const void*> owner{nullptr};
    std::atomic<int> name{0}, group{0}, ref{0}, cap{0}, solo{0}, mute{0}, state{0}, rendering{0}, order{0};
    std::atomic<uint64_t> refStamp{0}, soloStamp{0};
    std::atomic<float> lvl{0.0f}, meter{-120.0f};
    Request reqRef, reqCap, reqSolo, reqMute, reqLvl;
    std::atomic<std::shared_ptr<const Capture>> capture;
    std::atomic<std::shared_ptr<const Render>> render;
    bool active() const { return owner.load(std::memory_order_acquire) != nullptr; }
};

struct Registry {
    static constexpr int kSlots = 32;
    std::array<Slot, kSlots> slots{};
    std::atomic<uint64_t> counter{0}, captureAll{0}, linkStamp{0};
    std::array<std::atomic<double>, kNumGlobal> linkVal{};
    static Registry& get() {
        static Registry r;
        return r;
    }
    uint64_t stamp() { return counter.fetch_add(1) + 1; }
    int claim(const void* who) {
        for (int i = 0; i < kSlots; ++i) {
            const void* expect = nullptr;
            auto& s = slots[static_cast<std::size_t>(i)];
            if (s.owner.compare_exchange_strong(expect, who)) {
                s.order.store(static_cast<int>(stamp()));
                return i;
            }
        }
        return -1;
    }
    void release(int i, const void* who) {
        if (i < 0 || i >= kSlots) return;
        auto& s = slots[static_cast<std::size_t>(i)];
        s.ref.store(0);
        s.solo.store(0);
        s.mute.store(0);
        s.cap.store(0);
        s.state.store(0);
        s.capture.store(nullptr);
        s.render.store(nullptr);
        const void* expect = who;
        s.owner.compare_exchange_strong(expect, nullptr);
        // the last track gone: the next session starts with fresh linked settings
        bool any = false;
        for (const auto& o : slots) any = any || o.active();
        if (!any) linkStamp.store(0);
    }
    bool anySolo() const {
        for (const auto& s : slots)
            if (s.active() && s.solo.load(std::memory_order_relaxed)) return true;
        return false;
    }
    // the reference track of a group (the newest REF wins when two claim it), -1 = none; `except` = the asking slot
    int refOf(int group, int except = -1) const {
        int best = -1;
        uint64_t bs = 0;
        for (int i = 0; i < kSlots; ++i) {
            const auto& s = slots[static_cast<std::size_t>(i)];
            if (i == except || !s.active() || !s.ref.load() || s.group.load() != group) continue;
            if (best < 0 || s.refStamp.load() > bs) { best = i; bs = s.refStamp.load(); }
        }
        return best;
    }
    int countTracks() const {
        int n = 0;
        for (const auto& s : slots) n += s.active() ? 1 : 0;
        return n;
    }
    int countRefs() const {
        int n = 0;
        for (int g = 0; g < kRefGroups; ++g) n += refOf(g) >= 0 ? 1 : 0;
        return n;
    }
    // active slots in the order they were added (the track list)
    int ordered(std::array<int, kSlots>& out) const {
        int n = 0;
        for (int i = 0; i < kSlots; ++i)
            if (slots[static_cast<std::size_t>(i)].active()) out[static_cast<std::size_t>(n++)] = i;
        std::sort(out.begin(), out.begin() + n, [&](int a, int b) {
            return slots[static_cast<std::size_t>(a)].order.load() < slots[static_cast<std::size_t>(b)].order.load();
        });
        return n;
    }
};

} // namespace hem::stacklock
