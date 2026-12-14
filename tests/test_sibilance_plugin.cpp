// HEM Sibilance Zero - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every control is compared with the engine run directly with the same settings (so the host value really
// reaches the DSP), and must move the output.
#include "SibilanceProcessor.h"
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
using namespace hem::sib;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

struct Host {
    SibilanceProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs;
    Host() {
        proc = new SibilanceProcessor();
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
cw::AudioBuffer direct(const cw::AudioBuffer& in, const Settings& s, int lookahead, bool listen, bool bypass) {
    SibilanceCore core;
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

cw::AudioBuffer labVoice() {
    auto voice = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 8.0, 2026);
    auto sib = cw::lab::makeSibilance(voice, -6.0, 21, nullptr);
    cw::lab::addInto(voice, sib);
    return f32(voice);
}

// Delays a buffer by d samples (zeros first), as the plugin's dry path does.
cw::AudioBuffer delayed(const cw::AudioBuffer& x, std::size_t d) {
    cw::AudioBuffer y(x.channels(), x.frames(), x.sampleRate());
    for (int c = 0; c < x.channels(); ++c)
        for (std::size_t i = d; i < x.frames(); ++i) y.channel(c)[i] = x.channel(c)[i - d];
    return y;
}
} // namespace

TEST(sib_plugin_default_load_and_bypass_are_the_delayed_input) {
    const auto x = labVoice();
    Host h;
    const auto lat = h.proc->getLatencySamples();
    INFO("reported latency %u samples (%.1f ms), tail %u", lat, 1000.0 * lat / kFs, h.proc->getTailSamples());
    CHECK(lat == 2047u + 6u * 512u);
    const auto ref = delayed(x, lat);
    const auto out = h.run(x);
    INFO("default load: output %s the input delayed by the latency", same(out, ref) ? "is bit for bit" : "DIFFERS from");
    CHECK(same(out, ref));
    h.stop();
    h.start();
    h.set(kParamRange, 1.0);
    h.set(kParamBypass, 1.0);
    const auto byp = h.run(x);
    INFO("bypass with RANGE 15 dB: %s", same(byp, ref) ? "bit for bit the delayed input" : "DIFFERS");
    CHECK(same(byp, ref));
}

TEST(sib_plugin_every_control_reaches_the_engine) {
    const auto x = labVoice();
    double base[kNumParams];
    for (int i = 0; i < kNumParams; ++i) base[i] = kDefaults[i];
    base[kParamRange] = 6.0 / kRangeMaxDb;
    base[kParamAuto] = 0.0; // budget off so it does not hide the other controls
    const auto refOut = direct(x, settingsFromNorm(base), 6, false, false);
    struct Case { ParamID id; double v; const char* name; };
    const Case cases[] = {
        {kParamRange, 12.0 / kRangeMaxDb, "RANGE 12 dB"},       {kParamThreshold, 2.0 / kThresholdMaxDb, "THRESHOLD 2 dB"},
        {kParamFrequency, 0.7, "FREQUENCY 6.95 kHz"},           {kParamShape, 1.0, "SHAPE shelf"},
        {kParamSpeed, 1.0, "SPEED smooth (0.95)"},              {kParamAuto, 1.0, "AUTO on"},
        {kParamListen, 1.0, "LISTEN on"},
    };
    for (const Case& c : cases) {
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), base[i]);
        h.set(c.id, c.v);
        const auto out = h.run(x);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[c.id] = c.v;
        const auto want = direct(x, settingsFromNorm(p), 6, p[kParamListen] > 0.5, false);
        const double moved = db(diffEnergy(out, refOut) / std::max(diffEnergy(refOut, delayed(x, h.proc->getLatencySamples())), 1e-30));
        INFO("%-22s host == engine: %s; output moved %.1f dB re the base cut", c.name, same(out, want) ? "yes" : "NO", moved);
        CHECK(same(out, want));
        CHECK(diffEnergy(out, refOut) > 0.0);
    }
    // BURST CREDIT needs AUTO on to matter
    {
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[kParamAuto] = 1.0;
        const auto a0 = direct(x, settingsFromNorm(p), 6, false, false);
        p[kParamBurstCredit] = 2.0 / kBurstMaxDb;
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), p[i]);
        const auto out = h.run(x);
        const auto want = direct(x, settingsFromNorm(p), 6, false, false);
        INFO("%-22s host == engine: %s; changed vs credit 0: %s", "BURST CREDIT 2 dB", same(out, want) ? "yes" : "NO",
             diffEnergy(out, a0) > 0.0 ? "yes" : "no");
        CHECK(same(out, want));
        CHECK(diffEnergy(out, a0) > 0.0);
    }
    // BUDGET LIMIT with AUTO on
    {
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        p[kParamAuto] = 1.0;
        const auto a0 = direct(x, settingsFromNorm(p), 6, false, false);
        p[kParamBudget] = 1.0;
        Host h;
        for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), p[i]);
        const auto out = h.run(x);
        INFO("%-22s host == engine: %s; changed vs 2.4 dB: %s", "BUDGET LIMIT 3 dB", same(out, direct(x, settingsFromNorm(p), 6, false, false)) ? "yes" : "NO",
             diffEnergy(out, a0) > 0.0 ? "yes" : "no");
        CHECK(same(out, direct(x, settingsFromNorm(p), 6, false, false)));
        CHECK(diffEnergy(out, a0) > 0.0);
    }
    // VOICE GATE: bursts over a noise floor with no voice
    {
        auto bare = cw::lab::makeSibilance(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 8.0, 2026), -6.0, 21, nullptr);
        std::uint64_t st = 777;
        for (int c = 0; c < 2; ++c)
            for (auto& v : bare.channel(c)) {
                st = st * 6364136223846793005ull + 1442695040888963407ull;
                v += 0.02 * (static_cast<double>(st >> 11) / 9007199254740992.0 - 0.5);
            }
        bare = f32(bare);
        double p[kNumParams];
        std::memcpy(p, base, sizeof p);
        Host on;
        for (int i = 0; i < kNumParams; ++i) on.set(static_cast<ParamID>(i), p[i]);
        const auto oOn = on.run(bare);
        p[kParamVoiceGate] = 0.0;
        Host off;
        for (int i = 0; i < kNumParams; ++i) off.set(static_cast<ParamID>(i), p[i]);
        const auto oOff = off.run(bare);
        const auto dry = delayed(bare, on.proc->getLatencySamples());
        INFO("%-22s no-voice bursts: cut %.1f dB re input with gate on, %.1f dB with it off", "VOICE GATE",
             db(diffEnergy(oOn, dry) / energy(dry)), db(diffEnergy(oOff, dry) / energy(dry)));
        CHECK(diffEnergy(oOff, dry) > diffEnergy(oOn, dry));
    }
}

TEST(sib_plugin_lookahead_changes_the_latency_on_restart) {
    const auto x = labVoice();
    for (int la = 1; la <= 6; ++la) {
        Host h;
        h.set(kParamRange, 6.0 / kRangeMaxDb);
        h.set(kParamLookahead, (la - 1) / 5.0);
        (void)h.run(cw::AudioBuffer(2, kBlock, kFs)); // the host sends the value ...
        h.stop();                                     // ... then restarts after restartComponent(kLatencyChanged)
        h.start();
        const auto lat = h.proc->getLatencySamples();
        double p[kNumParams];
        for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
        p[kParamRange] = 6.0 / kRangeMaxDb;
        p[kParamLookahead] = (la - 1) / 5.0;
        const auto out = h.run(x);
        const bool ok = same(out, direct(x, settingsFromNorm(p), la, false, false));
        INFO("LOOKAHEAD %d frame(s) (%.0f ms): latency %u samples (%.1f ms); host == engine: %s", la, la * 512.0 / 48.0, lat,
             1000.0 * lat / kFs, ok ? "yes" : "NO");
        CHECK(lat == 2047u + static_cast<uint32>(la) * 512u);
        CHECK(ok);
    }
}

TEST(sib_plugin_meters_report_measured_values) {
    const auto x = labVoice();
    Host h;
    h.set(kParamRange, 9.0 / kRangeMaxDb);
    std::vector<double> gr, in, bud;
    for (std::size_t p = 0; p + 4800 <= x.frames(); p += 4800) {
        cw::AudioBuffer part(2, 4800, kFs);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < 4800; ++i) part.channel(c)[i] = x.channel(c)[p + i];
        (void)h.run(part);
        gr.push_back(h.outputs[kOutGrDb] * kRangeMaxDb);
        in.push_back(h.outputs[kOutInputDb] * 60.0 - 60.0);
        bud.push_back(h.outputs[kOutBudgetUsed]);
    }
    const double grMax = *std::max_element(gr.begin(), gr.end());
    const double inMax = *std::max_element(in.begin(), in.end());
    const double budMax = *std::max_element(bud.begin(), bud.end());
    double xPk = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : x.channel(c)) xPk = std::max(xPk, std::abs(v));
    INFO("reported: input peak up to %.1f dBFS (file peak %.1f dBFS), GR up to %.1f dB, budget used up to %.0f %%", inMax,
         20.0 * std::log10(xPk), grMax, budMax * 100.0);
    CHECK(std::abs(inMax - 20.0 * std::log10(xPk)) < 1.0);
    CHECK(grMax > 0.5 && grMax <= 9.0 + 1e-6);
    CHECK(budMax > 0.0 && budMax <= 1.05);
    // RANGE 0: GR meter stays at 0
    Host z;
    (void)z.run(x);
    INFO("default load: GR reported %.2f dB", z.outputs[kOutGrDb] * kRangeMaxDb);
    CHECK(z.outputs[kOutGrDb] == 0.0);
}

TEST(sib_plugin_state_round_trip) {
    Host a;
    a.set(kParamRange, 0.37);
    a.set(kParamThreshold, 0.21);
    a.set(kParamLookahead, 0.4);
    a.set(kParamBurstCredit, 0.5);
    (void)a.run(cw::AudioBuffer(2, kBlock, kFs));
    auto* stream = new MemoryStream();
    CHECK(a.proc->getState(stream) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(stream) == kResultOk);
    stream->release();
    b.stop();
    b.start();
    const auto x = labVoice();
    double p[kNumParams];
    for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
    p[kParamRange] = 0.37;
    p[kParamThreshold] = 0.21;
    p[kParamLookahead] = 0.4;
    p[kParamBurstCredit] = 0.5;
    const auto out = b.run(x);
    const bool ok = same(out, direct(x, settingsFromNorm(p), lookaheadFromNorm(0.4), false, false));
    INFO("restored project: latency %u samples, output == engine with the saved settings: %s", b.proc->getLatencySamples(), ok ? "yes" : "NO");
    CHECK(ok);
    CHECK(b.proc->getLatencySamples() == 2047u + 3u * 512u);
}
