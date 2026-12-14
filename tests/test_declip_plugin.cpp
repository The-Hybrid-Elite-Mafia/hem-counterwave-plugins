// HEM Declip Live - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every control is compared with the engine run directly with the same settings (so the host value really
// reaches the DSP), and must move the output.
#include "DeclipProcessor.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <cmath>
#include <cstring>
#include <map>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::declip;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

struct Host {
    DeclipProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs;
    Host() {
        proc = new DeclipProcessor();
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
    DeclipCore core;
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


// lab voice scaled so the clip level lands at 0.99 full scale, hard-clipped 6 dB under its peak (the app's declip test)
cw::AudioBuffer clippedVoice() {
    auto c = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 4.0, 93);
    double peak = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (double v : c.channel(ch)) peak = std::max(peak, std::fabs(v));
    const double g = 0.99 / (peak * std::pow(10.0, -6.0 / 20.0));
    for (int ch = 0; ch < 2; ++ch)
        for (auto& v : c.channel(ch)) v *= g;
    c = f32(c);
    const double t = static_cast<double>(0.99f);
    for (int ch = 0; ch < 2; ++ch)
        for (auto& v : c.channel(ch)) v = std::clamp(v, -t, t);
    return c;
}

cw::AudioBuffer delayed(const cw::AudioBuffer& x, std::size_t d) {
    cw::AudioBuffer y(x.channels(), x.frames(), x.sampleRate());
    for (int c = 0; c < x.channels(); ++c)
        for (std::size_t i = d; i < x.frames(); ++i) y.channel(c)[i] = x.channel(c)[i - d];
    return y;
}
} // namespace

TEST(declip_plugin_default_load_and_bypass_are_the_delayed_input) {
    const auto x = clippedVoice();
    Host h;
    const auto lat = h.proc->getLatencySamples();
    INFO("reported latency %u samples (%.2f ms), tail %u", lat, 1000.0 * lat / kFs, h.proc->getTailSamples());
    CHECK(lat == 96u + 512u + 1u);
    const auto ref = delayed(x, lat);
    const auto out = h.run(x);
    INFO("default load (DRY / WET 0 %%): output %s the input delayed by the latency", same(out, ref) ? "is bit for bit" : "DIFFERS from");
    CHECK(same(out, ref));
    h.stop();
    h.start();
    h.set(kParamMix, 1.0);
    h.set(kParamBypass, 1.0);
    const auto byp = h.run(x);
    INFO("bypass with DRY / WET 100 %%: %s", same(byp, ref) ? "bit for bit the delayed input" : "DIFFERS");
    CHECK(same(byp, ref));
}

TEST(declip_plugin_every_control_reaches_the_engine) {
    const auto x = clippedVoice();
    double base[kNumParams];
    for (int i = 0; i < kNumParams; ++i) base[i] = kDefaults[i];
    base[kParamMix] = 1.0;
    const auto refOut = direct(x, settingsFromNorm(base), false, false);
    struct Case { ParamID id; double v; const char* name; };
    const Case cases[] = {
        {kParamMix, 0.5, "DRY / WET 50 %"},
        {kParamAuto, 0.0, "AUTO THRESH off (0 dBFS)"},
        {kParamCurve, 0.0, "REPAIR CURVE SOFT"},
        {kParamCurve, 0.5, "REPAIR CURVE LINEAR"},
        {kParamPunch, 0.3, "PUNCH / TRANSIENT 30 %"},
        {kParamHf, 0.0, "HF RESTORE 0"},
        {kParamHf, 1.0, "HF RESTORE 10"},
        {kParamTrim, 0.25, "OUTPUT TRIM -6 dB"},
        {kParamBudget, 0.0, "BUDGET LIMIT 0.5 dB"},
        {kParamLock, 1.0, "PEAK LOCK"},
        {kParamDelta, 1.0, "DELTA LISTEN"},
    };
    for (const Case& c : cases) {
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), base[i]);
        h.set(c.id, c.v);
        const auto out = h.run(x);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[c.id] = c.v;
        const auto want = direct(x, settingsFromNorm(p), p[kParamDelta] > 0.5, false);
        const double moved = db(diffEnergy(out, refOut) / energy(x));
        INFO("%-26s host == engine: %s; output moved %.1f dB re the signal", c.name, same(out, want) ? "yes" : "NO", moved);
        CHECK(same(out, want));
        CHECK(diffEnergy(out, refOut) > 0.0);
    }
    // CLIP THRESHOLD acts with AUTO THRESH off: -6 dBFS must differ from 0 dBFS
    {
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), base[i]);
        h.set(kParamAuto, 0.0);
        h.set(kParamThreshold, 0.5);
        const auto out = h.run(x);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[kParamAuto] = 0.0;
        p[kParamThreshold] = 0.5;
        const auto want = direct(x, settingsFromNorm(p), false, false);
        p[kParamThreshold] = 1.0;
        const auto at0 = direct(x, settingsFromNorm(p), false, false);
        INFO("CLIP THRESHOLD -6 dBFS (AUTO off) host == engine: %s; moved %.1f dB re 0 dBFS", same(out, want) ? "yes" : "NO",
             db(diffEnergy(out, at0) / energy(x)));
        CHECK(same(out, want));
        CHECK(diffEnergy(out, at0) > 0.0);
    }
}

TEST(declip_plugin_meters_report_measured_values) {
    const auto x = clippedVoice();
    Host h;
    h.set(kParamMix, 1.0);
    std::vector<double> in, rep, outPk, bud;
    for (std::size_t p = 0; p + 4800 <= x.frames(); p += 4800) {
        cw::AudioBuffer part(2, 4800, kFs);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < 4800; ++i) part.channel(c)[i] = x.channel(c)[p + i];
        (void)h.run(part);
        in.push_back(h.outputs[kOutInputDb] * kMeterSpanDb + kMeterFloorDb);
        rep.push_back(h.outputs[kOutRepairDb] * kMaxRepairDb);
        outPk.push_back(h.outputs[kOutOutputDb] * kMeterSpanDb + kMeterFloorDb);
        bud.push_back(h.outputs[kOutBudgetUsed]);
    }
    const double inMax = *std::max_element(in.begin(), in.end());
    const double repMax = *std::max_element(rep.begin(), rep.end());
    const double outMax = *std::max_element(outPk.begin(), outPk.end());
    const double budMax = *std::max_element(bud.begin(), bud.end());
    double xPk = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : x.channel(c)) xPk = std::max(xPk, std::abs(v));
    INFO("reported: input peak up to %.2f dBFS (file peak %.2f), rebuilt peaks up to +%.1f dB over the level, output peak up to %+.1f dBFS, budget used %.0f %%",
         inMax, 20.0 * std::log10(xPk), repMax, outMax, budMax * 100.0);
    CHECK(std::abs(inMax - 20.0 * std::log10(xPk)) < 0.1);
    CHECK(repMax > 3.0 && repMax <= kMaxRepairDb + 1e-6);
    CHECK(outMax > 0.0);
    CHECK(budMax > 0.0 && budMax <= 1.0001);
    Host z;
    (void)z.run(x);
    INFO("default load: repair %.2f dB, budget %.2f", z.outputs[kOutRepairDb] * kMaxRepairDb, z.outputs[kOutBudgetUsed]);
    CHECK(z.outputs[kOutRepairDb] == 0.0);
    CHECK(z.outputs[kOutBudgetUsed] == 0.0);
}

TEST(declip_plugin_state_round_trip) {
    Host a;
    a.set(kParamMix, 0.7);
    a.set(kParamPunch, 0.4);
    a.set(kParamHf, 0.3);
    a.set(kParamCurve, 0.5);
    a.set(kParamTrim, 0.4);
    (void)a.run(cw::AudioBuffer(2, kBlock, kFs));
    auto* stream = new MemoryStream();
    CHECK(a.proc->getState(stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(stream) == kResultOk);
    stream->release();
    b.stop();
    b.start();
    const auto x = clippedVoice();
    double p[kNumParams];
    for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
    p[kParamMix] = 0.7;
    p[kParamPunch] = 0.4;
    p[kParamHf] = 0.3;
    p[kParamCurve] = 0.5;
    p[kParamTrim] = 0.4;
    const bool ok = same(b.run(x), direct(x, settingsFromNorm(p), false, false));
    INFO("restored project: output == engine with the saved settings: %s", ok ? "yes" : "NO");
    CHECK(ok);
}
