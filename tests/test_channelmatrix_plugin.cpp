// HEM ChannelMatrix - drives the real VST3 processor like a host does, and hosts real VST3 effects in its INSERT slot.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes through IParameterChanges exactly as a DAW sends them.
// The INSERT tests load the HEM GraphicForge and HEM Sibilance Zero bundles built next to this test (real .vst3 files,
// loaded from disk through the VST3 SDK's hosting code, like any third-party effect).
#include "ChannelMatrixProcessor.h"
#include "ChannelMatrixText.h"
#include "tests/TestHarness.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <random>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::cmatrix;

namespace {
constexpr double kFs = 48000.0;
constexpr int kHostBlock = 256;
using Params = std::array<double, kNumParams>;
namespace fs = std::filesystem;

// HEM GraphicForge: OUTPUT is parameter 14 (-18..+18 dB); its class id is in its moduleinfo / factory
constexpr ParamID kGfOutput = 14;
constexpr double kGfMinus6 = (-6.0 + 18.0) / 36.0;

struct Stereo {
    std::vector<float> l, r;
};

// Gaussian noise that is the same on every compiler (std::normal_distribution is not: MSVC and libstdc++ differ,
// so a level-dependent check could pass on one and not the other). mt19937's raw output is fixed by the standard.
struct PortableGauss {
    std::mt19937 rng;
    explicit PortableGauss(unsigned seed) : rng(seed) {}
    double uniform() { return (static_cast<double>(rng()) + 0.5) / 4294967296.0; }
    double operator()(std::mt19937&) {
        const double u1 = uniform(), u2 = uniform();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * 3.14159265358979 * u2);
    }
};

Stereo music(double seconds, double gain = 1.0) {
    std::mt19937 rng(11);
    PortableGauss nd(11);
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    double a = 0.0, b = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        a = 0.9 * a + 0.1 * nd(rng);
        b = 0.9 * b + 0.1 * nd(rng);
        const double t = static_cast<double>(i) / kFs, ph = std::fmod(t, 0.25);
        const double hit = 0.35 * std::exp(-ph * 35.0) * std::sin(2 * 3.14159265 * 60.0 * ph);
        const double pluck = 0.15 * std::exp(-ph * 9.0) * std::sin(2 * 3.14159265 * 660.0 * t);
        const double tone = 0.04 * std::sin(2 * 3.14159265 * 440.0 * t);
        s.l[i] = static_cast<float>(gain * (hit + pluck + 0.12 * a + tone + 0.03 * nd(rng)));
        s.r[i] = static_cast<float>(gain * (hit * 0.9 + pluck * 0.6 + 0.12 * b + tone * 0.8 + 0.03 * nd(rng)));
    }
    return s;
}

// For the GATE controls: every 250 ms a 660 Hz burst (L -8, R -14 dBFS) that opens the gate, then 40 Hz (-14 dBFS:
// only the SC HP keeps the gate shut on it), then 8 kHz (-14 dBFS: only the SC LP keeps it shut), over -50 dBFS hiss.
// Built from sines and the portable noise only, so it is identical on every compiler.
Stereo gateSignal(double seconds) {
    PortableGauss nd(5);
    std::mt19937 unused;
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    const double tw = 2.0 * 3.14159265358979;
    const auto amp = [](double db) { return std::pow(10.0, db / 20.0); };
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kFs, ph = std::fmod(t, 0.25);
        double l = 0.0, r = 0.0;
        if (ph < 0.08) {
            const double w = std::sin(tw * 660.0 * t);
            l = amp(-8.0) * w;
            r = amp(-14.0) * w;
        } else if (ph < 0.16) {
            l = r = amp(-14.0) * std::sin(tw * 40.0 * t);
        } else {
            l = r = amp(-14.0) * std::sin(tw * 8000.0 * t);
        }
        s.l[i] = static_cast<float>(l + amp(-50.0) * nd(unused));
        s.r[i] = static_cast<float>(r + amp(-50.0) * nd(unused));
    }
    return s;
}

Stereo sine(double seconds, double hz, double dbfs) {
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    const double amp = std::pow(10.0, dbfs / 20.0);
    for (std::size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = static_cast<float>(amp * std::sin(2 * 3.14159265358979 * hz * i / kFs));
    return s;
}

FUnknown* hostApp() {
    static IPtr<HostApplication> app = owned(new HostApplication());
    return app.get();
}

std::string bundle(const char* name) { return (fs::path(HEM_VST3_DIR) / name).string(); }

PluginEntry entryFor(const char* bundleName) { // first effect class in the bundle, as the scanner would list it
    std::string report;
    PluginEntry e{bundle(bundleName), {}, {}, {}};
    std::string err;
    auto mod = VST3::Hosting::Module::create(e.path, err);
    if (mod)
        for (const auto& c : mod->getFactory().classInfos())
            if (c.category() == kVstAudioEffectClass) {
                e.uid = c.ID().toString();
                e.name = c.name();
                break;
            }
    return e;
}

struct Host {
    ChannelMatrixProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs, outputsMax;
    bool scConnected = false;
    explicit Host(bool sideChain = false) : scConnected(sideChain) {
        proc = new ChannelMatrixProcessor();
        proc->initialize(hostApp());
        SpeakerArrangement arr[2] = {SpeakerArr::kStereo, SpeakerArr::kStereo};
        SpeakerArrangement st = SpeakerArr::kStereo;
        proc->setBusArrangements(arr, sideChain ? 2 : 1, &st, 1);
        if (sideChain) proc->activateBus(kAudio, kInput, 1, true);
        ProcessSetup setup{kRealtime, kSample32, kHostBlock, kFs};
        proc->setupProcessing(setup);
        proc->setActive(true);
        proc->setProcessing(true);
    }
    ~Host() {
        proc->setProcessing(false);
        proc->setActive(false);
        proc->terminate();
        proc->release();
    }
    void set(ParamID id, double v) { pending[id] = v; }
    void setAll(const Params& p) {
        for (int i = 0; i < kNumParams; ++i) set(static_cast<ParamID>(i), p[static_cast<std::size_t>(i)]);
    }
    Stereo run(const Stereo& in, const Stereo* key = nullptr) {
        const std::size_t n = in.l.size();
        Stereo out{std::vector<float>(n), std::vector<float>(n)};
        std::vector<float> l(kHostBlock), r(kHostBlock), ol(kHostBlock), orr(kHostBlock), kl(kHostBlock), kr(kHostBlock);
        for (std::size_t p = 0; p < n; p += kHostBlock) {
            const int f = static_cast<int>(std::min<std::size_t>(kHostBlock, n - p));
            std::memcpy(l.data(), in.l.data() + p, static_cast<std::size_t>(f) * sizeof(float));
            std::memcpy(r.data(), in.r.data() + p, static_cast<std::size_t>(f) * sizeof(float));
            std::fill(kl.begin(), kl.end(), 0.0f);
            std::fill(kr.begin(), kr.end(), 0.0f);
            if (key) {
                std::memcpy(kl.data(), key->l.data() + p, static_cast<std::size_t>(f) * sizeof(float));
                std::memcpy(kr.data(), key->r.data() + p, static_cast<std::size_t>(f) * sizeof(float));
            }
            float* ins[2] = {l.data(), r.data()};
            float* keys[2] = {kl.data(), kr.data()};
            float* outs[2] = {ol.data(), orr.data()};
            AudioBusBuffers ib[2]{}, ob{};
            ib[0].numChannels = 2;
            ib[0].channelBuffers32 = ins;
            ib[1].numChannels = 2;
            ib[1].channelBuffers32 = keys;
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
            d.numInputs = scConnected ? 2 : 1;
            d.numOutputs = 1;
            d.inputs = ib;
            d.outputs = &ob;
            d.inputParameterChanges = &inChanges;
            d.outputParameterChanges = &outChanges;
            proc->process(d);
            for (int32 i = 0; i < outChanges.getParameterCount(); ++i) {
                auto* q = outChanges.getParameterData(i);
                int32 off = 0;
                ParamValue v = 0;
                if (q && q->getPointCount() > 0 && q->getPoint(q->getPointCount() - 1, off, v) == kResultTrue) {
                    outputs[q->getParameterId()] = v;
                    outputsMax[q->getParameterId()] = std::max(outputsMax[q->getParameterId()], v);
                }
            }
            std::memcpy(out.l.data() + p, ol.data(), static_cast<std::size_t>(f) * sizeof(float));
            std::memcpy(out.r.data() + p, orr.data(), static_cast<std::size_t>(f) * sizeof(float));
        }
        return out;
    }
};

// the engine on its own (with its own copy of the insert plug-in, when given one)
Stereo direct(const Stereo& in, const Params& p, const Stereo* key = nullptr, InsertHook* hook = nullptr) {
    ChannelMatrixEngine core;
    core.prepare(kFs, 2);
    const Settings s = settingsFromNorm(p.data());
    Stereo out{std::vector<float>(in.l.size()), std::vector<float>(in.r.size())};
    for (std::size_t q = 0; q < in.l.size(); q += kHostBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kHostBlock, in.l.size() - q));
        const float* ins[2] = {in.l.data() + q, in.r.data() + q};
        float* outs[2] = {out.l.data() + q, out.r.data() + q};
        if (key) {
            const float* keys[2] = {key->l.data() + q, key->r.data() + q};
            core.process(ins, outs, 2, f, s, keys, 2, hook);
        } else {
            core.process(ins, outs, 2, f, s, nullptr, 0, hook);
        }
    }
    return out;
}

bool same(const Stereo& a, const Stereo& b) {
    return std::memcmp(a.l.data(), b.l.data(), a.l.size() * sizeof(float)) == 0 && std::memcmp(a.r.data(), b.r.data(), a.r.size() * sizeof(float)) == 0;
}
double diffDb(const Stereo& a, const Stereo& ref, std::size_t from = 0, std::size_t lag = 0) { // a vs ref delayed by lag
    double e = 0.0, d = 0.0;
    for (std::size_t i = from + lag; i < a.l.size(); ++i) {
        const double rl = ref.l[i - lag], rr = ref.r[i - lag];
        e += rl * rl + rr * rr;
        d += (a.l[i] - rl) * (a.l[i] - rl) + (a.r[i] - rr) * (a.r[i] - rr);
    }
    return 10.0 * std::log10(std::max(d, 1e-30) / std::max(e, 1e-30));
}
double rmsDb(const Stereo& s, std::size_t from) {
    double e = 0.0;
    for (std::size_t i = from; i < s.l.size(); ++i) e += 0.5 * (static_cast<double>(s.l[i]) * s.l[i] + static_cast<double>(s.r[i]) * s.r[i]);
    return 10.0 * std::log10(std::max(e / static_cast<double>(s.l.size() - from), 1e-30));
}
double peakDb(const Stereo& s) {
    double pk = 0.0;
    for (std::size_t i = 0; i < s.l.size(); ++i) pk = std::max({pk, static_cast<double>(std::abs(s.l[i])), static_cast<double>(std::abs(s.r[i]))});
    return 20.0 * std::log10(std::max(pk, 1e-12));
}

// every module off and the limiter off: the strip is the INSERT alone
Params insertOnly() {
    Params p = defaultParams();
    for (ParamID id : {kParamPreEnable, kParamEqEnable, kParamDualEnable, kParamCompEnable, kParamGateEnable}) p[id] = 0.0;
    p[kParamLimiter] = 0.0;
    return p;
}
} // namespace

TEST(cm_plugin_default_and_bypass) {
    const Stereo x = music(1.5);
    {
        Host h;
        CHECK(h.proc->getLatencySamples() == 0u);
        const Stereo out = h.run(x);
        const Stereo ref = direct(x, defaultParams());
        INFO("default load (Neutral: every dial at 0, empty INSERT): output %s the engine's own result; peak in %.2f dBFS, out %.2f dBFS; latency 0",
             same(out, ref) ? "is bit for bit" : "DIFFERS from", peakDb(x), peakDb(out));
        CHECK(same(out, ref));
        CHECK(peakDb(out) < 0.0);
    }
    {
        Host h;
        h.set(kParamBypass, 1.0);
        const Stereo out = h.run(x);
        INFO("MASTER BYPASS: output %s the input", same(out, x) ? "is bit for bit" : "DIFFERS from");
        CHECK(same(out, x));
    }
}

TEST(cm_plugin_every_control_is_wired) {
    // GraphicForge sits in the INSERT (OUTPUT -6 dB) so the INSERT controls have something to act on
    const PluginEntry gf = entryFor("HEM_GraphicForge.vst3");
    CHECK(!gf.uid.empty());
    const Stereo music1 = music(1.0), gateSig = gateSignal(1.0);
    const Stereo keyLow = sine(1.0, 120.0, -3.0), keyHigh = sine(1.0, 12000.0, -3.0); // KEY LP needs something above 8 kHz
    // the faceplate's painted voicing ("Studio Clean"), not the neutral default: every control has something to act on
    Params base = defaultParams();
    {
        const Snapshot sc = factorySnapshot(kNumFactory - 1);
        for (int i = 0; i < kSnapshotParams; ++i) base[static_cast<std::size_t>(i)] = sc[static_cast<std::size_t>(i)];
    }
    int wired = 0, silent = 0, failures = 0, weakestId = -1;
    double weakest = 0.0;
    for (int id = 0; id < kSnapshotParams; ++id) {
        Params p = base;
        const auto put = [&](ParamID pid, double v) { p[pid] = v; };
        bool expectChange = true, useKey = false;
        // context, where the default leaves a control idle
        if (id == kParamPreSlope || id == kParamPreReso) put(kParamPreHp, normFromPreHp(150.0));
        if (id == kParamPreBump) put(kParamPreHp, normFromPreHp(40.0));
        if (id == kParamLowQ || id == kParamHiQ) put(static_cast<ParamID>(id + 1), 1.0); // the band as a bell
        if (id == kParamLowType || id == kParamLowFreq || id == kParamLowQ) put(kParamLowGain, linNorm(6.0, -18.0, 18.0));
        if (id == kParamB1Freq || id == kParamB1Type || id == kParamB1Out) put(kParamB1Thresh, linNorm(-40.0, -60.0, 0.0));
        if (id == kParamB2Freq || id == kParamB2Type || id == kParamB2Out) put(kParamB2Thresh, linNorm(-50.0, -60.0, 0.0));
        const bool gateParam = id >= kParamGateEnable && id <= kParamGateLink;
        if (gateParam) { // the gate on its own signal: no compressor / dual dynamics changing the levels it sees
            put(kParamCompEnable, 0.0);
            put(kParamDualEnable, 0.0);
            put(kParamGateThresh, linNorm(-20.0, -60.0, 0.0));
            put(kParamGateClose, linNorm(-24.0, -60.0, 0.0));
        }
        if (id == kParamGateHpFreq) put(kParamGateScHp, 1.0);
        if (id == kParamGateLpFreq) put(kParamGateScLp, 1.0);
        if (id == kParamGateScLp) put(kParamGateLpFreq, logNorm(1500.0, 1000.0, 20000.0));
        if (id == kParamGateLink) { // LINK swaps the gate's own SC filters for the compressor's (HP at 1 kHz here)
            put(kParamGateScHp, 0.0);
            put(kParamCompScFreq, logNorm(1000.0, 20.0, 1000.0));
        }
        if (id == kParamInsDryWet) put(kParamInsMix, 0.5);
        if (id == kParamLimiter) { // something for the limiter to catch (GraphicForge takes 6 dB off in this test)
            put(kParamCompEnable, 0.0); // the default compressor and dual dynamics would hold the peaks down
            put(kParamDualEnable, 0.0);
            put(kParamPreEnable, 0.0);  // ... and so would the PRE saturation
            put(kParamInput, normFromFaderDb(12.0));
            put(kParamOutput, normFromFaderDb(12.0));
        }
        if (id == kParamGateClose) put(kParamGateThresh, linNorm(-20.0, -60.0, 0.0));
        if (id == kParamCompScFreq || id == kParamCompScQ) put(kParamCompScType, listNorm(kScBell, 3));
        if (id == kParamInsMix) put(kParamInsDryWet, 1.0);
        if (id == kParamInsScExt || id == kParamKeySource || id == kParamKeyChannel || id == kParamKeyHp || id == kParamKeyLp) useKey = true;
        if (id == kParamKeyChannel || id == kParamKeyHp || id == kParamKeyLp) put(kParamKeySource, 1.0);
        if (id == kParamInsScExt) expectChange = false; // GraphicForge has no side-chain input: MAIN / EXT changes nothing
        if (id == kParamVuSource || id == kParamVuCal) expectChange = false; // only what the VU shows
        if (id == kParamMonitor || id == kParamWidth) put(kParamPreMode, 0.0);
        const double v0 = p[static_cast<std::size_t>(id)];
        double v = v0 < 0.5 ? 0.9 : 0.1;
        if (id == kParamOrder) v = listNorm(indexFromOrder({kModGate, kModInsert, kModComp, kModDual, kModEq, kModPre}), kNumOrders);
        if (id == kParamGateClose) v = linNorm(-14.0, -60.0, 0.0);
        if (id == kParamInsMix) v = 0.5;
        put(static_cast<ParamID>(id), v);
        Params without = p;
        without[static_cast<std::size_t>(id)] = v0;
        const Stereo& x = gateParam ? gateSig : music1;
        const Stereo& key = id == kParamKeyLp ? keyHigh : keyLow;
        Host h(useKey);
        h.setAll(p);
        std::string err;
        CHECK(h.proc->loadInsert(gf, err));
        h.proc->insert()->handleEdit(kGfOutput, kGfMinus6);
        const Stereo out = h.run(x, useKey ? &key : nullptr);
        const auto refRun = [&](const Params& pp) {
            std::string e2;
            auto hook = HostedInsert::load(gf, kFs, e2);
            hook->handleEdit(kGfOutput, kGfMinus6);
            return direct(x, pp, useKey ? &key : nullptr, hook.get());
        };
        const Stereo ref = refRun(p), before = refRun(without);
        const double change = diffDb(out, before);
        const bool ok = same(out, ref) && (expectChange ? change > -60.0 : change < -200.0);
        if (expectChange && (weakestId < 0 || change < weakest)) {
            weakest = change;
            weakestId = id;
        }
        if (!ok) {
            ++failures;
            INFO("param %d (%s): host == engine %s, change %.1f dB (%s)", id, paramText(static_cast<std::uint32_t>(id)).title, same(out, ref) ? "yes" : "NO",
                 change, expectChange ? "should change" : "should be silent");
        }
        (expectChange ? wired : silent)++;
    }
    INFO("%d sound controls moved through the host with GraphicForge in the INSERT: %d change the sound and match the engine exactly, "
         "%d display-only / no-op proved silent; %d failed",
         kSnapshotParams, wired, silent, failures);
    INFO("smallest change of a sound control: %.1f dB (%s); the pass line is -60 dB", weakest, paramText(static_cast<std::uint32_t>(weakestId)).title);
    CHECK(failures == 0);
}

TEST(cm_plugin_insert_runs_a_real_vst3) {
    const PluginEntry gf = entryFor("HEM_GraphicForge.vst3");
    const Stereo x = music(1.5);
    const std::size_t from = static_cast<std::size_t>(0.5 * kFs);
    Host h;
    h.setAll(insertOnly());
    std::string err;
    const bool loaded = h.proc->loadInsert(gf, err);
    INFO("INSERT: loaded '%s' from %s: %s", gf.name.c_str(), fs::path(gf.path).filename().string().c_str(), loaded ? "yes" : err.c_str());
    CHECK(loaded);
    if (!loaded) return;
    const Stereo flat = h.run(x);
    h.proc->insert()->handleEdit(kGfOutput, kGfMinus6); // as if its own OUTPUT knob was turned in its editor
    const Stereo down = h.run(x);
    const double flatChange = diffDb(flat, x, from), gain = rmsDb(down, from) - rmsDb(x, from);
    INFO("GraphicForge at its defaults inside the strip: output vs input %.1f dB (flat); its OUTPUT moved to -6 dB: level %+.2f dB", flatChange, gain);
    CHECK(flatChange < -100.0);
    CHECK(std::abs(gain + 6.0) < 0.05);
    // the INSERT ENABLE switch takes it out of the path again (with the fade)
    h.set(kParamInsEnable, 0.0);
    const Stereo off = h.run(x);
    INFO("INSERT ENABLE off: output vs input %.1f dB", diffDb(off, x, from));
    CHECK(diffDb(off, x, from) < -100.0);
    // MIX 50 % with DRY/WET on: half the -6 dB copy plus half the dry
    h.set(kParamInsEnable, 1.0);
    h.set(kParamInsDryWet, 1.0);
    h.set(kParamInsMix, 0.5);
    const Stereo half = h.run(x);
    const double expect = 20.0 * std::log10(0.5 + 0.5 * std::pow(10.0, -6.0 / 20.0));
    INFO("DRY/WET on, MIX 50 %%: level %+.2f dB (expected %+.2f dB)", rmsDb(half, from) - rmsDb(x, from), expect);
    CHECK(std::abs(rmsDb(half, from) - rmsDb(x, from) - expect) < 0.05);
    // unloading leaves the slot empty: the strip passes the signal untouched
    h.proc->unloadInsert();
    CHECK(!h.proc->insert());
    const Stereo empty = h.run(x);
    INFO("INSERT unloaded: output vs input %.1f dB", diffDb(empty, x, from));
    CHECK(diffDb(empty, x, from) < -100.0);
}

TEST(cm_plugin_insert_latency_is_reported_and_aligned) {
    const PluginEntry sz = entryFor("HEM_Sibilance_Zero.vst3");
    Host h;
    h.setAll(insertOnly());
    std::string err;
    const bool loaded = h.proc->loadInsert(sz, err);
    CHECK(loaded);
    if (!loaded) return;
    const int lat = h.proc->insert()->latency();
    const uint32 reported = h.proc->getLatencySamples();
    // a 300 Hz tone has nothing for a de-esser to cut: the insert's output is the input, late by its latency
    h.set(kParamInsDryWet, 1.0);
    h.set(kParamInsMix, 0.5);
    const Stereo x = sine(2.0, 300.0, -12.0);
    const Stereo out = h.run(x);
    const std::size_t from = static_cast<std::size_t>(0.2 * kFs);
    const double aligned = diffDb(out, x, from, static_cast<std::size_t>(lat)), misaligned = diffDb(out, x, from, 0);
    INFO("'%s' in the INSERT: its latency %d samples (%.1f ms), ChannelMatrix reports %u to the host", sz.name.c_str(), lat, lat / 48.0, reported);
    INFO("DRY/WET 50 %%: output vs the input delayed by that latency %.1f dB (not delayed: %.1f dB) - the dry is kept in step", aligned, misaligned);
    CHECK(lat > 0 && reported == static_cast<uint32>(lat));
    CHECK(aligned < -60.0);
}

TEST(cm_plugin_state_keeps_the_insert) {
    const PluginEntry gf = entryFor("HEM_GraphicForge.vst3");
    const Stereo x = music(1.0);
    Host a;
    const auto snap = factorySnapshot(3);
    for (int i = 0; i < kSnapshotParams; ++i) a.set(static_cast<ParamID>(i), snap[static_cast<std::size_t>(i)]);
    std::string err;
    CHECK(a.proc->loadInsert(gf, err));
    a.proc->insert()->handleEdit(kGfOutput, kGfMinus6);
    a.run(x); // the move reaches GraphicForge's processor, so its own state holds it
    const Stereo outA = a.run(x);
    MemoryStream st;
    CHECK(a.proc->getState(&st) == kResultOk);
    st.seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(&st) == kResultOk);
    b.proc->setProcessing(false);
    b.proc->setProcessing(true);
    b.run(x);
    const Stereo outB = b.run(x);
    const bool has = b.proc->insert() != nullptr;
    INFO("preset '%s' + GraphicForge (OUTPUT -6 dB) saved and loaded into a new instance: insert %s, output differs by %.1f dB",
         kFactory[3].name, has ? ("'" + b.proc->insert()->entry().name + "' reloaded").c_str() : "MISSING", diffDb(outB, outA));
    CHECK(has);
    CHECK(diffDb(outB, outA) < -100.0);
    // a project whose insert is not on this computer still opens; the strip keeps working without it
    PluginEntry gone = gf;
    gone.path = (fs::temp_directory_path() / "Nothing_Here.vst3").string();
    Host c;
    std::string e2;
    CHECK(!c.proc->loadInsert(gone, e2));
    INFO("missing plug-in: '%s'", e2.c_str());
    const Stereo outC = c.run(x);
    CHECK(same(outC, direct(x, defaultParams())));
}

TEST(cm_plugin_scan_finds_effects) {
    // a private VST3 folder (~/.vst3 under a temporary HOME) with GraphicForge, Sibilance Zero and a ChannelMatrix copy
    const fs::path home = fs::temp_directory_path() / "hem_cm_scan_home";
    std::error_code ec;
    fs::remove_all(home, ec);
    fs::create_directories(home / ".vst3", ec);
    fs::copy(bundle("HEM_GraphicForge.vst3"), home / ".vst3" / "HEM_GraphicForge.vst3", fs::copy_options::recursive, ec);
    fs::copy(bundle("HEM_Sibilance_Zero.vst3"), home / ".vst3" / "HEM_Sibilance_Zero.vst3", fs::copy_options::recursive, ec);
    fs::create_directories(home / ".vst3" / "HEM_ChannelMatrix.vst3", ec);
#ifndef _WIN32
    const char* oldHome = std::getenv("HOME");
    const std::string keep = oldHome ? oldHome : "";
    setenv("HOME", home.string().c_str(), 1);
    std::string report;
    const auto list = scanPlugins({}, report);
    bool gfFound = false, szFound = false, self = false;
    for (const auto& e : list) {
        gfFound = gfFound || e.name == "HEM GraphicForge";
        szFound = szFound || e.name.find("Sibilance") != std::string::npos;
        self = self || e.path.find("HEM_ChannelMatrix") != std::string::npos;
    }
    CHECK(savePluginCache(list));
    const auto cached = loadPluginCache();
    INFO("scan of ~/.vst3: %zu effects (GraphicForge %s, Sibilance Zero %s, ChannelMatrix itself %s); cache %s at %s",
         list.size(), gfFound ? "found" : "MISSING", szFound ? "found" : "MISSING", self ? "LISTED" : "left out",
         cached.size() == list.size() ? "round-trips" : "BROKEN", pluginCachePath().c_str());
    CHECK(gfFound && szFound && !self);
    CHECK(cached.size() == list.size() && !cached.empty() && cached[0].uid == list[0].uid && cached[0].path == list[0].path);
    if (keep.empty()) unsetenv("HOME");
    else setenv("HOME", keep.c_str(), 1);
#else
    INFO("scan test runs on Linux / macOS (it moves HOME); Windows scanning uses the Program Files VST3 folders");
#endif
    fs::remove_all(home, ec);
}

TEST(cm_plugin_side_chain_bus) {
    // a steady tone; the key is loud 80 Hz on the side-chain bus. Key EXTERNAL: the compressor ducks. No bus: falls back.
    const Stereo x = sine(2.0, 1000.0, -20.0);
    const Stereo key = sine(2.0, 80.0, -2.0);
    const auto setup = [](Host& h, bool ext) {
        h.setAll(insertOnly());
        h.set(kParamCompEnable, 1.0);
        h.set(kParamCompThresh, linNorm(-30.0, -60.0, 0.0));
        h.set(kParamCompRatio, logNorm(8.0, 1.0, 20.0));
        h.set(kParamCompScType, listNorm(kScHp, 3));
        h.set(kParamCompScFreq, 0.0); // HP at 20 Hz: the compressor hears the 80 Hz key in full
        h.set(kParamKeySource, ext ? 1.0 : 0.0);
        h.set(kParamKeyHp, 0.0);
    };
    Host withKey(true), internal(true), noBus(false);
    setup(withKey, true);
    setup(internal, false);
    setup(noBus, true);
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs);
    const double ducked = rmsDb(withKey.run(x, &key), from), inside = rmsDb(internal.run(x, &key), from), fallback = rmsDb(noBus.run(x), from);
    INFO("tone -20 dBFS, key -2 dBFS on the side-chain bus: key EXTERNAL %.1f dB, INTERNAL %.1f dB, EXTERNAL with no bus connected %.1f dB",
         ducked, inside, fallback);
    CHECK(ducked < inside - 10.0);
    CHECK(std::abs(fallback - inside) < 0.01);
}

TEST(cm_plugin_meters) {
    { // VU IN: 1 kHz at -18 dBFS = 0 VU; output meter tracks the real output; input meter the real input
        Host h;
        h.set(kParamVuSource, 0.0);
        const Stereo x = sine(1.0, 1000.0, -18.0);
        const Stereo out = h.run(x);
        const double vu = vuDbFromNorm(h.outputs[kOutVu]);
        const double pkIn = std::max(meterDb(h.outputs[kOutInPeakL]), meterDb(h.outputs[kOutInPeakR]));
        const double pkOut = std::max(meterDb(h.outputs[kOutOutPeakL]), meterDb(h.outputs[kOutOutPeakR]));
        Stereo tail{std::vector<float>(out.l.end() - 1600, out.l.end()), std::vector<float>(out.r.end() - 1600, out.r.end())};
        INFO("VU (IN) on a -18 dBFS 1 kHz sine: %+.2f VU (expected 0); input meter %.2f dBFS (real -18.00); output meter %.2f vs real %.2f dBFS",
             vu, pkIn, pkOut, peakDb(tail));
        CHECK(std::abs(vu) < 0.15);
        CHECK(std::abs(pkIn + 18.0) < 0.1);
        CHECK(std::abs(pkOut - peakDb(tail)) < 0.1);
    }
    { // GR meters: dual-dynamics bands, compressor and gate reductions reach the faceplate
        Host h;
        h.set(kParamB1Thresh, linNorm(-50.0, -60.0, 0.0));
        h.set(kParamB2Thresh, linNorm(-55.0, -60.0, 0.0));
        h.set(kParamCompThresh, linNorm(-40.0, -60.0, 0.0));
        h.set(kParamCompRatio, logNorm(4.0, 1.0, 20.0));
        h.set(kParamGateThresh, linNorm(-12.0, -60.0, 0.0));
        h.set(kParamGateFloor, linNorm(-60.0, -60.0, 0.0));
        h.run(music(1.0));
        const double b1 = h.outputsMax[kOutB1Gr] * kGrMeterDb, b2 = h.outputsMax[kOutB2Gr] * kGrMeterDb;
        const double comp = h.outputsMax[kOutCompGr] * kGrMeterDb, gate = h.outputsMax[kOutGateGr] * kGrMeterDb;
        INFO("GR meters: band 1 up to %.1f dB, band 2 up to %.1f dB, compressor %.1f dB, gate %.1f dB", b1, b2, comp, gate);
        CHECK(b1 > 1.0 && b2 > 1.0 && comp > 3.0 && gate > 3.0);
    }
    { // LISTEN lamp
        Host h;
        h.set(kParamCompListen, 1.0);
        h.run(music(0.3));
        INFO("COMP LISTEN on: the faceplate's LISTEN lamp reads %s", h.outputs[kOutListening] > 0.5 ? "lit" : "DARK");
        CHECK(h.outputs[kOutListening] > 0.5);
    }
}

TEST(cm_plugin_readouts) {
    INFO("readouts: HP %s / %s, EQ low %s, ratio %s, attack %s, input fader top %s / 0.06 %s, order 0 '%s'",
         readoutText(kParamPreHp, 0.0).c_str(), readoutText(kParamPreHp, normFromPreHp(80.0)).c_str(),
         readoutText(kParamLowFreq, logNorm(100.0, 20.0, 500.0)).c_str(), readoutText(kParamCompRatio, logNorm(4.0, 1.0, 20.0)).c_str(),
         readoutText(kParamCompAttack, logNorm(10.0, 0.1, 200.0)).c_str(), readoutText(kParamInput, 1.0).c_str(),
         readoutText(kParamInput, 0.06).c_str(), readoutText(kParamOrder, 0.0).c_str());
    CHECK(readoutText(kParamPreHp, 0.0) == "OFF");
    CHECK(readoutText(kParamPreHp, normFromPreHp(80.0)) == "80 Hz");
    CHECK(readoutText(kParamCompRatio, logNorm(4.0, 1.0, 20.0)) == "4.0:1");
    CHECK(readoutText(kParamInput, 1.0) == "+18.0 dB");
    CHECK(readoutText(kParamInput, 0.06) == "-24.0 dB");
    CHECK(readoutText(kParamOrder, 0.0) == "PRE > EQ > DUAL DYN > COMP > GATE > INSERT");
    int named = 0;
    for (int i = 0; i < kNumParams; ++i) named += paramText(static_cast<std::uint32_t>(i)).title[0] != 0;
    CHECK(named == kNumParams);
}
