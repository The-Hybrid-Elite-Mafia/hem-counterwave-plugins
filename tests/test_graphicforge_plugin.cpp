// HEM GraphicForge - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, parameter changes sent through IParameterChanges exactly as a DAW sends
// them. Each control is compared with the engine run directly with the same settings (so the host value really reaches
// the DSP) and must change the output. Also: default load = input bit for bit, state save / load, the meters the
// faceplate reads, and the RESET / CLIP RESET messages.
#include "GraphicForgeProcessor.h"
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
using namespace hem::gforge;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

struct Stereo {
    std::vector<float> l, r;
};

Stereo music(double seconds) { // low-passed noise plus a few tones: energy in every band
    std::mt19937 rng(11);
    std::normal_distribution<double> nd(0.0, 1.0);
    const std::size_t n = static_cast<std::size_t>(seconds * kFs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    double a = 0.0, b = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        a = 0.9 * a + 0.1 * nd(rng);
        b = 0.9 * b + 0.1 * nd(rng);
        const double t = static_cast<double>(i) / kFs;
        const double tones = 0.05 * std::sin(2 * 3.14159265 * 55.0 * t) + 0.03 * std::sin(2 * 3.14159265 * 3000.0 * t);
        s.l[i] = static_cast<float>(0.15 * a + 0.05 * nd(rng) * 0.2 + tones);
        s.r[i] = static_cast<float>(0.15 * b + 0.05 * nd(rng) * 0.2 + tones * 0.8);
    }
    return s;
}

struct Host {
    GraphicForgeProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs;
    Host() {
        proc = new GraphicForgeProcessor();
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
            std::memcpy(out.l.data() + p, ol.data(), static_cast<std::size_t>(f) * sizeof(float));
            std::memcpy(out.r.data() + p, orr.data(), static_cast<std::size_t>(f) * sizeof(float));
        }
        return out;
    }
};

Stereo direct(const Stereo& in, const Settings& s) {
    GraphicForgeCore core;
    core.prepare(kFs, 2);
    Stereo out{std::vector<float>(in.l.size()), std::vector<float>(in.r.size())};
    for (std::size_t p = 0; p < in.l.size(); p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.l.size() - p));
        const float* ins[2] = {in.l.data() + p, in.r.data() + p};
        float* outs[2] = {out.l.data() + p, out.r.data() + p};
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

TEST(gforge_plugin_default_load_is_the_input) {
    const Stereo x = music(2.0);
    Host h;
    CHECK(h.proc->getLatencySamples() == 0u);
    const Stereo out = h.run(x);
    INFO("default load: output %s the input (latency 0, tail %u samples)", same(out, x) ? "is bit for bit" : "DIFFERS from", h.proc->getTailSamples());
    CHECK(same(out, x));
}

TEST(gforge_plugin_every_control_is_wired) {
    const Stereo x = music(1.5);
    const Stereo plain = direct(x, Settings{});
    struct C { ParamID id; double v; const char* name; };
    std::vector<C> cases;
    for (int b = 0; b < kBands; ++b) cases.push_back({static_cast<ParamID>(kParamBand0 + b), normFromBandDb(b % 2 ? -6.0 : 6.0), "band"});
    cases.push_back({kParamAnalog, 1.0, "ANALOG ON"});
    cases.push_back({kParamPolL, 1.0, "POLARITY L"});
    cases.push_back({kParamPolR, 1.0, "POLARITY R"});
    cases.push_back({kParamOutput, normFromOutDb(-6.0), "OUTPUT -6 dB"});
    for (const C& c : cases) {
        Host h;
        h.set(c.id, c.v);
        const Stereo out = h.run(x);
        double p[kNumParams];
        for (int i = 0; i < kNumParams; ++i) p[i] = kDefaults[i];
        p[c.id] = c.v;
        const Stereo ref = direct(x, settingsFromNorm(p));
        const double change = diffDb(out, plain);
        static const char* bn[kBands] = {"31 Hz", "63 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz"};
        if (c.id < kBands) INFO("%s %s %+.0f dB: same as the engine %s, changes the sound by %.1f dB (difference energy)", c.name, bn[c.id],
                                bandDbFromNorm(c.v), same(out, ref) ? "yes" : "NO", change);
        else INFO("%s: same as the engine %s, changes the sound by %.1f dB", c.name, same(out, ref) ? "yes" : "NO", change);
        CHECK(same(out, ref));
        CHECK(change > -45.0);
    }
    // EQ OUT and MASTER BYPASS take the sound back to the input, with every band set
    for (ParamID id : {static_cast<ParamID>(kParamEqIn), static_cast<ParamID>(kParamBypass)}) {
        Host h;
        for (int b = 0; b < kBands; ++b) h.set(static_cast<ParamID>(kParamBand0 + b), normFromBandDb(4.0));
        h.set(id, id == kParamEqIn ? 0.0 : 1.0);
        const Stereo out = h.run(x);
        INFO("%s with every band at +4 dB: output %s the input", id == kParamEqIn ? "EQ OUT" : "MASTER BYPASS", same(out, x) ? "is bit for bit" : "DIFFERS from");
        CHECK(same(out, x));
    }
}

TEST(gforge_plugin_state_save_and_load) {
    const Stereo x = music(1.0);
    Host a;
    const auto snap = factorySnapshot(3);
    for (int i = 0; i < kSnapshotParams; ++i) a.set(static_cast<ParamID>(i), snap[static_cast<std::size_t>(i)]);
    a.set(kParamPreset, normFromPreset(3));
    const Stereo outA = a.run(x);
    MemoryStream st;
    CHECK(a.proc->getState(&st) == kResultOk);
    st.seek(0, IBStream::kIBSeekSet, nullptr);
    Host b;
    CHECK(b.proc->setState(&st) == kResultOk);
    b.proc->setProcessing(false);
    b.proc->setProcessing(true);
    const Stereo outB = b.run(x);
    INFO("preset '%s' saved and loaded into a new instance: output %s", kFactory[3].name, same(outA, outB) ? "identical" : "DIFFERS");
    CHECK(same(outA, outB));
}

TEST(gforge_plugin_meters_and_reset_messages) {
    Host h;
    const Stereo x = music(1.0);
    h.run(x);
    const double pl = meterDb(h.outputs[kOutPeakL]), held = meterDb(h.outputs[kOutHeld]);
    double truePk = 0.0;
    for (float v : x.l) truePk = std::max(truePk, static_cast<double>(std::abs(v)));
    INFO("meters at OUTPUT 0 dB: last peak L %.1f dBFS, held %.2f dBFS (true peak of the input %.2f dBFS), clip %.0f / %.0f", pl, held,
         20.0 * std::log10(truePk), h.outputs[kOutClipL], h.outputs[kOutClipR]);
    CHECK_NEAR(held, 20.0 * std::log10(truePk), 0.05);
    CHECK(h.outputs[kOutClipL] < 0.5);
    h.set(kParamOutput, normFromOutDb(18.0));
    h.run(x);
    CHECK(h.outputs[kOutClipL] > 0.5 && h.outputs[kOutClipR] > 0.5);
    INFO("OUTPUT +18 dB: clip lamps L %.0f R %.0f, held %.1f dBFS", h.outputs[kOutClipL], h.outputs[kOutClipR], meterDb(h.outputs[kOutHeld]));
    h.set(kParamOutput, normFromOutDb(-12.0));
    h.run(music(0.1)); // let OUTPUT glide down (15 ms smoothing) before resetting
    auto* m = new HostMessage();
    m->setMessageID(kMsgReset);
    m->getAttributes()->setInt("what", 3);
    h.proc->notify(m);
    m->release();
    h.run(x);
    INFO("after RESET + CLIP RESET at OUTPUT -12 dB: clip %.0f / %.0f, held %.1f dBFS", h.outputs[kOutClipL], h.outputs[kOutClipR], meterDb(h.outputs[kOutHeld]));
    CHECK(h.outputs[kOutClipL] < 0.5 && h.outputs[kOutClipR] < 0.5);
    CHECK(meterDb(h.outputs[kOutHeld]) < 20.0 * std::log10(truePk) - 11.0 + 0.5);
}

TEST(gforge_plugin_factory_presets_are_safe) {
    // every factory preset on the test music: no NaN, and on a -15 dBFS-ish mix none reaches 0 dBFS
    const Stereo x = music(1.0);
    for (int i = 0; i < kNumFactory; ++i) {
        double p[kNumParams];
        for (int k = 0; k < kNumParams; ++k) p[k] = kDefaults[k];
        const auto s = factorySnapshot(i);
        for (int k = 0; k < kSnapshotParams; ++k) p[k] = s[static_cast<std::size_t>(k)];
        const Stereo out = direct(x, settingsFromNorm(p));
        double pk = 0.0;
        bool finite = true;
        for (std::size_t n = 0; n < out.l.size(); ++n) {
            finite = finite && std::isfinite(out.l[n]) && std::isfinite(out.r[n]);
            pk = std::max({pk, static_cast<double>(std::abs(out.l[n])), static_cast<double>(std::abs(out.r[n]))});
        }
        INFO("preset %-18s peak %.1f dBFS", kFactory[static_cast<std::size_t>(i)].name, 20.0 * std::log10(pk));
        CHECK(finite);
        CHECK(pk < 1.0);
    }
}
