// HEM Elite Rack - test helpers.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <numbers>
#include <random>

namespace hem::rtest {

std::string dataPath(const std::string& rel) {
#ifdef HEM_TEST_DATA
    return std::string(HEM_TEST_DATA) + "/" + rel;
#else
    return rel;
#endif
}

Buf readWav(const std::string& path) {
    Buf b;
    std::ifstream f(path, std::ios::binary);
    if (!f) return b;
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0) return b;
    const auto u16 = [&](std::size_t o) { return static_cast<uint32_t>(d[o] | (d[o + 1] << 8)); };
    const auto u32 = [&](std::size_t o) { return static_cast<uint32_t>(d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (static_cast<uint32_t>(d[o + 3]) << 24)); };
    std::size_t p = 12;
    int fmt = 0, chans = 0, bits = 0;
    double fs = 0;
    while (p + 8 <= d.size()) {
        const uint32_t len = u32(p + 4);
        if (std::memcmp(d.data() + p, "fmt ", 4) == 0) {
            fmt = static_cast<int>(u16(p + 8));
            chans = static_cast<int>(u16(p + 10));
            fs = u32(p + 12);
            bits = static_cast<int>(u16(p + 22));
            if (fmt == 0xFFFE) fmt = static_cast<int>(u16(p + 32));
        } else if (std::memcmp(d.data() + p, "data", 4) == 0 && chans > 0) {
            const int bps = bits / 8;
            const std::size_t n = std::min<std::size_t>(len, d.size() - p - 8) / static_cast<std::size_t>(bps * chans);
            b.fs = fs;
            b.ch.assign(static_cast<std::size_t>(chans), std::vector<float>(n));
            const uint8_t* s = d.data() + p + 8;
            for (std::size_t i = 0; i < n; ++i)
                for (int c = 0; c < chans; ++c) {
                    const uint8_t* q = s + (i * static_cast<std::size_t>(chans) + static_cast<std::size_t>(c)) * static_cast<std::size_t>(bps);
                    float v = 0;
                    if (fmt == 3 && bits == 32) std::memcpy(&v, q, 4);
                    else if (bits == 16) v = static_cast<float>(static_cast<int16_t>(q[0] | (q[1] << 8))) / 32768.0f;
                    else if (bits == 24) v = static_cast<float>(static_cast<int32_t>((q[0] << 8) | (q[1] << 16) | (static_cast<uint32_t>(q[2]) << 24)) >> 8) / 8388608.0f;
                    else if (bits == 32) v = static_cast<float>(static_cast<int32_t>(q[0] | (q[1] << 8) | (q[2] << 16) | (static_cast<uint32_t>(q[3]) << 24))) / 2147483648.0f;
                    b.ch[static_cast<std::size_t>(c)][i] = v;
                }
            if (chans == 1) b.ch.push_back(b.ch[0]);
            return b;
        }
        p += 8 + len + (len & 1);
    }
    return b;
}

Buf loop(const Buf& b, double seconds) {
    Buf o;
    o.fs = b.fs;
    const std::size_t n = static_cast<std::size_t>(seconds * b.fs);
    for (const auto& c : b.ch) {
        std::vector<float> v(n);
        for (std::size_t i = 0; i < n; ++i) v[i] = c[i % c.size()];
        o.ch.push_back(std::move(v));
    }
    return o;
}

Buf sine(double f, double dbfs, double seconds, double fs, int channels) {
    Buf b;
    b.fs = fs;
    const double a = std::pow(10.0, dbfs / 20.0);
    const std::size_t n = static_cast<std::size_t>(seconds * fs);
    std::vector<float> v(n);
    for (std::size_t i = 0; i < n; ++i) v[i] = static_cast<float>(a * std::sin(2.0 * std::numbers::pi * f * static_cast<double>(i) / fs));
    b.ch.assign(static_cast<std::size_t>(channels), v);
    return b;
}

Buf noise(double dbfs, double seconds, double fs, int channels, unsigned seed) {
    Buf b;
    b.fs = fs;
    std::mt19937 rng(seed);
    // portable Gaussian (Box-Muller on raw mt19937 output): std::normal_distribution differs between GCC and MSVC
    const double sd = std::pow(10.0, dbfs / 20.0);
    const auto nd = [sd](std::mt19937& g) {
        const double u1 = (static_cast<double>(g()) + 1.0) / 4294967297.0, u2 = static_cast<double>(g()) / 4294967296.0;
        return sd * std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * std::numbers::pi * u2);
    };
    const std::size_t n = static_cast<std::size_t>(seconds * fs);
    for (int c = 0; c < channels; ++c) {
        std::vector<float> v(n);
        for (auto& x : v) x = static_cast<float>(nd(rng));
        b.ch.push_back(std::move(v));
    }
    return b;
}

Buf pink(double dbfs, double seconds, double fs, int channels, unsigned seed) {
    Buf w = noise(0.0, seconds, fs, channels, seed);
    for (auto& c : w.ch) { // Paul Kellet's economy pink filter
        double b0 = 0, b1 = 0, b2 = 0;
        for (auto& x : c) {
            const double in = x;
            b0 = 0.99765 * b0 + in * 0.0990460;
            b1 = 0.96300 * b1 + in * 0.2965164;
            b2 = 0.57000 * b2 + in * 1.0526913;
            x = static_cast<float>(b0 + b1 + b2 + in * 0.1848);
        }
    }
    const double r = rmsDb(w);
    return gain(w, dbfs - r);
}

Buf silence(double seconds, double fs, int channels) {
    Buf b;
    b.fs = fs;
    b.ch.assign(static_cast<std::size_t>(channels), std::vector<float>(static_cast<std::size_t>(seconds * fs), 0.0f));
    return b;
}

Buf gain(const Buf& b, double db) {
    Buf o = b;
    const float g = static_cast<float>(std::pow(10.0, db / 20.0));
    for (auto& c : o.ch)
        for (auto& x : c) x *= g;
    return o;
}

Buf run(const rack::PluginInfo& info, const Buf& in, const std::vector<std::pair<int, double>>& settings, int block, rack::Engine* existing) {
    std::unique_ptr<rack::Engine> own;
    rack::Engine* e = existing;
    if (!e) {
        own = info.makeEngine();
        e = own.get();
        rack::applyDefaults(info, *e);
        for (const auto& [i, v] : settings) e->setParam(i, v);
        e->prepare(in.fs, block, in.channels());
    } else {
        for (const auto& [i, v] : settings) e->setParam(i, v);
    }
    Buf out = in;
    const int n = in.frames(), ch = in.channels();
    rack::Telemetry tel;
    for (int s = 0; s < n; s += block) {
        const int m = std::min(block, n - s);
        const float* ip[2] = {in.ch[0].data() + s, in.ch[static_cast<std::size_t>(std::min(1, ch - 1))].data() + s};
        float* op[2] = {out.ch[0].data() + s, out.ch[static_cast<std::size_t>(std::min(1, ch - 1))].data() + s};
        e->process(ip, op, std::min(ch, 2), m, nullptr, 0);
        e->publish(tel);
    }
    return out;
}

namespace {
void range(const Buf& b, int& from, int& to) {
    if (to < 0 || to > b.frames()) to = b.frames();
    from = std::clamp(from, 0, to);
}
} // namespace

double rmsDb(const Buf& b, int from, int to) {
    range(b, from, to);
    double s = 0;
    std::size_t n = 0;
    for (const auto& c : b.ch)
        for (int i = from; i < to; ++i) { s += static_cast<double>(c[static_cast<std::size_t>(i)]) * c[static_cast<std::size_t>(i)]; ++n; }
    return n ? 10.0 * std::log10(s / static_cast<double>(n) + 1e-30) : -300.0;
}

double peakDb(const Buf& b, int from, int to) {
    range(b, from, to);
    double m = 0;
    for (const auto& c : b.ch)
        for (int i = from; i < to; ++i) m = std::max(m, static_cast<double>(std::fabs(c[static_cast<std::size_t>(i)])));
    return 20.0 * std::log10(m + 1e-30);
}

double toneDb(const Buf& b, double f, int from, int to, int channel) {
    range(b, from, to);
    const auto& c = b.ch[static_cast<std::size_t>(channel)];
    const int n = to - from;
    double re = 0, im = 0, wsum = 0;
    for (int i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / n);
        const double ph = 2.0 * std::numbers::pi * f * i / b.fs;
        re += c[static_cast<std::size_t>(from + i)] * w * std::cos(ph);
        im -= c[static_cast<std::size_t>(from + i)] * w * std::sin(ph);
        wsum += w;
    }
    return 20.0 * std::log10(2.0 * std::sqrt(re * re + im * im) / wsum + 1e-30);
}

double diffDb(const Buf& a, const Buf& b, int lag, int from) {
    double m = 0;
    for (int c = 0; c < std::min(a.channels(), b.channels()); ++c)
        for (int i = from; i + lag < b.frames() && i < a.frames(); ++i)
            m = std::max(m, static_cast<double>(std::fabs(a.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] -
                                                          b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i + lag)])));
    return 20.0 * std::log10(m + 1e-30);
}

bool allFinite(const Buf& b) {
    for (const auto& c : b.ch)
        for (float x : c)
            if (!std::isfinite(x)) return false;
    return true;
}

} // namespace hem::rtest
