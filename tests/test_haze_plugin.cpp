// HEM Haze Clean - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every control is compared with the engine run directly with the same settings (so the host value really
// reaches the DSP), and must move the output.
#include "HazeProcessor.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"
#include "core/lab/SpectralDefects.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <cmath>
#include <cstring>
#include <map>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::haze;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

struct Host {
    HazeProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs;
    Host() {
        proc = new HazeProcessor();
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

cw::AudioBuffer f32(const cw::AudioBuffer& b) {
    cw::AudioBuffer r = b;
    for (int c = 0; c < r.channels(); ++c)
        for (auto& v : r.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return r;
}

// The engine alone, same block size, same settings: what the processor must produce.
cw::AudioBuffer direct(const cw::AudioBuffer& in, const Settings& s, bool listen, bool bypass) {
    HazeCore core;
    core.prepare(kFs, 2);
    cw::AudioBuffer out(2, in.frames(), kFs);
    std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    for (std::size_t p = 0; p < in.frames(); p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.frames() - p));
        for (int i = 0; i < f; ++i) {
            l[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(0)[p + static_cast<std::size_t>(i)]);
            r[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(1)[p + static_cast<std::size_t>(i)]);
        }
        const float* ins[2] = {l.data(), r.data()};
        float* outs[2] = {ol.data(), orr.data()};
        core.process(ins, outs, 2, f, s, listen, bypass);
        for (int i = 0; i < f; ++i) {
            out.channel(0)[p + static_cast<std::size_t>(i)] = ol[static_cast<std::size_t>(i)];
            out.channel(1)[p + static_cast<std::size_t>(i)] = orr[static_cast<std::size_t>(i)];
        }
    }
    return out;
}

bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}

double energy(const cw::AudioBuffer& a) {
    double e = 0.0;
    for (int c = 0; c < a.channels(); ++c)
        for (double v : a.channel(c)) e += v * v;
    return e;
}
double diffEnergy(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    double e = 0.0;
    for (int c = 0; c < a.channels(); ++c)
        for (std::size_t i = 0; i < a.frames(); ++i) {
            const double d = a.channel(c)[i] - b.channel(c)[i];
            e += d * d;
        }
    return e;
}


cw::AudioBuffer hazyVoice() {
    const auto clean = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 8.0, 2026);
    auto d = clean;
    cw::lab::addInto(d, cw::lab::makeHaze(clean, -24.0, 11));
    cw::lab::addInto(d, cw::lab::makeShimmer(clean, -24.0, 12));
    return f32(d);
}

cw::AudioBuffer delayed(const cw::AudioBuffer& x, std::size_t d) {
    cw::AudioBuffer y(x.channels(), x.frames(), x.sampleRate());
    for (int c = 0; c < x.channels(); ++c)
        for (std::size_t i = d; i < x.frames(); ++i) y.channel(c)[i] = x.channel(c)[i - d];
    return y;
}
} // namespace

TEST(haze_plugin_default_load_bypass_and_mix0_are_the_delayed_input) {
    const auto x = hazyVoice();
    Host h;
    const auto lat = h.proc->getLatencySamples();
    INFO("reported latency %u samples (%.1f ms), tail %u", lat, 1000.0 * lat / kFs, h.proc->getTailSamples());
    CHECK(lat == 2047u + 10u * 512u);
    const auto ref = delayed(x, lat);
    const auto out = h.run(x);
    INFO("default load (HAZE DEPTH 0 %%): output %s the input delayed by the latency", same(out, ref) ? "is bit for bit" : "DIFFERS from");
    CHECK(same(out, ref));
    h.stop();
    h.start();
    h.set(kParamDepth, 1.0);
    h.set(kParamBypass, 1.0);
    const auto byp = h.run(x);
    INFO("bypass with HAZE DEPTH 100 %%: %s", same(byp, ref) ? "bit for bit the delayed input" : "DIFFERS");
    CHECK(same(byp, ref));
    h.stop();
    h.start();
    h.set(kParamBypass, 0.0);
    h.set(kParamMix, 0.0);
    const auto m0 = h.run(x);
    INFO("MIX 0 %% with HAZE DEPTH 100 %%: %s", same(m0, ref) ? "bit for bit the delayed input" : "DIFFERS");
    CHECK(same(m0, ref));
}

TEST(haze_plugin_every_control_reaches_the_engine) {
    const auto x = hazyVoice();
    double base[kNumParams];
    for (int i = 0; i < kNumParams; ++i) base[i] = kDefaults[i];
    base[kParamDepth] = 1.0;
    const auto refOut = direct(x, settingsFromNorm(base), false, false);
    struct Case { ParamID id; double v; const char* name; };
    const Case cases[] = {
        {kParamDepth, 0.51, "HAZE DEPTH 51 %"},
        {kParamThreshold, 1.0, "THRESHOLD +6 dB"},
        {kParamThreshold, 0.0, "THRESHOLD -6 dB"},
        {kParamFocus, normFromFocusHz(10000.0), "HF FOCUS 10 kHz"},
        {kParamTransient, 1.0, "TRANSIENT PRESERVE 100 %"},
        {kParamTransient, 0.0, "TRANSIENT PRESERVE 0 %"},
        {kParamSmoothing, 0.0, "SMOOTHING FAST"},
        {kParamSmoothing, 1.0, "SMOOTHING DEEP"},
        {kParamMix, 0.5, "MIX 50 %"},
        {kParamMode, 0.0, "MODE MANUAL"},
        {kParamAutoClean, 1.0, "AUTO CLEAN (3 dB)"},
        {kParamListen, 1.0, "LISTEN"},
    };
    for (const Case& c : cases) {
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), base[i]);
        h.set(c.id, c.v);
        const auto out = h.run(x);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[c.id] = c.v;
        const auto want = direct(x, settingsFromNorm(p), p[kParamListen] > 0.5, false);
        const double moved = db(diffEnergy(out, refOut) / energy(x));
        INFO("%-26s host == engine: %s; output moved %.1f dB re the signal", c.name, same(out, want) ? "yes" : "NO", moved);
        CHECK(same(out, want));
        CHECK(diffEnergy(out, refOut) > 0.0);
    }
    // BUDGET LIMIT acts through AUTO CLEAN: with it lit, 0.5 dB must differ from 3 dB
    {
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), base[i]);
        h.set(kParamAutoClean, 1.0);
        h.set(kParamBudget, 0.0);
        const auto out = h.run(x);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[kParamAutoClean] = 1.0;
        p[kParamBudget] = 0.0;
        const auto want = direct(x, settingsFromNorm(p), false, false);
        p[kParamBudget] = 1.0;
        const auto at3 = direct(x, settingsFromNorm(p), false, false);
        INFO("BUDGET LIMIT 0.5 dB (AUTO CLEAN) host == engine: %s; moved %.1f dB re 3 dB", same(out, want) ? "yes" : "NO",
             db(diffEnergy(out, at3) / energy(x)));
        CHECK(same(out, want));
        CHECK(diffEnergy(out, at3) > 0.0);
    }
}

TEST(haze_plugin_meters_report_measured_values) {
    const auto x = hazyVoice();
    Host h;
    h.set(kParamDepth, 1.0);
    h.set(kParamAutoClean, 1.0);
    std::vector<double> red, in, bud, shim;
    for (std::size_t p = 0; p + 4800 <= x.frames(); p += 4800) {
        cw::AudioBuffer part(2, 4800, kFs);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < 4800; ++i) part.channel(c)[i] = x.channel(c)[p + i];
        (void)h.run(part);
        red.push_back(h.outputs[kOutReductionDb] * kMaxRedDb);
        in.push_back(h.outputs[kOutInputDb] * 60.0 - 60.0);
        bud.push_back(h.outputs[kOutBudgetUsed]);
        shim.push_back(h.outputs[kOutShimmer]);
    }
    const double redMax = *std::max_element(red.begin(), red.end());
    const double inMax = *std::max_element(in.begin(), in.end());
    const double budMax = *std::max_element(bud.begin(), bud.end());
    const double shimMax = *std::max_element(shim.begin(), shim.end());
    double xPk = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : x.channel(c)) xPk = std::max(xPk, std::abs(v));
    INFO("reported: input peak up to %.1f dBFS (file peak %.1f), haze reduction up to %.1f dB, budget used %.0f %%, shimmer index up to %.2f",
         inMax, 20.0 * std::log10(xPk), redMax, budMax * 100.0, shimMax);
    // the meter is a peak hold falling 20 dB/s, read here only every 100 ms: it can read up to 2 dB under the true peak
    CHECK(inMax <= 20.0 * std::log10(xPk) + 0.1 && inMax > 20.0 * std::log10(xPk) - 2.0);
    CHECK(redMax > 0.5 && redMax <= kMaxRedDb + 1e-6);
    CHECK(budMax > 0.0 && budMax <= 1.0001);
    CHECK(shimMax > 0.0 && shimMax <= 1.0);
    Host z;
    (void)z.run(x);
    INFO("default load: reduction %.2f dB, budget %.2f, shimmer %.2f", z.outputs[kOutReductionDb] * kMaxRedDb, z.outputs[kOutBudgetUsed],
         z.outputs[kOutShimmer]);
    CHECK(z.outputs[kOutReductionDb] == 0.0);
    CHECK(z.outputs[kOutBudgetUsed] == 0.0);
    CHECK(z.outputs[kOutShimmer] == 0.0);
}

TEST(haze_plugin_state_round_trip) {
    Host a;
    a.set(kParamDepth, 0.7);
    a.set(kParamThreshold, 0.3);
    a.set(kParamFocus, 0.6);
    a.set(kParamSmoothing, 1.0);
    a.set(kParamMode, 0.0);
    (void)a.run(cw::AudioBuffer(2, kBlock, kFs));
    auto* stream = new MemoryStream();
    CHECK(a.proc->getState(stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(stream) == kResultOk);
    stream->release();
    b.stop();
    b.start();
    const auto x = hazyVoice();
    double p[kNumParams];
    for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
    p[kParamDepth] = 0.7;
    p[kParamThreshold] = 0.3;
    p[kParamFocus] = 0.6;
    p[kParamSmoothing] = 1.0;
    p[kParamMode] = 0.0;
    const bool ok = same(b.run(x), direct(x, settingsFromNorm(p), false, false));
    INFO("restored project: output == engine with the saved settings: %s", ok ? "yes" : "NO");
    CHECK(ok);
}
