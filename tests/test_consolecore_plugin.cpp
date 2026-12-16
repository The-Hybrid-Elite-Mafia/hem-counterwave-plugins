// HEM ConsoleCore - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every one of the 44 sound parameters is moved, and the output is compared with the engine run directly with the
// same settings (so the host value really reaches the DSP); it must change the sound, except VU SOURCE, which only picks
// what the meter shows (proved silent). Also: default load = engine, MASTER BYPASS = input bit for bit, the side-chain
// bus (EXT SC), state save / load, and the GR / output / VU / clip readings the faceplate draws.
#include "ConsoleCoreProcessor.h"
#include "tests/TestHarness.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <cmath>
#include <cstring>
#include <map>
#include <random>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::ccore;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;
using Params = std::array<double, kNumParams>;

struct Stereo {
    std::vector<float> l, r;
};

Stereo music(double seconds, double gain = 1.0) { // drum-like hits every 0.25 s, a decaying pluck, noise and a tone
    std::mt19937 rng(11);
    std::normal_distribution<double> nd(0.0, 1.0);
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

Stereo sine(double seconds, double hz, double dbfs) {
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    const double amp = std::pow(10.0, dbfs / 20.0);
    for (std::size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = static_cast<float>(amp * std::sin(2 * 3.14159265358979 * hz * i / kFs));
    return s;
}

struct Host {
    ConsoleCoreProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs, outputsMax; // last value / highest value the faceplate was sent
    bool scConnected = false;
    Host(bool sideChain = false) : scConnected(sideChain) {
        proc = new ConsoleCoreProcessor();
        proc->initialize(nullptr);
        SpeakerArrangement arr[2] = {SpeakerArr::kStereo, SpeakerArr::kStereo};
        SpeakerArrangement st = SpeakerArr::kStereo;
        proc->setBusArrangements(arr, sideChain ? 2 : 1, &st, 1);
        if (sideChain) proc->activateBus(kAudio, kInput, 1, true);
        ProcessSetup setup{kRealtime, kSample32, kBlock, kFs};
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
    Stereo run(const Stereo& in, const Stereo* key = nullptr) {
        const std::size_t n = in.l.size();
        Stereo out{std::vector<float>(n), std::vector<float>(n)};
        std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock), kl(kBlock), kr(kBlock);
        for (std::size_t p = 0; p < n; p += kBlock) {
            const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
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

Stereo direct(const Stereo& in, const Params& p, const Stereo* key = nullptr) {
    ConsoleCoreEngine core;
    core.prepare(kFs, 2);
    const Settings s = settingsFromNorm(p.data());
    Stereo out{std::vector<float>(in.l.size()), std::vector<float>(in.r.size())};
    for (std::size_t q = 0; q < in.l.size(); q += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.l.size() - q));
        const float* ins[2] = {in.l.data() + q, in.r.data() + q};
        float* outs[2] = {out.l.data() + q, out.r.data() + q};
        if (key) {
            const float* keys[2] = {key->l.data() + q, key->r.data() + q};
            core.process(ins, outs, 2, f, s, keys, 2);
        } else {
            core.process(ins, outs, 2, f, s, nullptr, 0);
        }
    }
    return out;
}

bool same(const Stereo& a, const Stereo& b) {
    return std::memcmp(a.l.data(), b.l.data(), a.l.size() * sizeof(float)) == 0 && std::memcmp(a.r.data(), b.r.data(), a.r.size() * sizeof(float)) == 0;
}
double diffDb(const Stereo& a, const Stereo& ref) { // change relative to ref, dB (energy of the difference)
    double e = 0.0, d = 0.0;
    for (std::size_t i = 0; i < a.l.size(); ++i) {
        e += static_cast<double>(ref.l[i]) * ref.l[i] + static_cast<double>(ref.r[i]) * ref.r[i];
        d += (static_cast<double>(a.l[i]) - ref.l[i]) * (a.l[i] - ref.l[i]) + (static_cast<double>(a.r[i]) - ref.r[i]) * (a.r[i] - ref.r[i]);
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
} // namespace

TEST(ccore_plugin_default_and_bypass) {
    const Stereo x = music(1.5);
    {
        Host h;
        CHECK(h.proc->getLatencySamples() == 0u);
        const Stereo out = h.run(x);
        const Stereo ref = direct(x, defaultParams());
        INFO("default load (Neutral: every dial at 0): output %s the engine's own result; peak in %.2f dBFS, out %.2f dBFS; latency 0, tail %.2f s",
             same(out, ref) ? "is bit for bit" : "DIFFERS from", peakDb(x), peakDb(out), h.proc->getTailSamples() / kFs);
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

TEST(ccore_plugin_every_control_is_wired) {
    const Stereo x = music(1.0);
    const Stereo key = sine(1.0, 120.0, -3.0); // for EXT SC: a loud key the strip does not otherwise hear
    // the faceplate's painted voicing ("Studio Clean"), not the neutral default: every control has something to act on
    Params base = defaultParams();
    {
        const Snapshot sc = factorySnapshot(kNumFactory - 1);
        for (int i = 0; i < kSnapshotParams; ++i) base[static_cast<std::size_t>(i)] = sc[static_cast<std::size_t>(i)];
    }
    int wired = 0, silent = 0, failures = 0;
    for (int id = 0; id < kSnapshotParams; ++id) {
        Params p = base;
        std::vector<std::pair<ParamID, double>> sets;
        { // the host starts from the plug-in's own defaults: send the base's differences first
            static const Params defs = defaultParams();
            for (int i = 0; i < kSnapshotParams; ++i)
                if (base[static_cast<std::size_t>(i)] != defs[static_cast<std::size_t>(i)]) sets.emplace_back(static_cast<ParamID>(i), base[static_cast<std::size_t>(i)]);
        }
        const auto put = [&](ParamID pid, double v) {
            p[pid] = v;
            sets.emplace_back(pid, v);
        };
        bool expectChange = true, useKey = false;
        // give each control something to act on where the default leaves it idle
        if (id == kParamFilterSplit || id == kParamFamily) {
            put(kParamHp, normFromHp(150.0));
            put(kParamLp, normFromLp(6000.0));
        }
        if (id == kParamProtectLows) put(kParamWidth, linNorm(180.0, 0.0, 200.0));
        if (id == kParamGateMode || id == kParamGateRange || id == kParamGateFast || id == kParamGateRelease)
            put(kParamGateThresh, linNorm(-10.0, -60.0, 0.0)); // the music's quiet parts sit under the gate
        if (id == kParamRouting) put(kParamHp, normFromHp(200.0)); // PRE vs INS differ by what sits between them
        if (id == kParamExtSc) useKey = true;
        if (id == kParamVuSource) expectChange = false; // only picks what the VU shows
        const double v0 = p[static_cast<std::size_t>(id)];
        double v = v0 < 0.5 ? 0.9 : 0.1;
        if (id == kParamOrder) v = listNorm(indexFromOrder({kBlockOutput, kBlockEq, kBlockDynamics, kBlockFilter}), kNumOrders);
        put(static_cast<ParamID>(id), v);
        Params without = p;
        without[static_cast<std::size_t>(id)] = v0;
        Host h(useKey);
        for (auto& [pid, val] : sets) h.set(pid, val);
        const Stereo out = h.run(x, useKey ? &key : nullptr);
        const Stereo ref = direct(x, p, useKey ? &key : nullptr), before = direct(x, without, useKey ? &key : nullptr);
        const double change = diffDb(out, before);
        const bool ok = same(out, ref) && (expectChange ? change > -60.0 : change < -200.0);
        if (!ok) {
            ++failures;
            INFO("param %d: host == engine %s, change %.1f dB (%s)", id, same(out, ref) ? "yes" : "NO", change, expectChange ? "should change" : "should be silent");
        }
        (expectChange ? wired : silent)++;
    }
    INFO("%d sound controls moved through the host: %d change the sound and match the engine exactly, %d display-only proved silent; %d failed",
         kSnapshotParams, wired, silent, failures);
    CHECK(failures == 0);
}

TEST(ccore_plugin_side_chain_bus) {
    // a steady tone; the key is loud 80 Hz pulses on the side-chain bus. EXT SC on: the tone ducks. Not connected: no ducking.
    const Stereo x = sine(2.0, 1000.0, -20.0);
    Stereo key = sine(2.0, 80.0, -2.0);
    const auto setup = [](Host& h, bool ext) {
        h.set(kParamCompThresh, linNorm(-30.0, -60.0, 0.0));
        h.set(kParamCompRatio, normFromRatio(8.0));
        h.set(kParamGateRange, 0.0);
        h.set(kParamExtSc, ext ? 1.0 : 0.0);
    };
    Host withKey(true), internal(true), noBus(false);
    setup(withKey, true);
    setup(internal, false);
    setup(noBus, true);
    const std::size_t from = static_cast<std::size_t>(1.0 * kFs);
    const double ducked = rmsDb(withKey.run(x, &key), from), inside = rmsDb(internal.run(x, &key), from), fallback = rmsDb(noBus.run(x), from);
    INFO("tone -20 dBFS, key -2 dBFS on the side-chain bus: EXT SC on %.1f dB, INT %.1f dB, EXT SC with no bus connected %.1f dB",
         ducked, inside, fallback);
    CHECK(ducked < inside - 10.0);
    CHECK(std::abs(fallback - inside) < 0.01);
}

TEST(ccore_plugin_state_save_and_load) {
    const Stereo x = music(1.0);
    Host a;
    const auto snap = factorySnapshot(8);
    for (int i = 0; i < kSnapshotParams; ++i) a.set(static_cast<ParamID>(i), snap[static_cast<std::size_t>(i)]);
    a.set(kParamPreset, normFromPreset(8));
    const Stereo outA = a.run(x);
    MemoryStream st;
    CHECK(a.proc->getState(&st) == kResultOk);
    st.seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(&st) == kResultOk);
    b.proc->setProcessing(false);
    b.proc->setProcessing(true);
    const Stereo outB = b.run(x);
    INFO("preset '%s' saved and loaded into a new instance: output %s", kFactory[8].name, same(outA, outB) ? "identical" : "DIFFERS");
    CHECK(same(outA, outB));
}

TEST(ccore_plugin_meters_vu_and_clip) {
    { // VU: 1 kHz sine at -18 dBFS = 0 VU on the IN source; output peak meter tracks the real output
        Host h;
        h.set(kParamVuSource, 0.0);
        const Stereo out = h.run(sine(1.0, 1000.0, -18.0));
        const double vu = vuDbFromNorm(h.outputs[kOutVu]);
        const double pk = std::max(meterDb(h.outputs[kOutPeakL]), meterDb(h.outputs[kOutPeakR]));
        Stereo tail{std::vector<float>(out.l.end() - 1600, out.l.end()), std::vector<float>(out.r.end() - 1600, out.r.end())};
        INFO("VU (IN) on a -18 dBFS 1 kHz sine: %+.2f VU (expected 0); output meter %.2f dBFS vs real output peak %.2f dBFS", vu, pk, peakDb(tail));
        CHECK(std::abs(vu) < 0.1);
        CHECK(std::abs(pk - peakDb(tail)) < 0.1);
    }
    { // GR meters: compressor and gate reductions reach the faceplate
        Host h;
        h.set(kParamCompThresh, linNorm(-40.0, -60.0, 0.0));
        h.set(kParamCompRatio, normFromRatio(4.0));
        h.set(kParamGateThresh, linNorm(-10.0, -60.0, 0.0));
        h.set(kParamGateRange, linNorm(30.0, 0.0, 60.0));
        h.run(music(1.0));
        const double comp = h.outputsMax[kOutCompGr] * kGrMeterDb, gate = h.outputsMax[kOutGateGr] * kGrMeterDb;
        INFO("GR meters: compressor up to %.1f dB, gate up to %.1f dB", comp, gate);
        CHECK(comp > 3.0);
        CHECK(gate > 3.0);
    }
    { // CLIP lamp: lights over 0 dBFS, stays lit, CLIP RESET clears it
        Host h;
        h.set(kParamOutput, normFromFaderDb(18.0));
        h.set(kParamCompRatio, 0.0);
        h.run(sine(0.3, 1000.0, -6.0));
        const bool lit = h.outputs[kOutClip] > 0.5;
        h.set(kParamOutput, normFromFaderDb(-20.0));
        h.run(sine(0.3, 1000.0, -6.0));
        const bool held = h.outputs[kOutClip] > 0.5;
        h.set(kParamClipReset, 1.0);
        h.run(sine(0.3, 1000.0, -6.0));
        const bool cleared = h.outputs[kOutClip] < 0.5;
        INFO("CLIP lamp: over 0 dBFS %s, after going quiet %s, after CLIP RESET %s", lit ? "lit" : "DARK", held ? "still lit" : "DARK",
             cleared ? "dark" : "STILL LIT");
        CHECK(lit && held && cleared);
    }
}
