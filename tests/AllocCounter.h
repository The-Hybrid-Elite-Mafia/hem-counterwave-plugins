// HEM CounterWave Plugins - allocation counter for the real-time safety tests.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
// Counts heap allocations made on the current thread while an AllocScope is alive (global operator new is
// replaced in AllocCounter.cpp). Other threads (the render worker) are not counted.
#pragma once
#include <cstdint>

namespace hemtest {
std::uint64_t& threadAllocs() noexcept;
bool& threadCounting() noexcept;
class AllocScope {
public:
    AllocScope() noexcept : start_(threadAllocs()) { threadCounting() = true; }
    ~AllocScope() { threadCounting() = false; }
    std::uint64_t count() const noexcept { return threadAllocs() - start_; }
private:
    std::uint64_t start_;
};
} // namespace hemtest
