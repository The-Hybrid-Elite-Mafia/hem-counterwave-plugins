// HEM CounterWave Render - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, transport playing with project positions, parameter changes sent
// through IParameterChanges exactly as a DAW sends them (buttons pressed and released, knobs set, bypass, gain).
#include "RenderProcessor.h"
#include "tests/TestHarness.h"

#include "core/benchmark/Benchmark.h"
#include "core/lab/DegradationLab.h"
#include "engines/dereverb/Dereverb.h"
#include "core/numerics/Stft.h"
#include "core/continuum/Continuum.h"
#include "core/validation/Validation.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <chrono>
#include <cstdio>
#include <complex>
#include <random>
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
                                                           {kParamHum, "hum"}, {kParamSpectral, "spectral"},
                                                           {kParamSpace, "dereverb"}};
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
                            : o.id == kParamHum ? kSlotHum : o.id == kParamSpace ? kSlotSpace : kSlotSpectral;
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

// ------------------------------------------------------------------------------------------------ SPACE RECLAIM
// Ground truth from the app's own Space Reclaim test (tests/integration/test_space_reclaim.cpp, app v1.3.0): a dry
// stereo lab mix through a known room (direct + 6 coherent early reflections + a diffuse late tail from 48 ms,
// independent per channel, T60 1.2 s). Target = the dry mix through the first 48 ms only, so all late tail is defect.
namespace {
std::vector<double> convolveFft(const std::vector<double>& x, const std::vector<double>& h) {
    std::size_t n = 4;
    while (n < x.size() + h.size()) n *= 2;
    cw::stft::FftPlan plan(n);
    std::vector<std::complex<double>> X(n), H(n);
    for (std::size_t i = 0; i < x.size(); ++i) X[i] = x[i];
    for (std::size_t i = 0; i < h.size(); ++i) H[i] = h[i];
    plan.forward(X);
    plan.forward(H);
    for (std::size_t i = 0; i < n; ++i) X[i] *= H[i];
    plan.inverse(X);
    std::vector<double> y(x.size());
    for (std::size_t i = 0; i < y.size(); ++i) y[i] = X[i].real();
    return y;
}

struct RoomScene { cw::AudioBuffer wet, target; };

RoomScene makeRoomScene(double t60, std::uint64_t seed, double seconds) {
    const auto m = cw::lab::makeClean(cw::lab::Material::Mix, kFs, seconds, seed);
    cw::AudioBuffer dry(2, m.size(), kFs);
    for (std::size_t i = 0; i < m.size(); ++i) {
        dry.channel(0)[i] = 0.75 * m[i];
        dry.channel(1)[i] = 0.65 * m[i];
    }
    const std::size_t L = static_cast<std::size_t>(1.5 * t60 * kFs), start = static_cast<std::size_t>(0.048 * kFs);
    std::mt19937_64 rng(seed + 99);
    std::normal_distribution<double> nd(0.0, 1.0);
    RoomScene sc{cw::AudioBuffer(2, dry.frames(), kFs), cw::AudioBuffer(2, dry.frames(), kFs)};
    for (int c = 0; c < 2; ++c) {
        std::vector<double> h(L, 0.0);
        double e = 0.0;
        for (std::size_t i = start; i < L; ++i) {
            h[i] = nd(rng) * std::pow(10.0, -3.0 * (static_cast<double>(i) / kFs) / t60);
            e += h[i] * h[i];
        }
        const double g = std::sqrt(1.0 / e);
        for (auto& v : h) v *= g;
        h[0] = 1.0;
        const double refl[6][2] = {{0.007, 0.45}, {0.012, -0.35}, {0.018, 0.3}, {0.025, -0.25}, {0.031, 0.2}, {0.040, 0.15}};
        for (const auto& rf : refl) h[static_cast<std::size_t>(rf[0] * kFs)] += rf[1];
        sc.wet.channel(c) = convolveFft(dry.channel(c), h);
        sc.target.channel(c) = convolveFft(dry.channel(c), std::vector<double>(h.begin(), h.begin() + static_cast<std::ptrdiff_t>(start)));
    }
    // keep the room mix under full scale like a real song
    double peak = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : sc.wet.channel(c)) peak = std::max(peak, std::fabs(v));
    for (int c = 0; c < 2; ++c) {
        for (auto& v : sc.wet.channel(c)) v *= 0.5 / peak;
        for (auto& v : sc.target.channel(c)) v *= 0.5 / peak;
    }
    return sc;
}

double errDbTo(const cw::AudioBuffer& y, const cw::AudioBuffer& t) {
    double e = 0.0, p = 0.0;
    for (int c = 0; c < y.channels(); ++c)
        for (std::size_t i = 0; i < y.frames(); ++i) {
            const double d = y.channel(c)[i] - t.channel(c)[i];
            e += d * d;
            p += t.channel(c)[i] * t.channel(c)[i];
        }
    return 10.0 * std::log10(std::max(e / p, 1e-300));
}
} // namespace

TEST(plugin_space_reclaim_knob_reaches_app_engine_and_shortens_tails) {
    const auto sc = makeRoomScene(1.2, 11, 8.0);
    const auto x = f32(sc.wet);
    // knob at 0: the slot is switched off and nothing about the reverb is touched
    {
        Settings s0;
        s0.depth = 1.0;
        const auto c0 = RenderCore::toContinuum(s0);
        CHECK(c0.skip.count("dereverb") == 1);
    }
    Host h;
    h.set(kParamSpace, 1.0);
    h.set(kParamDepth, 1.0);
    const std::string planText = analyzeWith(h, x, 0);
    CHECK(h.proc->core().state() == State::PlanReady);
    Settings s;
    s.depth = 1.0;
    s.slot[kSlotSpace] = 1.0;
    const auto cs = RenderCore::toContinuum(s);
    CHECK(cs.allowReverbReduction && cs.forceReverbReduction);
    auto plan = cw::continuum::analyze(x, cs);
    CHECK(plan.has_value());
    CHECK(planText == cw::continuum::toPlainText(*plan));
    bool proposed = false;
    for (const auto& a : plan->actions) {
        if (a.id == std::string("dereverb")) proposed = a.proposed;
        else CHECK(a.abstainReason == "switched off by you");
    }
    CHECK(proposed);
    h.press(kParamRender);
    CHECK(h.waitFor(State::Rendered, 300.0));
    const auto played = h.run(x, 0, true);
    CHECK(cw::continuum::approve(*plan, "all").has_value());
    auto res = cw::continuum::execute(x, *plan, cs);
    CHECK(res.has_value());
    CHECK(same(played, f32(res->restored)));
    const double before = errDbTo(x, sc.target), after = errDbTo(played, sc.target);
    INFO("room T60 1.2 s: late-tail error %.2f dB -> %.2f dB (improvement %.2f dB); %s", before, after, before - after,
         h.proc->core().snapshot().status.c_str());
    {   // the app engine alone on the same clip, and the same Continuum run without the Correction Budget (diagnostic)
        cw::dereverb::DereverbEngine e;
        (void)e.configure(kFs, 2);
        (void)e.setParameter("force", 1.0);
        (void)e.setParameter("strength", 100.0);
        e.setBypassed(false);
        const auto d = e.detect(x);
        cw::AudioBuffer out;
        (void)e.process(x, d, out);
        auto cs2 = cs;
        cs2.budget = cw::budget::Level::Off;
        auto plan2 = cw::continuum::analyze(x, cs2);
        (void)cw::continuum::approve(*plan2, "all");
        auto res2 = cw::continuum::execute(x, *plan2, cs2);
        INFO("engine alone: %.2f dB; Render with BUDGET GUARD off: %.2f dB", errDbTo(out, sc.target), errDbTo(res2->restored, sc.target));
        for (const auto& st : res->stages)
            if (st.id == "dereverb")
                INFO("Musical DNA guard on the dereverb stage: protected regions restored %s, strength kept %.0f %%", st.masked ? "yes" : "no",
                     st.weightScale * 100.0);
    }
    // The Musical DNA guard (always on, as in the app) holds part of the cut back on this lab mix, so the gain is
    // smaller than the bare engine's (about 1.8 dB): gate below the measured 0.57 dB.
    CHECK(before - after > 0.4);
    // DEPTH 0 with the knob up: nothing changes
    Host z;
    z.set(kParamSpace, 1.0);
    z.set(kParamDepth, 0.0);
    (void)analyzeWith(z, x, 0);
    CHECK(z.proc->core().state() != State::PlanReady || z.proc->core().snapshot().actionsProposed == 0);
    CHECK(same(z.run(x, 0, true), x));
}
