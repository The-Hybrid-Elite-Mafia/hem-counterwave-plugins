// HEM Elite Rack - helpers shared by the compressor engine tests (VCA, Optical, Tube).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackComp.h"
#include "RackTestUtil.h"

#include <cmath>
#include <numbers>
#include <vector>

namespace hem::ctest {
using rtest::Buf;

// steady tone level after the engine settled (last half second)
inline double settled(const Buf& o, double f = 1000.0) { return rtest::toneDb(o, f, o.frames() - 24000); }
inline double pk(const Buf& b, double t0, double t1) { return rtest::peakDb(b, static_cast<int>(t0 * 48000), static_cast<int>(t1 * 48000)); }

// a tone that jumps from `lo` to `hi` dBFS at t1 and back at t2
inline Buf step(double lo, double hi, double t1, double t2, double seconds, double f = 1000.0) {
    Buf b = rtest::silence(seconds);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = i / 48000.0;
        const double a = std::pow(10.0, ((t >= t1 && t < t2) ? hi : lo) / 20.0);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] =
            static_cast<float>(a * std::sin(2 * std::numbers::pi * f * t));
    }
    return b;
}

// drum-like hits: 0.5 ms attack, 80 ms decay, every 0.4 s
inline Buf hits(double dbfs, double seconds, double f = 180.0) {
    Buf b = rtest::silence(seconds);
    const double a = std::pow(10.0, dbfs / 20.0);
    for (int i = 0; i < b.frames(); ++i) {
        const double t = std::fmod(i / 48000.0, 0.4);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] =
            static_cast<float>(a * std::min(1.0, t / 0.0005) * std::exp(-t / 0.08) * std::sin(2 * std::numbers::pi * f * t));
    }
    return b;
}

// ms after sample i0 until the trace has moved `frac` of the way from `from` to `to`
inline double settleMs(const std::vector<double>& gr, int i0, double from, double to, double frac) {
    for (std::size_t i = static_cast<std::size_t>(i0); i < gr.size(); ++i)
        if (std::fabs(gr[i] - from) >= frac * std::fabs(to - from)) return (static_cast<double>(i) - i0) / 48.0;
    return 1e9;
}

// a fresh engine with the plugin's defaults and then `set` applied
template <class E>
void setUp(E& e, const rack::PluginInfo& info, const std::vector<std::pair<int, double>>& set, int block) {
    e.prepare(48000.0, block, 2);
    for (std::size_t i = 0; i < info.params.size(); ++i) e.setParam(static_cast<int>(i), info.params[i].def);
    for (auto [k, v] : set) e.setParam(k, v);
}

// run sample by sample and record the gain reduction (dB)
template <class E>
std::vector<double> grTrace(const rack::PluginInfo& info, const Buf& in, const std::vector<std::pair<int, double>>& set) {
    E e;
    setUp(e, info, set, 1);
    std::vector<double> g;
    g.reserve(static_cast<std::size_t>(in.frames()));
    for (int i = 0; i < in.frames(); ++i) {
        const float a = in.ch[0][static_cast<std::size_t>(i)], b = in.ch[1][static_cast<std::size_t>(i)];
        const float* ip[2] = {&a, &b};
        float oa = 0, ob = 0;
        float* op[2] = {&oa, &ob};
        e.process(ip, op, 2, 1, nullptr, 0);
        g.push_back(e.grDb());
    }
    return g;
}

// run with a side-chain key bus
template <class E>
Buf runKeyed(const rack::PluginInfo& info, const Buf& in, const Buf& key, const std::vector<std::pair<int, double>>& set) {
    E e;
    setUp(e, info, set, 256);
    Buf o = rtest::silence(in.frames() / 48000.0);
    for (int s = 0; s + 256 <= in.frames(); s += 256) {
        const float* ip[2] = {&in.ch[0][static_cast<std::size_t>(s)], &in.ch[1][static_cast<std::size_t>(s)]};
        const float* kp[2] = {&key.ch[0][static_cast<std::size_t>(s)], &key.ch[1][static_cast<std::size_t>(s)]};
        float* op[2] = {&o.ch[0][static_cast<std::size_t>(s)], &o.ch[1][static_cast<std::size_t>(s)]};
        e.process(ip, op, 2, 256, kp, 2);
    }
    return o;
}

// a 60 Hz kick-style key burst from t0 to t1
inline Buf keyBurst(double seconds, double t0, double t1) {
    Buf k = rtest::silence(seconds);
    for (int i = static_cast<int>(t0 * 48000); i < static_cast<int>(t1 * 48000); ++i)
        k.ch[0][static_cast<std::size_t>(i)] = k.ch[1][static_cast<std::size_t>(i)] =
            static_cast<float>(0.7 * std::sin(2 * std::numbers::pi * 60.0 * i / 48000.0));
    return k;
}

inline rtest::Buf song() { return rtest::loop(rtest::readWav(rtest::dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }

} // namespace hem::ctest
