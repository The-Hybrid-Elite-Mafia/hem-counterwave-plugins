// HEM DepthMatrix - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Every one of the 132 sound parameters is moved, and the output is compared with the engine run directly with the
// same settings (so the host value really reaches the DSP); it must change the sound, except the few controls the
// faceplate shows greyed out for that delay (proved to do nothing). Also: WET 0 % and MASTER BYPASS = input bit for
// bit, SYNC follows the host tempo, state save / load, the meters and trigger lamp the faceplate reads, tail length.
#include "DepthMatrixProcessor.h"
#include "tests/TestHarness.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <cmath>
#include <cstring>
#include <map>
#include <random>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::dmatrix;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;
using Params = std::array<double, kNumParams>;

struct Stereo {
    std::vector<float> l, r;
};

Stereo music(double seconds) { // drum-like hits every 0.25 s over low-passed noise and a tone
    std::mt19937 rng(11);
    std::normal_distribution<double> nd(0.0, 1.0);
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    double a = 0.0, b = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        a = 0.9 * a + 0.1 * nd(rng);
        b = 0.9 * b + 0.1 * nd(rng);
        const double t = static_cast<double>(i) / kFs, ph = std::fmod(t, 0.25);
        const double hit = 0.35 * std::exp(-ph * 35.0) * std::sin(2 * 3.14159265 * 90.0 * ph);
        const double tone = 0.04 * std::sin(2 * 3.14159265 * 440.0 * t);
        s.l[i] = static_cast<float>(hit + 0.12 * a + tone + 0.02 * nd(rng));
        s.r[i] = static_cast<float>(hit * 0.9 + 0.12 * b + tone * 0.8 + 0.02 * nd(rng));
    }
    return s;
}

struct Host {
    DepthMatrixProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs, outputsMax; // last value / highest value the faceplate was sent
    double tempo = 0.0; // > 0: send a process context with this tempo
    Host() {
        proc = new DepthMatrixProcessor();
        proc->initialize(nullptr);
        SpeakerArrangement st = SpeakerArr::kStereo;
        proc->setBusArrangements(&st, 1, &st, 1);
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
    Stereo run(const Stereo& in) {
        const std::size_t n = in.l.size();
        Stereo out{std::vector<float>(n), std::vector<float>(n)};
        std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
        for (std::size_t p = 0; p < n; p += kBlock) {
            const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
            std::memcpy(l.data(), in.l.data() + p, static_cast<std::size_t>(f) * sizeof(float));
            std::memcpy(r.data(), in.r.data() + p, static_cast<std::size_t>(f) * sizeof(float));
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
            ProcessContext ctx{};
            ctx.sampleRate = kFs;
            ctx.tempo = tempo;
            ctx.state = ProcessContext::kTempoValid;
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
            d.processContext = tempo > 0.0 ? &ctx : nullptr;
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

Stereo direct(const Stereo& in, const Params& p, double bpm = 120.0) {
    DepthMatrixCore core;
    core.prepare(kFs, 2);
    const Settings s = settingsFromNorm(p.data(), bpm);
    Stereo out{std::vector<float>(in.l.size()), std::vector<float>(in.r.size())};
    for (std::size_t q = 0; q < in.l.size(); q += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.l.size() - q));
        const float* ins[2] = {in.l.data() + q, in.r.data() + q};
        float* outs[2] = {out.l.data() + q, out.r.data() + q};
        core.process(ins, outs, 2, f, s);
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
} // namespace

TEST(dmatrix_plugin_default_wet0_and_bypass) {
    const Stereo x = music(1.5);
    {
        Host h;
        CHECK(h.proc->getLatencySamples() == 0u);
        const Stereo out = h.run(x);
        const Stereo ref = direct(x, defaultParams());
        INFO("default load (the faceplate as painted): output %s the engine's own result; latency 0, tail %.1f s",
             same(out, ref) ? "is bit for bit" : "DIFFERS from", h.proc->getTailSamples() / kFs);
        CHECK(same(out, ref));
    }
    {
        Host h;
        h.set(kParamWet, 0.0);
        const Stereo out = h.run(x);
        INFO("WET / DRY 0 %% with all 8 engines running: output %s the input", same(out, x) ? "is bit for bit" : "DIFFERS from");
        CHECK(same(out, x));
    }
    {
        Host h;
        h.set(kParamBypass, 1.0);
        const Stereo out = h.run(x);
        INFO("MASTER BYPASS: output %s the input", same(out, x) ? "is bit for bit" : "DIFFERS from");
        CHECK(same(out, x));
    }
}

TEST(dmatrix_plugin_every_control_is_wired) {
    const Stereo x = music(0.8);
    Params base = defaultParams();
    base[kParamWet] = 0.5; // the default WET is 0 (Steve: every dial starts at 0); half wet so every control is heard
    const Stereo plain = direct(x, base);
    int wired = 0, greyed = 0, failures = 0;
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
        bool expectChange = true;
        const char* why = "";
        if (id < kParamTrigEnable) {
            const int d = id / kDelayStride, k = id % kDelayStride;
            const bool stereo = d == kDualEcho || d == kTriggerEcho;
            const bool hasOffset = d != kEnsemble; // SLAPBACK's OFFSET spreads its single slap left / right
            if (k == kDDiv1 || k == kDDiv2) put(delayId(d, kDSync), 1.0); // note values act with SYNC on
            if (k == kDSync) put(delayId(d, kDDiv1), listNorm(5, kNumDivisions)); // a note value unlike the free time
            if (d == kTriggerEcho) put(kParamTrigEnable, 0.0);           // let the trigger echo hear everything
            if ((!stereo && (k == kDTime2 || k == kDDiv2)) || (!hasOffset && k == kDOffset)) {
                expectChange = false;
                why = "greyed out: this delay uses TIME 1 only / the ensemble has no OFFSET";
            }
            if (d == kEnsemble && (k == kDSync || k == kDDiv1)) {
                expectChange = false;
                why = "greyed out: the ensemble's voices are 5-40 ms, not note values";
            }
        }
        if (id == kParamTrigManual) put(kParamTrigAuto, 0.0); // MANUAL acts in MANUAL mode
        const double v0 = p[static_cast<std::size_t>(id)];
        double v = v0 < 0.5 ? 0.9 : 0.1;
        if (id == kParamTrigManual) v = 1.0;
        put(static_cast<ParamID>(id), v);
        // reference: the same settings without this one control's move
        Params refBase = p;
        refBase[static_cast<std::size_t>(id)] = v0;
        Host h;
        for (auto& [pid, val] : sets) h.set(pid, val);
        const Stereo out = h.run(x);
        const Stereo ref = direct(x, p), without = direct(x, refBase);
        const double change = diffDb(out, without);
        const bool ok = same(out, ref) && (expectChange ? change > -60.0 : change < -200.0);
        if (!ok) {
            ++failures;
            INFO("param %d: host == engine %s, change %.1f dB (%s)", id, same(out, ref) ? "yes" : "NO", change, expectChange ? "should change" : why);
        }
        (expectChange ? wired : greyed)++;
    }
    INFO("%d sound controls moved through the host: %d change the sound and match the engine exactly, %d greyed-out ones proved silent; %d failed",
         kSnapshotParams, wired, greyed, failures);
    (void)plain;
    CHECK(failures == 0);
}

TEST(dmatrix_plugin_sync_follows_host_tempo) {
    // DUAL ECHO only, straight to the output, SYNC 1/4 + 1/8: at 90 BPM the echoes land at 666.7 and 333.3 ms
    Stereo imp{std::vector<float>(static_cast<std::size_t>(1.2 * kFs)), std::vector<float>(static_cast<std::size_t>(1.2 * kFs))};
    imp.l[0] = imp.r[0] = 0.5f;
    Host h;
    h.tempo = 90.0;
    for (int s = 0; s < kStrips; ++s) h.set(stripId(s, kSEn), s == kDualEcho ? 1.0 : 0.0);
    for (int c = 0; c < kSends; ++c) h.set(matrixId(kDualEcho, c), c == 4 ? normFromSendDb(0.0) : 0.0);
    h.set(delayId(kDualEcho, kDSync), 1.0);
    h.set(delayId(kDualEcho, kDDiv1), listNorm(11, kNumDivisions));
    h.set(delayId(kDualEcho, kDDiv2), listNorm(8, kNumDivisions));
    h.set(delayId(kDualEcho, kDModDepth), 0.0);
    h.set(delayId(kDualEcho, kDFeedback), 0.0);
    h.set(kParamWet, 1.0);
    const Stereo out = h.run(imp);
    std::size_t pl = 100, pr = 100;
    for (std::size_t i = 100; i < out.l.size(); ++i) {
        if (std::abs(out.l[i]) > std::abs(out.l[pl])) pl = i;
        if (std::abs(out.r[i]) > std::abs(out.r[pr])) pr = i;
    }
    INFO("host tempo 90 BPM, SYNC 1/4 and 1/8: left echo at %.1f ms (expected 666.7), right at %.1f ms (expected 333.3); processor tempo %.0f",
         pl * 1000.0 / kFs, pr * 1000.0 / kFs, h.proc->tempo());
    CHECK(std::abs(pl * 1000.0 / kFs - 666.67) < 0.1);
    CHECK(std::abs(pr * 1000.0 / kFs - 333.33) < 0.1);
}

TEST(dmatrix_plugin_state_save_and_load) {
    const Stereo x = music(1.0);
    Host a;
    const auto snap = factorySnapshot(3);
    for (int i = 0; i < kSnapshotParams; ++i) a.set(static_cast<ParamID>(i), snap[static_cast<std::size_t>(i)]);
    a.set(kParamPreset, normFromPreset(3));
    a.set(kParamDelayTab, listNorm(2, kDelays));
    const Stereo outA = a.run(x);
    MemoryStream st;
    CHECK(a.proc->getState(&st) == kResultOk);
    st.seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(&st) == kResultOk);
    b.proc->setProcessing(false);
    b.proc->setProcessing(true);
    const Stereo outB = b.run(x);
    INFO("preset '%s' saved and loaded into a new instance: output %s", kFactoryNames[3], same(outA, outB) ? "identical" : "DIFFERS");
    CHECK(same(outA, outB));
}

TEST(dmatrix_plugin_meters_and_trigger_lamp) {
    const Stereo x = music(1.0);
    double truePk = 0.0;
    for (std::size_t i = 0; i < x.l.size(); ++i) truePk = std::max({truePk, static_cast<double>(std::abs(x.l[i])), static_cast<double>(std::abs(x.r[i]))});
    Host h;
    h.set(kParamWet, 0.0);
    h.set(kParamInput, normFromGainDb(0.0));
    h.run(x);
    const double inMax = std::max(meterDb(h.outputsMax[kOutInPeakL]), meterDb(h.outputsMax[kOutInPeakR]));
    const double outMax = std::max(meterDb(h.outputsMax[kOutOutPeakL]), meterDb(h.outputsMax[kOutOutPeakR]));
    bool lampSeen = false;
    Host t; // trigger echo in AUTO on the hits
    t.run(x);
    lampSeen = t.outputsMax[kOutTrigger] > 0.5;
    Host q; // a held tone: the lamp stays dark
    Stereo tone{std::vector<float>(48000), std::vector<float>(48000)};
    for (std::size_t i = 0; i < tone.l.size(); ++i) tone.l[i] = tone.r[i] = static_cast<float>(0.2 * std::min(1.0, i / 9600.0) * std::sin(2 * 3.14159265 * 220.0 * i / kFs));
    Stereo first{std::vector<float>(tone.l.begin(), tone.l.begin() + 24000), std::vector<float>(tone.r.begin(), tone.r.begin() + 24000)};
    Stereo rest{std::vector<float>(tone.l.begin() + 24000, tone.l.end()), std::vector<float>(tone.r.begin() + 24000, tone.r.end())};
    q.run(first); // the note's start is a hit; what matters is that the held part never opens the echo
    q.outputsMax.clear();
    q.run(rest);
    const bool lampOnTone = q.outputsMax[kOutTrigger] > 0.5;
    INFO("meters: input peak %.2f dBFS, output peak %.2f dBFS (true peak %.2f dBFS, WET 0 %%); trigger lamp on hits %s, on the held part of a tone %s",
         inMax, outMax, 20.0 * std::log10(truePk), lampSeen ? "lit" : "DARK", lampOnTone ? "LIT" : "dark");
    CHECK(std::abs(inMax - 20.0 * std::log10(truePk)) < 0.05);
    CHECK(std::abs(outMax - 20.0 * std::log10(truePk)) < 0.05);
    CHECK(lampSeen && !lampOnTone);
}
