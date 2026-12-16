// HEM Elite Rack - small WAV reader / writer for the faceplate's LOAD AUDIO and MASTER / STEM EXPORT buttons.
// Reads 16/24/32-bit PCM and 32/64-bit float (plain or WAVE_FORMAT_EXTENSIBLE), any channel count (first two kept);
// writes 24-bit PCM stereo. UTF-8 paths (Windows file names with accents work). Off the audio thread only.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace hem::rack {

struct WavAudio {
    double rate = 48000.0;
    std::vector<float> l, r;   // r == l for mono files
    std::size_t frames() const { return l.size(); }
};

inline std::filesystem::path utf8Path(const std::string& s) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

namespace wavdetail {
inline uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
inline uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
inline void put16(std::vector<uint8_t>& v, uint16_t x) { v.push_back(static_cast<uint8_t>(x)); v.push_back(static_cast<uint8_t>(x >> 8)); }
} // namespace wavdetail

// false + err on failure
inline bool readWavFile(const std::string& path, WavAudio& out, std::string& err) {
    using namespace wavdetail;
    std::ifstream f(utf8Path(path), std::ios::binary);
    if (!f) { err = "can't open the file"; return false; }
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
        err = "not a WAV file";
        return false;
    }
    int fmt = 0, ch = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t* data = nullptr;
    std::size_t dataLen = 0;
    std::size_t pos = 12;
    while (pos + 8 <= b.size()) {
        const uint8_t* c = b.data() + pos;
        const std::size_t len = u32(c + 4);
        const std::size_t avail = std::min<std::size_t>(len, b.size() - pos - 8);
        if (std::memcmp(c, "fmt ", 4) == 0 && avail >= 16) {
            fmt = u16(c + 8);
            ch = u16(c + 10);
            rate = u32(c + 12);
            bits = u16(c + 22);
            if (fmt == 0xFFFE && avail >= 26) fmt = u16(c + 8 + 24); // extensible: sub-format GUID starts with the tag
        } else if (std::memcmp(c, "data", 4) == 0) {
            data = c + 8;
            dataLen = avail;
        }
        pos += 8 + len + (len & 1);
    }
    if (!data || ch < 1 || rate < 8000) { err = "WAV file has no audio"; return false; }
    const bool flt = fmt == 3;
    if (!(fmt == 1 || flt) || !(bits == 16 || bits == 24 || bits == 32 || (flt && bits == 64))) {
        err = "unsupported WAV format (use 16/24/32-bit PCM or float)";
        return false;
    }
    const int bps = bits / 8;
    const std::size_t frames = dataLen / static_cast<std::size_t>(bps * ch);
    out.rate = rate;
    out.l.assign(frames, 0.0f);
    out.r.assign(frames, 0.0f);
    auto sample = [&](const uint8_t* p) -> float {
        if (flt) {
            if (bits == 32) { float v; std::memcpy(&v, p, 4); return std::isfinite(v) ? v : 0.0f; }
            double v; std::memcpy(&v, p, 8); return std::isfinite(v) ? static_cast<float>(v) : 0.0f;
        }
        if (bits == 16) return static_cast<float>(static_cast<int16_t>(u16(p)) / 32768.0);
        if (bits == 24) {
            int32_t v = p[0] | (p[1] << 8) | (p[2] << 16);
            if (v & 0x800000) v -= 0x1000000;
            return static_cast<float>(v / 8388608.0);
        }
        return static_cast<float>(static_cast<int32_t>(u32(p)) / 2147483648.0);
    };
    for (std::size_t i = 0; i < frames; ++i) {
        const uint8_t* p = data + i * static_cast<std::size_t>(bps * ch);
        out.l[i] = sample(p);
        out.r[i] = ch > 1 ? sample(p + bps) : out.l[i];
    }
    if (frames == 0) { err = "WAV file is empty"; return false; }
    return true;
}

// 24-bit PCM stereo (values clamped to full scale)
inline bool writeWav24(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, double rate, std::string& err) {
    using namespace wavdetail;
    const std::size_t n = std::min(l.size(), r.size());
    std::vector<uint8_t> v;
    v.reserve(44 + n * 6);
    v.insert(v.end(), {'R', 'I', 'F', 'F'});
    put32(v, static_cast<uint32_t>(36 + n * 6));
    v.insert(v.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(v, 16);
    put16(v, 1);
    put16(v, 2);
    put32(v, static_cast<uint32_t>(std::lround(rate)));
    put32(v, static_cast<uint32_t>(std::lround(rate)) * 6);
    put16(v, 6);
    put16(v, 24);
    v.insert(v.end(), {'d', 'a', 't', 'a'});
    put32(v, static_cast<uint32_t>(n * 6));
    for (std::size_t i = 0; i < n; ++i)
        for (float s : {l[i], r[i]}) {
            const double c = std::clamp(static_cast<double>(std::isfinite(s) ? s : 0.0f), -1.0, 8388607.0 / 8388608.0);
            const int32_t q = static_cast<int32_t>(std::lround(c * 8388608.0));
            v.push_back(static_cast<uint8_t>(q));
            v.push_back(static_cast<uint8_t>(q >> 8));
            v.push_back(static_cast<uint8_t>(q >> 16));
        }
    std::ofstream f(utf8Path(path), std::ios::binary);
    if (!f) { err = "can't write the file"; return false; }
    f.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(v.size()));
    if (!f) { err = "disk full or file locked"; return false; }
    return true;
}

// cubic (Catmull-Rom) resample, for audition at the host's rate
inline std::vector<float> resampleCubic(const std::vector<float>& x, double from, double to) {
    if (std::fabs(from - to) < 0.5 || x.empty()) return x;
    const double step = from / to;
    const std::size_t n = static_cast<std::size_t>(static_cast<double>(x.size()) / step);
    std::vector<float> y(n);
    const auto at = [&](long i) { return x[static_cast<std::size_t>(std::clamp<long>(i, 0, static_cast<long>(x.size()) - 1))]; };
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) * step;
        const long k = static_cast<long>(t);
        const double u = t - static_cast<double>(k);
        const double a = at(k - 1), b0 = at(k), c = at(k + 1), d = at(k + 2);
        y[i] = static_cast<float>(b0 + 0.5 * u * (c - a + u * (2.0 * a - 5.0 * b0 + 4.0 * c - d + u * (3.0 * (b0 - c) + d - a))));
    }
    return y;
}

} // namespace hem::rack
