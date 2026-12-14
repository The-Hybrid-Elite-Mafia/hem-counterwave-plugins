// HEM CounterWave Render - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, transport playing with project positions, parameter changes sent
// through IParameterChanges exactly as a DAW sends them (buttons pressed and released, knobs set, bypass, gain).
#include "RenderProcessor.h"
#include "tests/TestHarness.h"

#include "core/benchmark/Benchmark.h"
#include "core/continuum/Continuum.h"
#include "core/validation/Validation.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <map>
#include <thread>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::render;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

struct Host {
    RenderProcessor* proc = nullptr;
    std::map<ParamID, double> pending;
    std::map<ParamID, double> outputs; // last value reported per read-only parameter
    Host() {
        proc = new RenderProcessor();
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
    void press(ParamID id) {
        set(id, 1.0);
        runSilence(1);
        set(id, 0.0);
        runSilence(1);
    }
    void runSilence(int blocks) {
        cw::AudioBuffer z(2, static_cast<std::size_t>(blocks) * kBlock, kFs);
        (void)run(z, -1'000'000, false);
    }
    // Processes 'in' starting at project position 'start'. Returns the plugin output.
    cw::AudioBuffer run(const cw::AudioBuffer& in, std::int64_t start, bool playing) {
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
            ProcessContext ctx{};
            ctx.sampleRate = kFs;
            ctx.projectTimeSamples = start + static_cast<std::int64_t>(p);
            ctx.state = playing ? ProcessContext::kPlaying : 0;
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
            d.processContext = &ctx;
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
    bool waitFor(State s, double seconds) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (std::chrono::steady_clock::now() < until) {
            if (proc->core().state() == s) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return false;
    }
};

cw::AudioBuffer f32(const cw::AudioBuffer& b) {
    cw::AudioBuffer r = b;
    for (int c = 0; c < r.channels(); ++c)
        for (auto& v : r.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return r;
}

bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    if (!a.sameShape(b)) return false;
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}

// Runs a full ANALYZE (arm, play, stop) -> plan. Returns the plan text.
std::string analyzeWith(Host& h, const cw::AudioBuffer& x, std::int64_t start) {
    h.press(kParamAnalyze);
    // a real host plays in real time; here the worker thread needs a moment to arm before we "play"
    CHECK(h.waitFor(State::Armed, 5.0));
    (void)h.run(x, start, true);
    h.press(kParamAnalyze);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(180);
    while (std::chrono::steady_clock::now() < until) {
        const State s = h.proc->core().state();
        if (s == State::PlanReady || s == State::Failed || (s == State::Captured && h.proc->core().snapshot().planText.size() > 0)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::printf("    analyze -> state %d, status: %s\n", static_cast<int>(h.proc->core().state()), h.proc->core().snapshot().status.c_str());
    return h.proc->core().snapshot().planText;
}
} // namespace

TEST(plugin_default_load_and_bypass_bit_identical) {
    Host h;
    const auto x = f32(cw::bench::makeLabSong(3.0, kFs, 21).damaged);
    CHECK(same(h.run(x, 0, true), x));     // default load: untouched
    CHECK(same(h.run(x, 0, false), x));    // stopped transport: untouched
    h.set(kParamBypass, 1.0);
    CHECK(same(h.run(x, 0, true), x));     // bypass: untouched
}

TEST(plugin_output_gain_and_full_workflow_through_host_parameters) {
    Host h;
    const auto song = cw::bench::makeLabSong(12.0, kFs, 7);
    const auto x = f32(song.damaged);
    // every knob, the depth fader and the switches are set through the host, like automation
    h.set(kParamDenoise, 0.6);
    h.set(kParamDeclip, 0.5);
    h.set(kParamDeclick, 0.7);
    h.set(kParamHum, 1.0);
    h.set(kParamSpectral, 0.4);
    h.set(kParamDepth, 0.8);
    const std::int64_t start = 480000; // the clip sits at 10 s on the timeline
    analyzeWith(h, x, start);
    CHECK(h.proc->core().state() == State::PlanReady);
    h.press(kParamRender);
    CHECK(h.waitFor(State::Rendered, 180.0));
    // play the clip again: the plugin outputs the render, which equals the app engine on the same settings
    const auto played = h.run(x, start, true);
    Settings s;
    s.slot[kSlotDenoise] = 0.6;
    s.slot[kSlotDeclip] = 0.5;
    s.slot[kSlotDeclick] = 0.7;
    s.slot[kSlotHum] = 1.0;
    s.slot[kSlotSpectral] = 0.4;
    s.depth = 0.8;
    const auto cs = RenderCore::toContinuum(s);
    auto plan = cw::continuum::analyze(x, cs);
    CHECK(plan.has_value() && cw::continuum::approve(*plan, "all").has_value());
    auto res = cw::continuum::execute(x, *plan, cs);
    CHECK(res.has_value());
    CHECK(same(played, f32(res->restored)));
    // measured meters reach the controller through the read-only parameters
    CHECK(h.outputs.count(kOutDnaPass) == 1);
    CHECK(std::abs(h.outputs[kOutState] - 7.0 / 8.0) < 1e-9);
    CHECK(h.outputs[kOutPlaying] > 0.5);
    INFO("meters: DNA pass %.2f margin %.2f budget %.2f change(norm) %.2f", h.outputs[kOutDnaPass], h.outputs[kOutDnaMargin],
         h.outputs[kOutBudgetUsed], h.outputs[kOutChange]);
    INFO("SDR vs clean: before %.2f dB, after %.2f dB", cw::validation::sdrDb(song.clean, x), cw::validation::sdrDb(song.clean, played));
    // OUTPUT GAIN +6 dB scales the output exactly
    h.set(kParamGain, gainNormFromDb(6.0));
    const auto louder = h.run(x, start, true);
    const float g = static_cast<float>(std::pow(10.0, 6.0 / 20.0));
    double maxErr = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x.frames(); ++i)
            maxErr = std::max(maxErr, std::abs(louder.channel(c)[i] - static_cast<double>(static_cast<float>(played.channel(c)[i]) * g)));
    CHECK(maxErr == 0.0);
    h.set(kParamGain, 0.5);
    // MONITOR = REMOVED outputs restored - original
    h.set(kParamMonitor, 1.0);
    const auto removed = h.run(x, start, true);
    maxErr = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x.frames(); ++i)
            maxErr = std::max(maxErr, std::abs(removed.channel(c)[i] - static_cast<double>(static_cast<float>(played.channel(c)[i]) -
                                                                                           static_cast<float>(x.channel(c)[i]))));
    CHECK(maxErr == 0.0);
    h.set(kParamMonitor, 0.0);
    // BYPASS after a render: input again, bit for bit
    h.set(kParamBypass, 1.0);
    CHECK(same(h.run(x, start, true), x));
}

TEST(plugin_every_module_control_reaches_its_engine) {
    // For each module control: only that control up -> the Continuum plan has that engine on and every other
    // Render module "switched off by you". Proves each knob is wired to its own engine.
    const struct { ParamID id; const char* slot; } map[] = {{kParamDenoise, "denoise"}, {kParamDeclip, "declip"}, {kParamDeclick, "declick"},
                                                           {kParamHum, "hum"}, {kParamSpectral, "spectral"}};
    const auto x = f32(cw::bench::makeLabSong(6.0, kFs, 9).damaged);
    for (const auto& m : map) {
        Host h;
        h.set(m.id, 1.0);
        h.set(kParamDepth, 1.0);
        (void)analyzeWith(h, x, 0);
        // rebuild the plan the plugin made, from the settings the processor actually holds
        Settings s;
        s.depth = 1.0;
        for (const auto& o : map) {
            const int idx = o.id == kParamDenoise ? kSlotDenoise : o.id == kParamDeclip ? kSlotDeclip : o.id == kParamDeclick ? kSlotDeclick
                            : o.id == kParamHum ? kSlotHum : kSlotSpectral;
            s.slot[static_cast<std::size_t>(idx)] = o.id == m.id ? 1.0 : 0.0;
        }
        const auto cs = RenderCore::toContinuum(s);
        auto plan = cw::continuum::analyze(x, cs);
        CHECK(plan.has_value());
        const std::string pluginPlan = h.proc->core().snapshot().planText;
        CHECK(pluginPlan == cw::continuum::toPlainText(*plan));
        for (const auto& a : plan->actions) {
            const bool isThis = a.id == m.slot;
            const bool off = a.abstainReason == "switched off by you";
            if (isThis) CHECK(!off);
            else CHECK(off);
        }
        INFO("%s knob -> engine '%s' on, all other modules off", m.slot, m.slot);
    }
}

TEST(plugin_clean_mode_and_budget_guard_reach_continuum) {
    Settings s;
    s.depth = 1.0;
    s.slot[kSlotSpectral] = 1.0;
    s.deep = false;
    s.budgetGuard = true;
    auto a = RenderCore::toContinuum(s);
    CHECK(!a.deepSpectral);
    CHECK(a.budget == cw::budget::Level::Normal);
    s.deep = true;
    s.budgetGuard = false;
    a = RenderCore::toContinuum(s);
    CHECK(a.deepSpectral);
    CHECK(a.budget == cw::budget::Level::Off);
    // and through the host: the processor hands these switches to the core on ANALYZE
    Host h;
    h.set(kParamDeep, 1.0);
    h.set(kParamGuard, 0.0);
    h.set(kParamSpectral, 1.0);
    h.set(kParamDepth, 1.0);
    const auto x = f32(cw::bench::makeLabSong(4.0, kFs, 3).damaged);
    const std::string planText = analyzeWith(h, x, 0);
    auto plan = cw::continuum::analyze(x, a);
    CHECK(plan.has_value());
    CHECK(planText == cw::continuum::toPlainText(*plan));
}

// PRIVATE BUILD: GAP METHOD, AI REBUILD and the AI pack folder are host parameters / project state, and they survive a
// save + reload; a version-1 project (the free Render's layout) still loads with both new controls off.
TEST(private_gap_ai_and_pack_folder_round_trip_through_state) {
    Host a;
    a.set(kParamGapMethod, listNorm(3, kGapMethods));
    a.set(kParamAiRecipe, listNorm(2, kAiChoices));
    a.set(kParamDepth, 0.7);
    a.runSilence(1);
    const std::string dir = "C:/Users/Steve/AI Rebuild \xc3\xa9";
    a.proc->core().setAiPackDir(dir);
    CHECK(a.proc->settingsForTest().gapMethod == 3);
    CHECK(a.proc->settingsForTest().aiRecipe == 2);
    auto* mem = new MemoryStream();
    CHECK(a.proc->getState(mem) == kResultOk);
    int64 pos = 0;
    mem->seek(0, IBStream::kIBSeekSet, &pos);
    Host b;
    CHECK(b.proc->setState(mem) == kResultOk);
    CHECK(b.proc->settingsForTest().gapMethod == 3);
    CHECK(b.proc->settingsForTest().aiRecipe == 2);
    CHECK(std::abs(b.proc->settingsForTest().depth - 0.7) < 1e-9);
    CHECK(b.proc->core().aiPackDir() == dir);
    mem->release();

    // version 1 layout: 13 values, no folder
    auto* v1 = new MemoryStream();
    {
        IBStreamer w(v1, kLittleEndian);
        w.writeInt32u(1);
        w.writeInt32(13);
        for (int i = 0; i < 13; ++i) w.writeDouble(i == kParamGain ? 0.5 : (i == kParamGuard ? 1.0 : 0.0));
    }
    v1->seek(0, IBStream::kIBSeekSet, &pos);
    Host c;
    CHECK(c.proc->setState(v1) == kResultOk);
    CHECK(c.proc->settingsForTest().gapMethod == 0);
    CHECK(c.proc->settingsForTest().aiRecipe == 0);
    CHECK(c.proc->core().aiPackDir().empty());
    v1->release();
}
