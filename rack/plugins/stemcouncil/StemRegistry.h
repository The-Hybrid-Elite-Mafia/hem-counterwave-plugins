// HEM StemCouncil - the shared table through which the StemCouncil instances of one session see each other.
// Every instance owns one slot; it publishes its channel number, name, group, fader, pan, mute, solo, stage chips and
// meters there, and reads the requests other instances (their strip row) leave for it. Lock-free: plain atomics, each
// request field with its own "pending" flag. Instances only meet when the host runs them in the same process (the
// normal case); a sandboxed / bridged instance simply shows itself alone.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>

namespace hem::stemcouncil {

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

struct Slot {
    std::atomic<const void*> owner{nullptr};
    std::atomic<int> channel{0}, name{0}, group{0}, chips{0}, mute{0}, solo{0}, chanLink{0};
    std::atomic<float> fader{0.0f}, pan{0.0f}, outL{-120.0f}, outR{-120.0f};
    Request reqFader, reqPan, reqMute, reqSolo, reqGroup, reqChannel;
    bool active() const { return owner.load(std::memory_order_acquire) != nullptr; }
};

struct GroupShared {
    std::atomic<int> lock{0}, name{-1};   // name -1 = not set yet (first member's own name wins)
};

struct Registry {
    static constexpr int kSlots = 32;
    std::array<Slot, kSlots> slots{};
    std::array<GroupShared, 9> groups{};  // index 1..8
    static Registry& get() {
        static Registry r;
        return r;
    }
    int claim(const void* who) {
        for (int i = 0; i < kSlots; ++i) {
            const void* expect = nullptr;
            if (slots[static_cast<std::size_t>(i)].owner.compare_exchange_strong(expect, who)) return i;
        }
        return -1;
    }
    void release(int i, const void* who) {
        if (i < 0 || i >= kSlots) return;
        auto& s = slots[static_cast<std::size_t>(i)];
        const void* expect = who;
        s.solo.store(0);
        s.mute.store(0);
        s.owner.compare_exchange_strong(expect, nullptr);
    }
    bool anySolo() const {
        for (const auto& s : slots)
            if (s.active() && s.solo.load(std::memory_order_relaxed)) return true;
        return false;
    }
    // GROUP LOCK: a fader move of `delta` dB on slot `from` moves every other linked member of its group by the same
    // amount (members with CHANNEL LINK on, when the group is locked and the moved channel is linked too)
    int linkedFaderMove(int from, double delta) {
        if (from < 0 || from >= kSlots || delta == 0.0) return 0;
        const auto& F = slots[static_cast<std::size_t>(from)];
        const int g = F.group.load();
        if (g < 1 || g > 8 || !groups[static_cast<std::size_t>(g)].lock.load() || !F.chanLink.load()) return 0;
        int n = 0;
        for (int i = 0; i < kSlots; ++i) {
            auto& S = slots[static_cast<std::size_t>(i)];
            if (i == from || !S.active() || S.group.load() != g || !S.chanLink.load()) continue;
            const double v = std::clamp(static_cast<double>(S.fader.load()) + delta, -60.0, 12.0);
            S.fader.store(static_cast<float>(v)); // shown at once; the owner confirms it on its next block
            S.reqFader.post(static_cast<float>(v));
            ++n;
        }
        return n;
    }
    // first active slot showing channel number ch (1-based), -1 = none
    int slotOfChannel(int ch) const {
        for (int i = 0; i < kSlots; ++i)
            if (slots[static_cast<std::size_t>(i)].active() && slots[static_cast<std::size_t>(i)].channel.load() == ch) return i;
        return -1;
    }
};

} // namespace hem::stemcouncil
