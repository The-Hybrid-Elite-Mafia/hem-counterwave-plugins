// HEM Elite Rack - parameter tables shared by engine, processor, controller, editor and tests (no VST3 / GUI headers).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace hem::rack {

enum class Kind { Lin, Log, List, Toggle };

struct Param {
    std::string name;    // shown in the host ("Band 1 Gain")
    std::string unit;    // "dB", "Hz", "ms", "%", "x", ""
    Kind kind = Kind::Lin;
    double min = 0.0, max = 1.0, def = 0.0;
    std::vector<std::string> items; // List: one entry per position
    int decimals = 1;
    bool hidden = false;            // not shown to the host (internal), still saved
    bool display = false;           // display-only setting (meter view...): presets leave it alone
    std::string offText;            // if set, a Lin / Log value at (or under) min is shown as this ("OFF")

    int steps() const {
        if (kind == Kind::Toggle) return 1;
        if (kind == Kind::List) return std::max(1, static_cast<int>(items.size()) - 1);
        return 0;
    }
    double toPlain(double n) const {
        n = std::clamp(n, 0.0, 1.0);
        switch (kind) {
        case Kind::Lin: return min + (max - min) * n;
        case Kind::Log: return min * std::pow(max / min, n);
        case Kind::List: return std::round(n * steps());
        case Kind::Toggle: return n >= 0.5 ? 1.0 : 0.0;
        }
        return 0.0;
    }
    double toNorm(double p) const {
        switch (kind) {
        case Kind::Lin: return max > min ? std::clamp((p - min) / (max - min), 0.0, 1.0) : 0.0;
        case Kind::Log: return std::clamp(std::log(std::max(p, min) / min) / std::log(max / min), 0.0, 1.0);
        case Kind::List: return std::clamp(std::round(p) / steps(), 0.0, 1.0);
        case Kind::Toggle: return p >= 0.5 ? 1.0 : 0.0;
        }
        return 0.0;
    }
    double defNorm() const { return toNorm(def); }
    std::string format(double plain) const {
        char b[64];
        switch (kind) {
        case Kind::List: {
            const int i = std::clamp(static_cast<int>(std::lround(plain)), 0, static_cast<int>(items.size()) - 1);
            return items.empty() ? std::string() : items[static_cast<std::size_t>(i)];
        }
        case Kind::Toggle: return plain >= 0.5 ? "ON" : "OFF";
        default: break;
        }
        if (!offText.empty() && plain <= min + 1e-9 * std::max(1.0, std::fabs(min))) return offText;
        if (unit == "Hz") {
            if (plain >= 1000.0) std::snprintf(b, sizeof b, plain >= 10000.0 ? "%.1f kHz" : "%.2f kHz", plain / 1000.0);
            else std::snprintf(b, sizeof b, plain >= 100.0 ? "%.0f Hz" : "%.1f Hz", plain);
            return b;
        }
        if (unit == "ms" && plain >= 1000.0) {
            std::snprintf(b, sizeof b, "%.2f s", plain / 1000.0);
            return b;
        }
        double v = plain;
        if (std::fabs(v) < 0.5 * std::pow(10.0, -decimals)) v = 0.0; // no "-0.0"
        const bool plus = unit == "dB" && min < 0.0 && v > 0.0;
        std::snprintf(b, sizeof b, "%s%.*f%s%s", plus ? "+" : "", decimals, v, unit.empty() || unit[0] == ':' ? "" : " ", unit.c_str()); // "4.0:1"
        return b;
    }
    // parse what a user typed in the host ("12", "-3 dB", "1.5k", "on")
    bool parse(const std::string& s, double& plain) const {
        if (kind == Kind::List) {
            for (std::size_t i = 0; i < items.size(); ++i)
                if (items[i] == s) { plain = static_cast<double>(i); return true; }
        }
        if (kind == Kind::Toggle) {
            if (s == "ON" || s == "on" || s == "1") { plain = 1.0; return true; }
            if (s == "OFF" || s == "off" || s == "0") { plain = 0.0; return true; }
        }
        if (!offText.empty() && s == offText) { plain = min; return true; }
        char* end = nullptr;
        double v = std::strtod(s.c_str(), &end);
        if (end == s.c_str()) return false;
        while (end && *end == ' ') ++end;
        if (end && (*end == 'k' || *end == 'K')) v *= 1000.0;
        plain = std::clamp(v, std::min(min, max), std::max(min, max));
        return true;
    }
};

inline Param lin(std::string name, std::string unit, double mn, double mx, double def, int dec = 1) {
    Param p; p.name = std::move(name); p.unit = std::move(unit); p.kind = Kind::Lin; p.min = mn; p.max = mx; p.def = def; p.decimals = dec;
    return p;
}
inline Param logp(std::string name, std::string unit, double mn, double mx, double def, int dec = 1) {
    Param p = lin(std::move(name), std::move(unit), mn, mx, def, dec); p.kind = Kind::Log;
    return p;
}
inline Param list(std::string name, std::vector<std::string> items, int def = 0) {
    Param p; p.name = std::move(name); p.kind = Kind::List; p.items = std::move(items); p.min = 0;
    p.max = static_cast<double>(p.items.size() - 1); p.def = def; p.decimals = 0;
    return p;
}
inline Param toggle(std::string name, bool def = false) {
    Param p; p.name = std::move(name); p.kind = Kind::Toggle; p.min = 0; p.max = 1; p.def = def ? 1.0 : 0.0; p.decimals = 0;
    return p;
}

struct Preset {
    std::string name;
    std::vector<std::pair<int, double>> values; // (param index, plain value); params not listed go to their defaults
};

} // namespace hem::rack
