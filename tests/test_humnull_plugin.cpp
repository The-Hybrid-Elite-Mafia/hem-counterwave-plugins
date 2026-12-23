// HEM Hum Null - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every control is compared with the engine run directly with the same settings (so the host value really
// reaches the DSP), and must move the output. The meters and the screen data are checked against the signal.
#include "HumProcessor.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <numbers>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::hum;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;
constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kWhineHz = 15734.0;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

struct Host {
    HumProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs;
    Host() {
        proc = new HumProcessor();
        proc->initialize(nullptr);
        SpeakerArrangement st = SpeakerArr::kStereo;
        proc->setBusArrangements(&st, 1, &st, 1);
        ProcessSetup setup{kRealtime, kSample32, kBlock, kFs};
        proc->setupProcessing(setup);
        start();
    }
    ~Host() {
        stop();
        proc->terminate();
        proc->release();
    }
    void start() {
        proc->setActive(true);
        proc->setProcessing(true);
    }
    void stop() {
        proc->setProcessing(false);
        proc->setActive(false);
    }
    void set(ParamID id, double v) { pending[id] = v; }
    void setAll(const double* p) {
        for (int i = 0; i < kNumParams; ++i) set(static_cast<ParamID>(i), p[i]);
    }
    cw::AudioBuffer run(const cw::AudioBuffer& in) {
        const std::size_t n = in.frames();
        cw::AudioBuffer out(2, n, kFs);
        std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
        for (std::size_t p = 0; p < n; p += kBlock) {
            const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
            for (int i = 0; i < f; ++i) {
                l[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(0)[p + static_cast<std::size_t>(i)]);
                r[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(1)[p + static_cast<std::size_t>(i)]);
            }
            float* ins[2] = {l.data(), r.data()};
            float* outs[2] = {ol.data(), orr.data()};
            AudioBusBuffers ib{}, ob{};
            ib.numChannels = 2;
            ib.channelBuffers32 = ins;
            ob.numChannels = 2;
            ob.channelBuffers32 = outs;
            ParameterChanges inChanges, outChanges;
            for (auto& [id, v] : pending) {
                int32 idx = 0;
                if (auto* q = inChanges.addParameterData(id, idx)) q->addPoint(0, v, idx);
            }
            pending.clear();
            ProcessData d{};
            d.processMode = kRealtime;
            d.symbolicSampleSize = kSample32;
            d.numSamples = f;
            d.numInputs = 1;
            d.numOutputs = 1;
            d.inputs = &ib;
            d.outputs = &ob;
            d.inputParameterChanges = &inChanges;
            d.outputParameterChanges = &outChanges;
            proc->process(d);
            for (int32 i = 0; i < outChanges.getParameterCount(); ++i) {
                auto* q = outChanges.getParameterData(i);
                int32 off = 0;
                ParamValue v = 0;
                if (q && q->getPointCount() > 0 && q->getPoint(q->getPointCount() - 1, off, v) == kResultTrue) outputs[q->getParameterId()] = v;
            }
            for (int i = 0; i < f; ++i) {
                out.channel(0)[p + static_cast<std::size_t>(i)] = ol[static_cast<std::size_t>(i)];
                out.channel(1)[p + static_cast<std::size_t>(i)] = orr[static_cast<std::size_t>(i)];
            }
        }
        return out;
    }
};

cw::AudioBuffer f32(cw::AudioBuffer b) {
    for (int c = 0; c < b.channels(); ++c)
        for (auto& v : b.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return b;
}

// The engine alone, same block size, same settings: what the processor must produce.
cw::AudioBuffer direct(const cw::AudioBuffer& in, const double* p) {
    HumCore core;
    core.prepare(kFs, 2);
    const Settings s = settingsFromNorm(p);
    const bool listen = p[kParamListen] > 0.5, bypass = p[kParamBypass] > 0.5;
    cw::AudioBuffer out(2, in.frames(), kFs);
    std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    for (std::size_t q = 0; q < in.frames(); q += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.frames() - q));
        for (int i = 0; i < f; ++i) {
            l[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(0)[q + static_cast<std::size_t>(i)]);
            r[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(1)[q + static_cast<std::size_t>(i)]);
        }
        const float* ins[2] = {l.data(), r.data()};
        float* outs[2] = {ol.data(), orr.data()};
        core.process(ins, outs, 2, f, s, listen, bypass);
        for (int i = 0; i < f; ++i) {
            out.channel(0)[q + static_cast<std::size_t>(i)] = ol[static_cast<std::size_t>(i)];
            out.channel(1)[q + static_cast<std::size_t>(i)] = orr[static_cast<std::size_t>(i)];
        }
    }
    return out;
}

bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}
double diffEnergy(const cw::AudioBuffer& a, const cw::AudioBuffer& b, std::size_t from = 0) {
    double e = 0.0;
    for (int c = 0; c < a.channels(); ++c)
        for (std::size_t i = from; i < a.frames(); ++i) {
            const double d = a.channel(c)[i] - b.channel(c)[i];
            e += d * d;
        }
    return e;
}

// Lab voice with 60 Hz mains hum (harmonics 1, 2, 3, 5 with slow +-0.02 Hz drift, like the app test) at -22 dB re
// the music, and a steady whine at 15.734 kHz at -60 dBFS.
struct Material {
    cw::AudioBuffer clean, dirty;
};
Material makeMaterial(double seconds) {
    Material m;
    m.clean = f32(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, seconds, 2026));
    double ms = 0.0;
    for (double v : m.clean.channel(0)) ms += v * v;
    const double musicRms = std::sqrt(ms / static_cast<double>(m.clean.frames()));
    const double a1 = musicRms * std::sqrt(2.0) * std::pow(10.0, -22.0 / 20.0);
    const int ks[] = {1, 2, 3, 5};
    const double rel[] = {1.0, 0.5, 0.35, 0.2}, ph0[] = {0.3, 1.9, 4.1, 2.2};
    m.dirty = m.clean;
    const std::size_t n = m.clean.frames();
    for (int k = 0; k < 4; ++k) {
        double ph = ph0[k];
        for (std::size_t t = 0; t < n; ++t) {
            const double drift = 0.02 * std::sin(kTwoPi * static_cast<double>(t) / (60.0 * kFs));
            ph += kTwoPi * ks[k] * (60.0 + drift) / kFs;
            const double v = a1 * rel[k] * std::sin(ph);
            m.dirty.channel(0)[t] += v;
            m.dirty.channel(1)[t] += v;
        }
    }
    const double aw = std::pow(10.0, -60.0 / 20.0);
    for (std::size_t t = 0; t < n; ++t) {
        const double v = aw * std::sin(kTwoPi * kWhineHz * static_cast<double>(t) / kFs + 0.7);
        m.dirty.channel(0)[t] += v;
        m.dirty.channel(1)[t] += v;
    }
    m.dirty = f32(m.dirty);
    return m;
}
} // namespace

TEST(hum_plugin_default_load_and_bypass_are_the_input) {
    const auto m = makeMaterial(6.0);
    Host h;
    INFO("reported latency %u samples, tail %u", h.proc->getLatencySamples(), h.proc->getTailSamples());
    CHECK(h.proc->getLatencySamples() == 0u);
    const auto out = h.run(m.dirty);
    INFO("default load (HUM DEPTH 0 %%): output %s the input", same(out, m.dirty) ? "is bit for bit" : "DIFFERS from");
    CHECK(same(out, m.dirty));
    h.stop();
    h.start();
    h.set(kParamDepth, 1.0);
    h.set(kParamWhine, normFromWhineHz(kWhineHz));
    h.set(kParamBypass, 1.0);
    const auto byp = h.run(m.dirty);
    INFO("bypass with HUM DEPTH 100 %% and the whine filter on: %s", same(byp, m.dirty) ? "bit for bit the input" : "DIFFERS");
    CHECK(same(byp, m.dirty));
}

TEST(hum_plugin_every_control_reaches_the_engine) {
    const auto m = makeMaterial(16.0);
    double base[kNumParams];
    for (int i = 0; i < kNumParams; ++i) base[i] = kDefaults[i];
    base[kParamDepth] = 1.0;
    const auto refOut = direct(m.dirty, base);
    const std::size_t settle = static_cast<std::size_t>(4.0 * kFs);
    INFO("base (HUM DEPTH 100 %%, AUTO): hum + whine left %.1f dB re the injected after 4 s", db(diffEnergy(refOut, m.clean, settle) / diffEnergy(m.dirty, m.clean, settle)));
    struct Case { ParamID id; double v; const char* name; };
    const Case cases[] = {
        {kParamDepth, 0.5, "HUM DEPTH 50 %"},
        {kParamBase, 0.5, "BASE FREQ 60 Hz"},
        {kParamBase, 0.0, "BASE FREQ 50 Hz"},
        {kParamHarmonics, 1.0 / 15.0, "HARMONICS 2"},
        {kParamWhine, normFromWhineHz(kWhineHz), "WHINE FILTER 15734 Hz"},
        {kParamBandwidth, 1.0, "BANDWIDTH +-1 Hz"},
        {kParamDecay, 0.0, "DECAY / SMOOTH 0.25 s"},
        {kParamAdapt, 1.0, "DYNAMIC ADAPTATION 100 %"},
        {kParamMode, 0.0, "MODE FIXED"},
        {kParamListen, 1.0, "LISTEN (HUM ONLY)"},
        {kParamNullLock, 1.0, "NULL LOCK"},
    };
    for (const Case& c : cases) {
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[c.id] = c.v;
        if (c.id == kParamBandwidth || c.id == kParamAdapt) p[kParamBase] = 0.5; // the lock needs a known family from the start
        Host h;
        h.setAll(p);
        const auto out = h.run(m.dirty);
        const auto want = direct(m.dirty, p);
        double q[kNumParams];
        std::memcpy(q, p, sizeof q);
        q[c.id] = base[c.id];
        const auto without = direct(m.dirty, q);
        const double left = db(diffEnergy(out, m.clean, settle) / diffEnergy(m.dirty, m.clean, settle));
        INFO("%-26s host == engine: %s; output moved %.1f dB re the signal; hum+whine left %.1f dB", c.name, same(out, want) ? "yes" : "NO",
             db(diffEnergy(out, without) / diffEnergy(m.dirty, cw::AudioBuffer(2, m.dirty.frames(), kFs))), left);
        CHECK(same(out, want));
        CHECK(diffEnergy(out, without) > 0.0);
    }
}

TEST(hum_plugin_meters_and_screen_report_measured_values) {
    const auto m = makeMaterial(16.0);
    Host h;
    h.set(kParamDepth, 1.0);
    h.set(kParamWhine, normFromWhineHz(kWhineHz));
    (void)h.run(m.dirty);
    double xPk = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : m.dirty.channel(c)) xPk = std::max(xPk, std::abs(v));
    const double inDb = h.outputs[kOutInputDb] * 60.0 - 60.0;
    const double remDb = h.outputs[kOutRemovedDb] * 60.0 - 60.0;
    const int locked = static_cast<int>(std::lround(h.outputs[kOutLocked] * kMaxHarm));
    const double whDb = h.outputs[kOutWhineDb] * 90.0 - 90.0;
    INFO("reported: input peak %.1f dBFS (file peak %.1f, held meter decays), removed %.1f dB re input, %d lines locked, whine %.1f dB RMS (injected: -60 dBFS peak = -63.0 dB RMS)",
         inDb, 20.0 * std::log10(xPk), remDb, locked, whDb);
    CHECK(inDb <= 20.0 * std::log10(xPk) + 0.1 && inDb > 20.0 * std::log10(xPk) - 12.0);
    CHECK(remDb > -40.0 && remDb < -10.0);
    CHECK(locked >= 2);
    CHECK(std::abs(whDb + 63.0) < 2.0);

    std::vector<float> disp(kDisplayFloats);
    h.proc->makeDisplay(disp.data());
    const float* t = disp.data() + 2 * kDisplayBands + 2 * kMaxHarm;
    const auto band = [](double hz) {
        return static_cast<int>(std::floor(std::log(hz / kDisplayLoHz) / std::log(kDisplayHiHz / kDisplayLoHz) * kDisplayBands));
    };
    const int b60 = band(60.0), bW = band(kWhineHz);
    const float in60 = disp[static_cast<std::size_t>(b60)], out60 = disp[static_cast<std::size_t>(kDisplayBands + b60)];
    const float inW = disp[static_cast<std::size_t>(bW)], outW = disp[static_cast<std::size_t>(kDisplayBands + bW)];
    INFO("screen: fundamental %.3f Hz, %d locked; 60 Hz line in %.1f / out %.1f dBFS; whine in %.1f / out %.1f dBFS", t[0],
         static_cast<int>(t[4]), in60, out60, inW, outW);
    CHECK(std::abs(t[0] - 60.0f) < 0.1f);
    CHECK(out60 < in60 - 10.0f);
    CHECK(outW < inW - 10.0f);
    CHECK(std::abs(t[1] - static_cast<float>(kWhineHz)) < 5.0f);
}

TEST(hum_plugin_state_round_trip) {
    Host a;
    a.set(kParamDepth, 0.8);
    a.set(kParamHarmonics, 4.0 / 15.0);
    a.set(kParamBase, 0.5);
    a.set(kParamDecay, 0.3);
    a.set(kParamWhine, normFromWhineHz(kWhineHz));
    (void)a.run(cw::AudioBuffer(2, kBlock, kFs));
    auto* stream = new MemoryStream();
    CHECK(a.proc->getState(stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(stream) == kResultOk);
    stream->release();
    b.stop();
    b.start();
    const auto m = makeMaterial(4.0);
    double p[kNumParams];
    for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
    p[kParamDepth] = 0.8;
    p[kParamHarmonics] = 4.0 / 15.0;
    p[kParamBase] = 0.5;
    p[kParamDecay] = 0.3;
    p[kParamWhine] = normFromWhineHz(kWhineHz);
    const bool ok = same(b.run(m.dirty), direct(m.dirty, p));
    INFO("restored project: output == engine with the saved settings: %s", ok ? "yes" : "NO");
    CHECK(ok);
}
