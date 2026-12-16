// HEM Elite Rack - test helpers: real audio clips, test signals, running an engine, measuring the result.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "RackPlugin.h"

#include <string>
#include <vector>

namespace hem::rtest {

struct Buf {
    double fs = 48000.0;
    std::vector<std::vector<float>> ch;
    int frames() const { return ch.empty() ? 0 : static_cast<int>(ch[0].size()); }
    int channels() const { return static_cast<int>(ch.size()); }
};

// real song clips that ship with the engine kit (engine_kit/tests/data/real_suno/...)
std::string dataPath(const std::string& rel);
Buf readWav(const std::string& path);           // PCM 16/24/32 and float; empty Buf on failure
Buf loop(const Buf& b, double seconds);          // repeat a clip to a length

Buf sine(double f, double dbfs, double seconds, double fs = 48000.0, int channels = 2);
Buf noise(double dbfs, double seconds, double fs = 48000.0, int channels = 2, unsigned seed = 1); // white
Buf pink(double dbfs, double seconds, double fs = 48000.0, int channels = 2, unsigned seed = 1);
Buf silence(double seconds, double fs = 48000.0, int channels = 2);
Buf gain(const Buf& b, double db);

// run a fresh engine (defaults + the given plain settings) over the buffer in blocks
Buf run(const rack::PluginInfo& info, const Buf& in, const std::vector<std::pair<int, double>>& settings, int block = 256,
        rack::Engine* existing = nullptr);

double rmsDb(const Buf& b, int from = 0, int to = -1);
double peakDb(const Buf& b, int from = 0, int to = -1);
// level of one frequency (Goertzel, Hann), dBFS of a sine of that amplitude
double toneDb(const Buf& b, double f, int from = 0, int to = -1, int channel = 0);
// largest sample difference between two buffers (after `lag` samples of b), dB
double diffDb(const Buf& a, const Buf& b, int lag = 0, int from = 0);
bool allFinite(const Buf& b);

} // namespace hem::rtest
