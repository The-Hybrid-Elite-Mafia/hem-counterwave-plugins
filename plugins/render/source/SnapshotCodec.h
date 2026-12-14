// HEM CounterWave Render - packs the measured snapshot into one binary message (processor -> controller).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RenderCore.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace hem::render::codec {

inline constexpr std::uint32_t kMagic = 0x48454D53; // "HEMS"

class Writer {
public:
    template <class T> void pod(const T& v) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        buf.insert(buf.end(), p, p + sizeof(T));
    }
    void str(const std::string& s) {
        pod(static_cast<std::uint32_t>(s.size()));
        buf.insert(buf.end(), s.begin(), s.end());
    }
    void floats(const std::vector<float>& v) {
        pod(static_cast<std::uint32_t>(v.size()));
        const auto* p = reinterpret_cast<const std::uint8_t*>(v.data());
        buf.insert(buf.end(), p, p + v.size() * sizeof(float));
    }
    std::vector<std::uint8_t> buf;
};

class Reader {
public:
    Reader(const void* data, std::size_t size) : p_(static_cast<const std::uint8_t*>(data)), n_(size) {}
    template <class T> bool pod(T& v) {
        if (pos_ + sizeof(T) > n_) return false;
        std::memcpy(&v, p_ + pos_, sizeof(T));
        pos_ += sizeof(T);
        return true;
    }
    bool str(std::string& s) {
        std::uint32_t len = 0;
        if (!pod(len) || pos_ + len > n_) return false;
        s.assign(reinterpret_cast<const char*>(p_ + pos_), len);
        pos_ += len;
        return true;
    }
    bool floats(std::vector<float>& v) {
        std::uint32_t len = 0;
        if (!pod(len) || pos_ + static_cast<std::size_t>(len) * sizeof(float) > n_ || len > (1u << 20)) return false;
        v.resize(len);
        std::memcpy(v.data(), p_ + pos_, len * sizeof(float));
        pos_ += len * sizeof(float);
        return true;
    }
private:
    const std::uint8_t* p_;
    std::size_t n_, pos_ = 0;
};

inline std::vector<std::uint8_t> encode(const Snapshot& s, std::uint64_t revision) {
    Writer w;
    w.pod(kMagic);
    w.pod(revision);
    w.pod(static_cast<std::int32_t>(s.state));
    w.pod(s.capturedSeconds);
    w.pod(s.clipStartSeconds);
    w.pod(static_cast<std::int32_t>(s.actionsProposed));
    w.pod(static_cast<std::int32_t>(s.stagesKept));
    w.pod(static_cast<std::int32_t>(s.dnaChecks));
    w.pod(static_cast<std::int32_t>(s.dnaPassed));
    w.pod(s.dnaWorstRatio);
    w.pod(s.budgetWorstSpent);
    w.pod(static_cast<std::uint8_t>(s.budgetJudged ? 1 : 0));
    w.pod(s.changeDbReSong);
    w.pod(s.jobMs);
    w.str(s.status);
    w.str(s.planText);
    w.floats(s.spectrumIn);
    w.floats(s.spectrumOut);
    w.floats(s.removedWave);
    w.floats(s.scopeMid);
    w.floats(s.scopeSide);
    return std::move(w.buf);
}

inline bool decode(const void* data, std::size_t size, Snapshot& s, std::uint64_t& revision) {
    Reader r(data, size);
    std::uint32_t magic = 0;
    std::int32_t st = 0, ap = 0, sk = 0, dc = 0, dp = 0;
    std::uint8_t bj = 0;
    if (!r.pod(magic) || magic != kMagic) return false;
    bool ok = r.pod(revision) && r.pod(st) && r.pod(s.capturedSeconds) && r.pod(s.clipStartSeconds) && r.pod(ap) && r.pod(sk) &&
              r.pod(dc) && r.pod(dp) && r.pod(s.dnaWorstRatio) && r.pod(s.budgetWorstSpent) && r.pod(bj) && r.pod(s.changeDbReSong) &&
              r.pod(s.jobMs) && r.str(s.status) && r.str(s.planText) && r.floats(s.spectrumIn) && r.floats(s.spectrumOut) &&
              r.floats(s.removedWave) && r.floats(s.scopeMid) && r.floats(s.scopeSide);
    if (!ok || st < 0 || st > static_cast<std::int32_t>(State::Failed)) return false;
    s.state = static_cast<State>(st);
    s.actionsProposed = ap;
    s.stagesKept = sk;
    s.dnaChecks = dc;
    s.dnaPassed = dp;
    s.budgetJudged = bj != 0;
    return true;
}

} // namespace hem::render::codec
