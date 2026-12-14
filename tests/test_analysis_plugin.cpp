// HEM Analysis Meters - drives the real VST3 processor like a host does and proves every control is wired.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Host simulation: 48 kHz, 256-sample blocks, a main stereo input plus the "Original (side-chain)" input, parameter
// changes sent through IParameterChanges exactly as a DAW sends them, and the processor's display messages received
// through a connection point the way the plugin's own controller receives them.
#include "AnalysisProcessor.h"
#include "AllocCounter.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"

#include "base/source/fobject.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::analysis;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

// Receives what the processor sends to its controller.
class Peer : public FObject, public IConnectionPoint {
public:
    tresult PLUGIN_API connect(IConnectionPoint*) override { return kResultOk; }
    tresult PLUGIN_API disconnect(IConnectionPoint*) override { return kResultOk; }
    tresult PLUGIN_API notify(IMessage* m) override {
        if (!m || std::strcmp(m->getMessageID(), kMsgDisplay) != 0) return kResultFalse;
        IAttributeList* a = m->getAttributes();
        const void* d = nullptr;
        uint32 n = 0;
        if (a->getBinary("live", d, n) == kResultOk && n == kLiveFloats * sizeof(float)) {
            live = unpackLive(static_cast<const float*>(d));
            gotLive = true;
        }
        if (a->getBinary("snap", d, n) == kResultOk && n % sizeof(float) == 0) {
            gotSnap = unpackSnapshot(static_cast<const float*>(d), n / sizeof(float), snap);
            if (a->getBinary("dnaWorst", d, n) == kResultOk && d) snap.dnaWorst.assign(static_cast<const char*>(d), n);
            if (a->getBinary("otherWorst", d, n) == kResultOk && d) snap.budgetOtherWorst.assign(static_cast<const char*>(d), n);
        }
        return kResultOk;
    }
    Live live;
    Snapshot snap;
    bool gotLive = false, gotSnap = false;
    OBJ_METHODS(Peer, FObject)
    REFCOUNT_METHODS(FObject)
    DEFINE_INTERFACES
    DEF_INTERFACE(IConnectionPoint)
    END_DEFINE_INTERFACES(FObject)
};

struct Host {
    HostApplication app;
    AnalysisProcessor* proc = nullptr;
    Peer* peer = nullptr;
    std::map<ParamID, double> pending;
    bool sideActive;
    explicit Host(bool side = true) : sideActive(side) {
        proc = new AnalysisProcessor();
        proc->initialize(static_cast<IHostApplication*>(&app));
        peer = new Peer();
        proc->connect(peer);
        SpeakerArrangement ins[2] = {SpeakerArr::kStereo, SpeakerArr::kStereo};
        SpeakerArrangement st = SpeakerArr::kStereo;
        proc->setBusArrangements(ins, 2, &st, 1);
        proc->activateBus(kAudio, kInput, 1, side ? 1 : 0);
        ProcessSetup setup{kRealtime, kSample32, kBlock, kFs};
        proc->setupProcessing(setup);
        proc->setActive(true);
        proc->setProcessing(true);
    }
    ~Host() {
        proc->setProcessing(false);
        proc->setActive(false);
        proc->disconnect(peer);
        proc->terminate();
        proc->release();
        peer->release();
    }
    void set(ParamID id, double v) { pending[id] = v; }
    struct Run {
        cw::AudioBuffer out;
        std::uint64_t allocs = 0;
        double seconds = 0.0;
    };
    Run run(const cw::AudioBuffer& in, const cw::AudioBuffer* side) {
        const std::size_t n = in.frames();
        Run r;
        r.out = cw::AudioBuffer(2, n, kFs);
        std::vector<float> l(kBlock), rr(kBlock), sl(kBlock), sr(kBlock), ol(kBlock), orr(kBlock);
        for (std::size_t p = 0; p < n; p += kBlock) {
            const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
            for (int i = 0; i < f; ++i) {
                const std::size_t q = p + static_cast<std::size_t>(i);
                l[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(0)[q]);
                rr[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(1)[q]);
                sl[static_cast<std::size_t>(i)] = side ? static_cast<float>(side->channel(0)[q]) : 0.0f;
                sr[static_cast<std::size_t>(i)] = side ? static_cast<float>(side->channel(1)[q]) : 0.0f;
            }
            float* ins[2] = {l.data(), rr.data()};
            float* sides[2] = {sl.data(), sr.data()};
            float* outs[2] = {ol.data(), orr.data()};
            AudioBusBuffers ib[2]{}, ob{};
            ib[0].numChannels = 2;
            ib[0].channelBuffers32 = ins;
            ib[1].numChannels = 2;
            ib[1].channelBuffers32 = sides; // hosts hand over the side-chain buffers whether the bus is active or not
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
            d.numInputs = 2;
            d.numOutputs = 1;
            d.inputs = ib;
            d.outputs = &ob;
            d.inputParameterChanges = &inChanges;
            d.outputParameterChanges = &outChanges;
            const auto t0 = std::chrono::steady_clock::now();
            {
                hemtest::AllocScope scope;
                proc->process(d);
                r.allocs += scope.count();
            }
            r.seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            for (int i = 0; i < f; ++i) {
                r.out.channel(0)[p + static_cast<std::size_t>(i)] = ol[static_cast<std::size_t>(i)];
                r.out.channel(1)[p + static_cast<std::size_t>(i)] = orr[static_cast<std::size_t>(i)];
            }
        }
        return r;
    }
    void request(bool snap) {
        HostMessage* m = new HostMessage();
        m->setMessageID(kMsgDisplayRequest);
        m->getAttributes()->setInt("snap", snap ? 1 : 0);
        proc->notify(m);
        m->release();
    }
    void reset() {
        HostMessage* m = new HostMessage();
        m->setMessageID(kMsgReset);
        proc->notify(m);
        m->release();
    }
};

cw::AudioBuffer f32(const cw::AudioBuffer& b) {
    cw::AudioBuffer r = b;
    for (int c = 0; c < r.channels(); ++c)
        for (auto& v : r.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return r;
}
bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}
// what the engine itself outputs for REF TONE BALANCE g / MONITOR (float maths, same as the core)
cw::AudioBuffer expected(const cw::AudioBuffer& x, const cw::AudioBuffer& o, double g, bool monitor) {
    cw::AudioBuffer y(2, x.frames(), kFs);
    const float gf = static_cast<float>(g);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x.frames(); ++i) {
            const float a = static_cast<float>(x.channel(c)[i]), b = static_cast<float>(o.channel(c)[i]);
            y.channel(c)[i] = monitor ? static_cast<double>(a - b) : g >= 1.0 ? static_cast<double>(b) : static_cast<double>(a + gf * (b - a));
        }
    return y;
}
} // namespace

TEST(analysis_plugin_default_load_and_bypass_are_the_input) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 3.0, 61));
    const auto o = f32(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 3.0, 62));
    Host h;
    INFO("reported latency %u samples, tail %u", h.proc->getLatencySamples(), h.proc->getTailSamples());
    CHECK(h.proc->getLatencySamples() == 0u);
    const auto r = h.run(x, &o);
    INFO("default load with an original on the side-chain: output %s the input; %llu allocations in process()",
         same(r.out, x) ? "is bit for bit" : "DIFFERS from", static_cast<unsigned long long>(r.allocs));
    CHECK(same(r.out, x));
    CHECK(r.allocs == 0);
    h.set(kParamBalance, 1.0);
    h.set(kParamMonitor, 1.0);
    h.set(kParamBypass, 1.0);
    const auto b = h.run(x, &o);
    INFO("BYPASS with REF TONE BALANCE 100 %% and MONITOR on: output %s the input", same(b.out, x) ? "is bit for bit" : "DIFFERS from");
    CHECK(same(b.out, x));
}

TEST(analysis_plugin_balance_and_monitor_reach_the_engine) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 2.0, 71));
    const auto o = f32(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 2.0, 72));
    {
        Host h;
        h.set(kParamBalance, 1.0);
        const auto r = h.run(x, &o);
        INFO("REF TONE BALANCE 100 %%: output %s the side-chain original", same(r.out, o) ? "is bit for bit" : "DIFFERS from");
        CHECK(same(r.out, o));
    }
    {
        Host h;
        h.set(kParamBalance, 0.37);
        const auto r = h.run(x, &o);
        const bool ok = same(r.out, expected(x, o, 0.37, false));
        INFO("REF TONE BALANCE 37 %%: output %s input + 0.37 (original - input)", ok ? "equals" : "DIFFERS from");
        CHECK(ok);
        CHECK(!same(r.out, x));
    }
    {
        Host h;
        h.set(kParamMonitor, 1.0);
        // the side-chain counts as live once a non-silent block has arrived, so skip the first block in the comparison
        const auto r = h.run(x, &o);
        const auto e = expected(x, o, 0.0, true);
        std::size_t diff = 0;
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = kBlock; i < x.frames(); ++i) diff += r.out.channel(c)[i] != e.channel(c)[i];
        INFO("MONITOR (RESIDUAL ONLY): %zu samples differ from input - original after the first block", diff);
        CHECK(diff == 0);
    }
    {
        Host h(false); // side-chain bus not activated by the host
        h.set(kParamBalance, 1.0);
        const auto r = h.run(x, &o);
        INFO("side-chain bus inactive, REF TONE BALANCE 100 %%: output %s the input", same(r.out, x) ? "stays bit for bit" : "CHANGED from");
        CHECK(same(r.out, x));
        h.set(kParamMonitor, 1.0);
        const auto m = h.run(x, &o);
        double e = 0.0;
        for (int c = 0; c < 2; ++c)
            for (double v : m.out.channel(c)) e += v * v;
        INFO("side-chain bus inactive, MONITOR on: output energy %.3g (silent: there is no original)", e);
        CHECK(e == 0.0);
    }
}

TEST(analysis_plugin_display_messages_carry_the_measured_values) {
    auto orig = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 9.0, 81));
    auto proc = orig;
    cw::lab::ClickSpec cs;
    (void)cw::lab::injectClicks(proc, cs, 7);
    proc = f32(proc);
    Host h;
    (void)h.run(proc, &orig);
    for (int i = 0; i < 600 && h.proc->core().snapshot().count == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(25));
    h.request(true);
    const Live direct = h.proc->core().live();
    const Snapshot ds = h.proc->core().snapshot();
    INFO("message: live %s, snapshot %s (analysis #%d)", h.peer->gotLive ? "received" : "MISSING", h.peer->gotSnap ? "received" : "MISSING", h.peer->snap.count);
    CHECK(h.peer->gotLive && h.peer->gotSnap);
    const Live& L = h.peer->live;
    INFO("panel values: integrated %.2f LUFS (engine %.2f), short-term %.2f, momentary %.2f, peak %.2f dBFS, crest %.1f dB, residual %.1f dB, "
         "original %s, %.2f s measured",
         L.integratedLufs, direct.integratedLufs, L.shortLufs, L.momentaryLufs, L.peakDb, L.crestDb, L.residualDb, L.original ? "yes" : "no", L.seconds);
    CHECK(std::abs(L.integratedLufs - direct.integratedLufs) < 1e-4);
    CHECK(std::abs(L.peakDb - direct.peakDb) < 1e-4);
    CHECK(L.original);
    const Snapshot& S = h.peer->snap;
    INFO("snapshot via message: %zu clicks, %zu clip runs, DNA %s %s %.3f, budget band %.3f dB other %.3f (%s); engine: %zu clicks, DNA %.3f, band %.3f",
         S.clicks, S.clipRuns, S.dnaPass ? "PASS" : "FAIL", S.dnaWorst.c_str(), S.dnaWorstRatio, S.bandDb, S.budgetOtherSpent,
         S.budgetOtherWorst.c_str(), ds.clicks, ds.dnaWorstRatio, ds.bandDb);
    CHECK(S.valid && S.count == ds.count && S.clicks == ds.clicks && S.clipRuns == ds.clipRuns);
    CHECK(S.dnaJudged && S.budgetJudged && S.dnaWorst == ds.dnaWorst && S.budgetOtherWorst == ds.budgetOtherWorst);
    CHECK(std::abs(S.dnaWorstRatio - ds.dnaWorstRatio) < 1e-5 * std::max(1.0, ds.dnaWorstRatio));
    CHECK(std::abs(S.bandDb - ds.bandDb) < 1e-5);
    CHECK(S.mapDb.size() == ds.mapDb.size() && S.specOrig.size() == ds.specOrig.size() && S.specResidual.size() == ds.specResidual.size());
    CHECK(S.clicks > 0);
    // RESET MAX / HOLD: the audio thread starts again from zero on its next block
    h.reset();
    (void)h.run(cw::AudioBuffer(2, static_cast<std::size_t>(0.5 * kFs), kFs), nullptr);
    h.request(false);
    INFO("after RESET + 0.5 s of silence: %.2f s measured, peak %.1f dBFS, integrated %.1f LUFS", h.peer->live.seconds, h.peer->live.peakDb,
         h.peer->live.integratedLufs);
    CHECK(std::abs(h.peer->live.seconds - 0.5) < 0.01);
    CHECK(h.peer->live.peakDb <= -119.0);
    CHECK(h.peer->live.integratedLufs <= -69.9);
}

TEST(analysis_plugin_display_controls_change_what_is_shown) {
    // METER SCALE x TIME WINDOW: every one of the 16 positions shows a different measured quantity
    Live L;
    L.momentaryLufs = -14.1;
    L.fastLufs = -14.6;
    L.shortLufs = -15.2;
    L.integratedLufs = -16.3;
    L.rmsWinDb = {-20.3, -19.7, -21.9, -18.1};
    L.peakWinDb = {-1.2, -2.6, -0.4, -3.8};
    std::vector<double> seen;
    for (int sc = 0; sc < 4; ++sc)
        for (int w = 0; w < 4; ++w) {
            const double n[2] = {sc / 3.0, w / 3.0};
            const auto r = reading(L, static_cast<MeterScale>(scaleFromNorm(n[0])), static_cast<TimeWindow>(windowFromNorm(n[1])));
            seen.push_back(r.value);
        }
    std::sort(seen.begin(), seen.end());
    const auto distinct = static_cast<std::size_t>(std::unique(seen.begin(), seen.end()) - seen.begin());
    INFO("METER SCALE x TIME WINDOW: %zu distinct readings out of 16", distinct);
    CHECK(distinct == 16);
    // DNA WEIGHTING: IEC 61672 reference values
    const double a100 = weightingDb(Weighting::A, 100.0), c100 = weightingDb(Weighting::C, 100.0), a1k = weightingDb(Weighting::A, 1000.0);
    const double m4k = weightingDb(Weighting::Musical, 4000.0);
    INFO("A-weight 100 Hz %.2f dB (IEC -19.1), 1 kHz %.2f dB (0), C-weight 100 Hz %.2f dB (IEC -0.3), MUSICAL 4 kHz %+.1f dB", a100, a1k, c100, m4k);
    CHECK(std::abs(a100 + 19.1) < 0.1 && std::abs(a1k) < 0.05 && std::abs(c100 + 0.3) < 0.1 && std::abs(m4k - 6.0) < 1e-9);
    CHECK(weightingDb(static_cast<Weighting>(weightingFromNorm(kDefaults[kParamWeighting])), 100.0) == 0.0);
    // BUDGET TARGET: the band item's share follows the knob, the other items keep the app's limits
    Snapshot s;
    s.budgetJudged = true;
    s.bandDb = 1.5;
    s.budgetOtherSpent = 0.4;
    bool bw = false;
    const double at05 = budgetSpent(s, targetFromNorm(0.0), &bw);
    const double at10 = budgetSpent(s, targetFromNorm(kDefaults[kParamTarget]));
    const double at30 = budgetSpent(s, targetFromNorm(1.0));
    INFO("band change 1.5 dB: BUDGET %.0f %% at 0.5 dB, %.0f %% at 1.0 dB (app Normal), %.0f %% at 3.0 dB", at05 * 100.0, at10 * 100.0, at30 * 100.0);
    CHECK(bw && std::abs(at05 - 3.0) < 1e-9 && std::abs(at10 - 1.5) < 1e-9 && std::abs(at30 - 0.5) < 1e-9);
    CHECK(std::abs(targetFromNorm(kDefaults[kParamTarget]) - 1.0) < 1e-12);
}

TEST(analysis_plugin_state_round_trip_and_cpu) {
    Host h;
    const double v[kNumParams] = {1.0, 2.0 / 3.0, 0.0, 0.8, 1.0, 0.0, 1.0, 0.25};
    for (int i = 0; i < kNumParams; ++i) h.set(static_cast<ParamID>(i), v[i]);
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 0.1, 91));
    (void)h.run(x, &x);
    auto* ms = new MemoryStream();
    CHECK(h.proc->getState(ms) == kResultOk);
    ms->seek(0, IBStream::kIBSeekSet, nullptr);
    Host h2;
    CHECK(h2.proc->setState(ms) == kResultOk);
    auto* ms2 = new MemoryStream();
    h2.proc->getState(ms2);
    int64 a = 0, b = 0;
    ms->tell(&a);
    ms2->tell(&b);
    const bool ok = a == b && std::memcmp(ms->getData(), ms2->getData(), static_cast<std::size_t>(a)) == 0;
    INFO("state of all %d controls: %s", kNumParams, ok ? "restored exactly" : "DIFFERS");
    CHECK(ok);
    ms->release();
    ms2->release();
    // CPU of the audio thread (the 8 s analyses run on their own thread)
    const auto y = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 6.0, 92));
    Host h3;
    const auto r = h3.run(y, &y);
    const double secs = static_cast<double>(y.frames()) / kFs;
    INFO("audio thread CPU %.2f %% of one core at 48 kHz / 256 (stereo + side-chain), %llu allocations", 100.0 * r.seconds / secs,
         static_cast<unsigned long long>(r.allocs));
    CHECK(r.allocs == 0);
    CHECK(r.seconds / secs < 0.05);
}
