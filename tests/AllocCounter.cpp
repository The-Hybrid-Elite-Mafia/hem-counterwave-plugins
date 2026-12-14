// HEM CounterWave Plugins - allocation counter for the real-time safety tests.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AllocCounter.h"

#include <cstdlib>
#include <new>

namespace hemtest {
std::uint64_t& threadAllocs() noexcept { thread_local std::uint64_t n = 0; return n; }
bool& threadCounting() noexcept { thread_local bool on = false; return on; }
} // namespace hemtest

namespace {
void* countedAlloc(std::size_t n) {
    if (hemtest::threadCounting()) ++hemtest::threadAllocs();
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
} // namespace

void* operator new(std::size_t n) { return countedAlloc(n); }
void* operator new[](std::size_t n) { return countedAlloc(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
