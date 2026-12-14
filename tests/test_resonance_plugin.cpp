// HEM Resonance Guard - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every control is compared with the engine run directly with the same settings (so the host value really
// reaches the DSP), and must move the output.
#include "ResonanceProcessor.h"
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
using namespace hem::res;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

struct Host {
    ResonanceProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs;
    Host() {
        proc = new ResonanceProcessor();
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
cw::AudioBuffer direct(const cw::AudioBuffer& in, const Settings& s, int lookahead, bool listen, bool bypass) { // lookahead = half-window
    ResonanceCore core;
    core.prepare(kFs, 2, lookahead);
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


cw::AudioBuffer whistleMix() {
    auto mix = cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 8.0, 2026);
    cw::lab::addInto(mix, cw::lab::makeWhistle(mix, 3150.0, -14.0, 2.0, 4.0));
    return f32(mix);
}

cw::AudioBuffer delayed(const cw::AudioBuffer& x, std::size_t d) {
    cw::AudioBuffer y(x.channels(), x.frames(), x.sampleRate());
    for (int c = 0; c < x.channels(); ++c)
        for (std::size_t i = d; i < x.frames(); ++i) y.channel(c)[i] = x.channel(c)[i - d];
    return y;
}
} // namespace

TEST(res_plugin_default_load_and_bypass_are_the_delayed_input) {
    const auto x = whistleMix();
    Host h;
    const auto lat = h.proc->getLatencySamples();
    INFO("reported latency %u samples (%.1f ms), tail %u", lat, 1000.0 * lat / kFs, h.proc->getTailSamples());
    CHECK(lat == 2047u + 12u * 512u);
    const auto ref = delayed(x, lat);
    const auto out = h.run(x);
    INFO("default load (DEPTH 0 %%): output %s the input delayed by the latency", same(out, ref) ? "is bit for bit" : "DIFFERS from");
    CHECK(same(out, ref));
    h.stop();
    h.start();
    h.set(kParamDepth, 1.0);
    h.set(kParamBypass, 1.0);
    const auto byp = h.run(x);
    INFO("bypass with DEPTH 100 %%: %s", same(byp, ref) ? "bit for bit the delayed input" : "DIFFERS");
    CHECK(same(byp, ref));
}

TEST(res_plugin_every_control_reaches_the_engine) {
    const auto x = whistleMix();
    double base[kNumParams];
    for (int i = 0; i < kNumParams; ++i) base[i] = kDefaults[i];
    base[kParamDepth] = 1.0;
    const auto refOut = direct(x, settingsFromNorm(base), 12, false, false);
    struct Case { ParamID id; double v; const char* name; };
    const Case cases[] = {
        {kParamDepth, 0.6, "DEPTH 60 %"},
        {kParamThreshold, (12.0 - kThrMinDb) / (kThrMaxDb - kThrMinDb), "THRESHOLD 12 dB"},
        {kParamSensitivity, 0.0, "SENSITIVITY 0 %"},
        {kParamBand, 0.75, "BAND SELECT HIGH"},
        {kParamBand, 1.0, "BAND SELECT WIDE"},
        {kParamSharpness, 1.0, "SHARPNESS BROAD"},
        {kParamRecovery, 0.0, "RECOVERY FAST"},
        {kParamBudget, 0.0, "BUDGET LIMIT 0.5 dB"},
        {kParamLock, 1.0, "LOCK"},
        {kParamHear, 1.0, "HEAR / MONITOR"},
    };
    for (const Case& c : cases) {
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), base[i]);
        h.set(c.id, c.v);
        const auto out = h.run(x);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[c.id] = c.v;
        const auto want = direct(x, settingsFromNorm(p), 12, p[kParamHear] > 0.5, false);
        const double moved = db(diffEnergy(out, refOut) / energy(x));
        INFO("%-22s host == engine: %s; output moved %.1f dB re the signal", c.name, same(out, want) ? "yes" : "NO", moved);
        CHECK(same(out, want));
        CHECK(diffEnergy(out, refOut) > 0.0);
    }
}

TEST(res_plugin_detection_changes_the_latency_on_restart) {
    const auto x = whistleMix();
    for (double det : {0.0, 1.0}) {
        Host h;
        h.set(kParamDepth, 1.0);
        h.set(kParamDetection, det);
        (void)h.run(cw::AudioBuffer(2, kBlock, kFs)); // the host sends the value ...
        h.stop();                                     // ... then restarts after restartComponent(kLatencyChanged)
        h.start();
        const auto lat = h.proc->getLatencySamples();
        double p[kNumParams];
        for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
        p[kParamDepth] = 1.0;
        p[kParamDetection] = det;
        const int hw = halfWindowFromNorm(det);
        const auto out = h.run(x);
        const bool ok = same(out, direct(x, settingsFromNorm(p), hw, false, false));
        INFO("DETECTION %s: latency %u samples (%.1f ms); host == engine: %s", det > 0.5 ? "SMOOTH" : "FAST", lat, 1000.0 * lat / kFs, ok ? "yes" : "NO");
        CHECK(lat == 2047u + static_cast<uint32>(hw) * 512u);
        CHECK(ok);
    }
}

TEST(res_plugin_meters_report_measured_values) {
    const auto x = whistleMix();
    Host h;
    h.set(kParamDepth, 1.0);
    std::vector<double> gr, in, bud, cnt;
    for (std::size_t p = 0; p + 4800 <= x.frames(); p += 4800) {
        cw::AudioBuffer part(2, 4800, kFs);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < 4800; ++i) part.channel(c)[i] = x.channel(c)[p + i];
        (void)h.run(part);
        gr.push_back(h.outputs[kOutGrDb] * kMaxCutDb);
        in.push_back(h.outputs[kOutInputDb] * 60.0 - 60.0);
        bud.push_back(h.outputs[kOutBudgetUsed]);
        cnt.push_back(h.outputs[kOutCount] * 32.0);
    }
    const double grMax = *std::max_element(gr.begin(), gr.end());
    const double inMax = *std::max_element(in.begin(), in.end());
    const double budMax = *std::max_element(bud.begin(), bud.end());
    const double cntMax = *std::max_element(cnt.begin(), cnt.end());
    double xPk = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : x.channel(c)) xPk = std::max(xPk, std::abs(v));
    INFO("reported: input peak up to %.1f dBFS (file peak %.1f), deepest notch %.1f dB, budget used %.0f %%, up to %.0f notch(es)", inMax,
         20.0 * std::log10(xPk), grMax, budMax * 100.0, cntMax);
    // the meter is a peak hold falling 20 dB/s, read here only every 100 ms: it can read up to 2 dB under the true peak
    CHECK(inMax <= 20.0 * std::log10(xPk) + 0.1 && inMax > 20.0 * std::log10(xPk) - 2.0);
    CHECK(grMax > 3.0 && grMax <= 12.0 + 1e-6);
    CHECK(budMax > 0.0 && budMax <= 1.0001);
    CHECK(cntMax >= 1.0);
    Host z;
    (void)z.run(x);
    INFO("default load: GR %.2f dB, count %.0f", z.outputs[kOutGrDb] * kMaxCutDb, z.outputs[kOutCount] * 32.0);
    CHECK(z.outputs[kOutGrDb] == 0.0);
    CHECK(z.outputs[kOutCount] == 0.0);
}

TEST(res_plugin_state_round_trip) {
    Host a;
    a.set(kParamDepth, 0.7);
    a.set(kParamThreshold, 0.3);
    a.set(kParamSharpness, 0.8);
    a.set(kParamDetection, 0.0);
    (void)a.run(cw::AudioBuffer(2, kBlock, kFs));
    auto* stream = new MemoryStream();
    CHECK(a.proc->getState(stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(stream) == kResultOk);
    stream->release();
    b.stop();
    b.start();
    const auto x = whistleMix();
    double p[kNumParams];
    for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
    p[kParamDepth] = 0.7;
    p[kParamThreshold] = 0.3;
    p[kParamSharpness] = 0.8;
    p[kParamDetection] = 0.0;
    const bool ok = same(b.run(x), direct(x, settingsFromNorm(p), 6, false, false));
    INFO("restored project: latency %u samples, output == engine with the saved settings: %s", b.proc->getLatencySamples(), ok ? "yes" : "NO");
    CHECK(ok);
    CHECK(b.proc->getLatencySamples() == 2047u + 6u * 512u);
}
