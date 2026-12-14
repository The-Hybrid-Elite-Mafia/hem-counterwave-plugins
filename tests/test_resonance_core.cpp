// HEM Resonance Guard - verification of the streaming engine against the app's stage 4 (resonanceGains, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - DEPTH 0 (default load) and BYPASS are the input delayed by the reported latency, bit for bit; LISTEN at DEPTH 0
//     is silence; the latency is confirmed with an impulse
//   - on the app's own test (lab mix + a ringing whistle at 3150 Hz, -14 dB) the live engine removes as much of the
//     whistle as the app's stage 4 at the Gentle and Deep settings (runAutoChain with only stage 4 on)
//   - clean mix, voice and plucked strings are left alone (app gate: change < -40 dB re signal)
//   - every control changes the output; process() never allocates; CPU at 48 kHz / 256-sample blocks
#include "AllocCounter.h"
#include "ResonanceCore.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"
#include "core/lab/SpectralDefects.h"
#include "engines/clean/AutoChain.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

using hem::res::Band;
using hem::res::ResonanceCore;
using hem::res::Settings;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

cw::AudioBuffer f32(cw::AudioBuffer b) {
    for (int c = 0; c < b.channels(); ++c)
        for (auto& v : b.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return b;
}

struct Run {
    cw::AudioBuffer out; // already shifted back by the latency (aligned with the input)
    cw::AudioBuffer raw; // as the host hears it (delayed)
    std::uint64_t allocs = 0;
    double seconds = 0.0;
    float maxGr = 0.0f, maxBudget = 0.0f;
    int maxCount = 0;
};
Run stream(const cw::AudioBuffer& in, const Settings& s, int half = 12, bool listen = false, bool bypass = false) {
    ResonanceCore core;
    core.prepare(kFs, 2, half);
    const std::size_t lat = core.latencySamples();
    const std::size_t n = in.frames() + lat;
    Run r;
    r.raw = cw::AudioBuffer(2, n, kFs);
    std::vector<float> l(kBlock), rr(kBlock), ol(kBlock), orr(kBlock);
    for (std::size_t p = 0; p < n; p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
        for (int i = 0; i < f; ++i) {
            const std::size_t q = p + static_cast<std::size_t>(i);
            l[static_cast<std::size_t>(i)] = q < in.frames() ? static_cast<float>(in.channel(0)[q]) : 0.0f;
            rr[static_cast<std::size_t>(i)] = q < in.frames() ? static_cast<float>(in.channel(1)[q]) : 0.0f;
        }
        const float* ins[2] = {l.data(), rr.data()};
        float* outs[2] = {ol.data(), orr.data()};
        const auto t0 = std::chrono::steady_clock::now();
        {
            hemtest::AllocScope scope;
            core.process(ins, outs, 2, f, s, listen, bypass);
            r.allocs += scope.count();
        }
        r.seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        r.maxGr = std::max(r.maxGr, core.reductionDb());
        r.maxBudget = std::max(r.maxBudget, core.budgetUsed());
        r.maxCount = std::max(r.maxCount, core.resonanceCount());
        for (int i = 0; i < f; ++i) {
            r.raw.channel(0)[p + static_cast<std::size_t>(i)] = ol[static_cast<std::size_t>(i)];
            r.raw.channel(1)[p + static_cast<std::size_t>(i)] = orr[static_cast<std::size_t>(i)];
        }
    }
    r.out = cw::AudioBuffer(2, in.frames(), kFs);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < in.frames(); ++i) r.out.channel(c)[i] = r.raw.channel(c)[i + lat];
    return r;
}

cw::AudioBuffer diff(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    cw::AudioBuffer d(a.channels(), a.frames(), a.sampleRate());
    for (int c = 0; c < a.channels(); ++c)
        for (std::size_t i = 0; i < a.frames(); ++i) d.channel(c)[i] = a.channel(c)[i] - b.channel(c)[i];
    return d;
}
double removalDb(const cw::AudioBuffer& clean, const cw::AudioBuffer& dirty, const cw::AudioBuffer& out, double lo, double hi) {
    return db(cw::lab::bandEnergy(diff(dirty, clean), lo, hi) / cw::lab::bandEnergy(diff(out, clean), lo, hi));
}
double changeDb(const cw::AudioBuffer& in, const cw::AudioBuffer& out) {
    return db(cw::lab::bandEnergy(diff(out, in), 20.0, 20000.0) / cw::lab::bandEnergy(in, 20.0, 20000.0));
}
bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}

cw::clean::ChainSettings onlyStage4(cw::clean::Preset p) {
    auto s = cw::clean::presetSettings(p);
    for (int k = 1; k <= 5; ++k) s.enableStage[k] = (k == 4);
    return s;
}
cw::AudioBuffer runApp(const cw::AudioBuffer& in, cw::clean::Preset p) {
    cw::AudioBuffer out;
    auto r = cw::clean::runAutoChain(in, onlyStage4(p), out);
    CHECK(r.has_value());
    return out;
}
Settings liveFor(cw::clean::Preset p) { // the app preset's stage-4 values
    const auto a = cw::clean::presetSettings(p);
    Settings s;
    s.depth = a.strength * a.stageScale[2];
    s.thresholdDb = a.resonanceThresholdDb;
    return s;
}

struct Whistle {
    cw::AudioBuffer clean, dirty;
};
Whistle whistleCase(cw::lab::Material m, double hz, double levelDb, double start, double dur) {
    Whistle w;
    w.clean = f32(cw::lab::makeCleanStereo(m, kFs, 8.0, 2026));
    w.dirty = w.clean;
    cw::lab::addInto(w.dirty, cw::lab::makeWhistle(w.clean, hz, levelDb, start, dur));
    w.dirty = f32(w.dirty);
    return w;
}
} // namespace

TEST(res_default_bypass_listen_are_exact_and_latency_is_true) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 4.0, 7));
    for (int half : {12, 6}) {
        Settings flat;
        auto r = stream(x, flat, half);
        INFO("half-window %d: DEPTH 0 output == input delayed by the latency: %s, %llu allocations", half, same(r.out, x) ? "bit for bit" : "DIFFERS",
             static_cast<unsigned long long>(r.allocs));
        CHECK(same(r.out, x));
        CHECK(r.allocs == 0);
        Settings deep = liveFor(cw::clean::Preset::DeepClean);
        auto b = stream(x, deep, half, false, true);
        INFO("half-window %d: BYPASS with DEPTH 100 %%: %s", half, same(b.out, x) ? "bit for bit" : "DIFFERS");
        CHECK(same(b.out, x));
        auto li = stream(x, flat, half, true, false);
        double e = 0.0;
        for (int c = 0; c < 2; ++c)
            for (double v : li.raw.channel(c)) e += v * v;
        CHECK(e == 0.0);
    }
    // impulse: the reported latency is where the impulse comes out
    for (int half : {12, 6}) {
        cw::AudioBuffer imp(2, 20000, kFs);
        imp.channel(0)[1000] = 0.5f;
        imp.channel(1)[1000] = 0.5f;
        ResonanceCore core;
        core.prepare(kFs, 2, half);
        auto r = stream(imp, Settings{}, half);
        std::size_t at = 0;
        for (std::size_t i = 0; i < r.raw.frames(); ++i)
            if (r.raw.channel(0)[i] != 0.0) { at = i; break; }
        INFO("half-window %d: reported latency %zu samples (%.1f ms), impulse out at +%zu", half, core.latencySamples(),
             1000.0 * static_cast<double>(core.latencySamples()) / kFs, at - 1000);
        CHECK(at - 1000 == core.latencySamples());
    }
}

TEST(res_matches_app_stage4_on_ringing_whistles) {
    struct W { cw::lab::Material m; double hz, lvl, start, dur; const char* name; };
    const W cases[] = {
        {cw::lab::Material::Mix, 3150.0, -14.0, 2.0, 4.0, "mix + 3150 Hz whistle -14 dB (app test)"},
        {cw::lab::Material::Mix, 4400.0, -16.0, 1.0, 5.0, "mix + 4400 Hz whistle -16 dB"},
        {cw::lab::Material::HarmonicVoice, 7200.0, -18.0, 1.5, 5.0, "voice + 7200 Hz whistle -18 dB"},
    };
    for (const W& w : cases) {
        const auto k = whistleCase(w.m, w.hz, w.lvl, w.start, w.dur);
        for (auto p : {cw::clean::Preset::GentleClean, cw::clean::Preset::DeepClean}) {
            const auto app = runApp(k.dirty, p);
            const auto live = stream(k.dirty, liveFor(p));
            const double ra = removalDb(k.clean, k.dirty, app, w.hz - 150.0, w.hz + 150.0);
            const double rl = removalDb(k.clean, k.dirty, live.out, w.hz - 150.0, w.hz + 150.0);
            // outside the whistle band: what each one changed
            const auto lo = [&](const cw::AudioBuffer& o) {
                return db((cw::lab::bandEnergy(diff(o, k.dirty), 20.0, w.hz - 400.0) + cw::lab::bandEnergy(diff(o, k.dirty), w.hz + 400.0, 20000.0)) /
                          cw::lab::bandEnergy(k.dirty, 20.0, 20000.0));
            };
            INFO("%-34s %-12s whistle removed: app %.1f dB, live %.1f dB; change elsewhere app %.1f, live %.1f dB; deepest cut %.1f dB, budget used %.0f %%",
                 w.name, cw::clean::presetSettings(p).presetName.c_str(), ra, rl, lo(app), lo(live.out), live.maxGr, live.maxBudget * 100.0);
            CHECK(rl > ra - 1.0);
            CHECK(lo(live.out) < -40.0);
        }
    }
}

TEST(res_leaves_clean_material_alone) {
    for (auto m : {cw::lab::Material::Mix, cw::lab::Material::HarmonicVoice, cw::lab::Material::PluckedString}) {
        const auto c = f32(cw::lab::makeCleanStereo(m, kFs, 8.0, 2026));
        const auto app = runApp(c, cw::clean::Preset::DeepClean);
        const auto live = stream(c, liveFor(cw::clean::Preset::DeepClean));
        INFO("clean %-15s Deep settings: change app %.1f dB, live %.1f dB re signal", cw::lab::toString(m), changeDb(c, app), changeDb(c, live.out));
        CHECK(changeDb(c, live.out) < -40.0);
    }
}

TEST(res_every_control_changes_the_output) {
    const auto k = whistleCase(cw::lab::Material::Mix, 3150.0, -14.0, 2.0, 4.0);
    Settings base = liveFor(cw::clean::Preset::DeepClean);
    const auto ref = stream(k.dirty, base);
    INFO("base (Deep): whistle removed %.1f dB, deepest cut %.1f dB, %d notch(es)", removalDb(k.clean, k.dirty, ref.out, 3000.0, 3300.0), ref.maxGr, ref.maxCount);
    struct C { const char* name; Settings s; int half; bool listen; };
    std::vector<C> cs;
    auto mk = [&](const char* n, auto f, int half = 12, bool listen = false) { Settings s = base; f(s); cs.push_back({n, s, half, listen}); };
    mk("DEPTH 50 %", [](Settings& s) { s.depth = 0.5; });
    mk("THRESHOLD 12 dB", [](Settings& s) { s.thresholdDb = 12.0; });
    mk("SENSITIVITY 0 % (25 dB)", [](Settings& s) { s.medianMarginDb = 25.0; });
    mk("BAND SELECT HIGH 8-12 kHz", [](Settings& s) { s.band = Band::High; });
    mk("BAND SELECT WIDE", [](Settings& s) { s.band = Band::Wide; s.medianMarginDb = 8.0; });
    mk("SHARPNESS broad (3 bins)", [](Settings& s) { s.widthBins = 3.0; });
    mk("SHARPNESS narrow (0)", [](Settings& s) { s.widthBins = 0.0; });
    mk("RECOVERY fast (0.60)", [](Settings& s) { s.release = 0.60; });
    mk("BUDGET LIMIT 0.5 dB + broad", [](Settings& s) { s.budgetDb = 0.5; s.widthBins = 3.0; });
    mk("LOCK", [](Settings& s) { s.lock = true; });
    mk("DETECTION FAST", [](Settings&) {}, 6);
    mk("LISTEN", [](Settings&) {}, 12, true);
    for (const auto& c : cs) {
        auto r = stream(k.dirty, c.s, c.half, c.listen);
        const double moved = db(cw::lab::bandEnergy(diff(r.out, ref.out), 20.0, 20000.0) / cw::lab::bandEnergy(k.dirty, 20.0, 20000.0));
        INFO("%-28s output moved %.1f dB re signal; whistle removed %.1f dB; budget used %.0f %%", c.name, moved,
             c.listen ? 0.0 : removalDb(k.clean, k.dirty, r.out, 3000.0, 3300.0), r.maxBudget * 100.0);
        CHECK(cw::lab::bandEnergy(diff(r.out, ref.out), 20.0, 20000.0) > 0.0);
    }
    // BUDGET LIMIT caps the counted loss
    Settings b = base;
    b.widthBins = 3.0;
    b.budgetDb = 0.5;
    auto rb = stream(k.dirty, b);
    INFO("BUDGET 0.5 dB with broad notches: budget used peaks at %.0f %%", rb.maxBudget * 100.0);
    CHECK(rb.maxBudget <= 1.0001f);
}

TEST(res_cpu_and_realtime_safety) {
    const auto k = whistleCase(cw::lab::Material::Mix, 3150.0, -14.0, 2.0, 4.0);
    for (Band band : {Band::All, Band::Wide}) {
        Settings s = liveFor(cw::clean::Preset::DeepClean);
        s.band = band;
        auto r = stream(k.dirty, s);
        const double audio = static_cast<double>(r.out.frames()) / kFs;
        INFO("%s band: CPU %.1f %% of one core at 48 kHz / 256 (stereo), %llu allocations in process()", band == Band::All ? "ALL" : "WIDE",
             100.0 * r.seconds / audio, static_cast<unsigned long long>(r.allocs));
        CHECK(r.allocs == 0);
        CHECK(r.seconds / audio < 0.5);
    }
}
