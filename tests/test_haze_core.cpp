// HEM Haze Clean - verification of the streaming engine against the app's stage 2 (shimmerHazeGains, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - HAZE DEPTH 0 (default load), MIX 0 and BYPASS are the input delayed by the reported latency, bit for bit;
//     LISTEN at depth 0 is silence; the latency is confirmed with an impulse
//   - on the app's own test (lab mix / voice + haze and shimmer at -24 dB) the live engine removes about as much as
//     the app's stage 2 at the Gentle and Deep strengths, and leaves the body (150 Hz-2 kHz) alone (< -40 dB)
//   - clean mix, voice, hi-hats and plucked strings: change reported next to the app's
//   - every control changes the output; process() never allocates; CPU at 48 kHz / 256-sample blocks
#include "AllocCounter.h"
#include "HazeCore.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"
#include "core/lab/SpectralDefects.h"
#include "engines/clean/AutoChain.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

using hem::haze::HazeCore;
using hem::haze::Settings;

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
    cw::AudioBuffer out, raw;
    std::uint64_t allocs = 0;
    double seconds = 0.0;
    float maxRed = 0.0f, maxBudget = 0.0f, maxShimmer = 0.0f;
};
Run stream(const cw::AudioBuffer& in, const Settings& s, bool listen = false, bool bypass = false) {
    HazeCore core;
    core.prepare(kFs, 2);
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
        r.maxRed = std::max(r.maxRed, core.reductionDb());
        r.maxBudget = std::max(r.maxBudget, core.budgetUsed());
        r.maxShimmer = std::max(r.maxShimmer, core.shimmerIndex());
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
double changeDb(const cw::AudioBuffer& in, const cw::AudioBuffer& out, double lo = 20.0, double hi = 20000.0) {
    return db(cw::lab::bandEnergy(diff(out, in), lo, hi) / cw::lab::bandEnergy(in, 20.0, 20000.0));
}
bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}

cw::AudioBuffer runApp(const cw::AudioBuffer& in, cw::clean::Preset p, double* strength) {
    auto s = cw::clean::presetSettings(p);
    for (int k = 1; k <= 5; ++k) s.enableStage[k] = (k == 2);
    cw::AudioBuffer out;
    auto r = cw::clean::runAutoChain(in, s, out);
    CHECK(r.has_value());
    if (r && strength) *strength = r->stageStrength[0];
    return out;
}

struct Dirty {
    cw::AudioBuffer clean, dirty;
};
Dirty hazeCase(cw::lab::Material m, double levelDb = -24.0) {
    Dirty d;
    d.clean = f32(cw::lab::makeCleanStereo(m, kFs, 8.0, 2026));
    d.dirty = d.clean;
    cw::lab::addInto(d.dirty, cw::lab::makeHaze(d.clean, levelDb, 11));
    cw::lab::addInto(d.dirty, cw::lab::makeShimmer(d.clean, levelDb, 12));
    d.dirty = f32(d.dirty);
    return d;
}
} // namespace

TEST(haze_default_bypass_mix0_listen_are_exact_and_latency_is_true) {
    const auto k = hazeCase(cw::lab::Material::HarmonicVoice);
    Settings flat;
    auto r = stream(k.dirty, flat);
    INFO("HAZE DEPTH 0: output == input delayed by the latency: %s, %llu allocations", same(r.out, k.dirty) ? "bit for bit" : "DIFFERS",
         static_cast<unsigned long long>(r.allocs));
    CHECK(same(r.out, k.dirty));
    CHECK(r.allocs == 0);
    Settings deep;
    deep.depth = 1.0;
    auto b = stream(k.dirty, deep, false, true);
    INFO("BYPASS with HAZE DEPTH 100 %%: %s", same(b.out, k.dirty) ? "bit for bit" : "DIFFERS");
    CHECK(same(b.out, k.dirty));
    Settings m0 = deep;
    m0.mix = 0.0;
    auto m = stream(k.dirty, m0);
    INFO("MIX 0 %% with HAZE DEPTH 100 %%: %s", same(m.out, k.dirty) ? "bit for bit" : "DIFFERS");
    CHECK(same(m.out, k.dirty));
    auto li = stream(k.dirty, flat, true, false);
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : li.raw.channel(c)) e += v * v;
    CHECK(e == 0.0);
    cw::AudioBuffer imp(2, 20000, kFs);
    imp.channel(0)[1000] = 0.5f;
    imp.channel(1)[1000] = 0.5f;
    HazeCore core;
    core.prepare(kFs, 2);
    auto ri = stream(imp, Settings{});
    std::size_t at = 0;
    for (std::size_t i = 0; i < ri.raw.frames(); ++i)
        if (ri.raw.channel(0)[i] != 0.0) { at = i; break; }
    INFO("reported latency %zu samples (%.1f ms), impulse out at +%zu", core.latencySamples(), 1000.0 * static_cast<double>(core.latencySamples()) / kFs, at - 1000);
    CHECK(at - 1000 == core.latencySamples());
}

TEST(haze_matches_app_stage2_on_haze_and_shimmer) {
    for (auto m : {cw::lab::Material::Mix, cw::lab::Material::HarmonicVoice}) {
        const auto k = hazeCase(m);
        for (auto p : {cw::clean::Preset::GentleClean, cw::clean::Preset::DeepClean}) {
            double strength = 0.0;
            const auto app = runApp(k.dirty, p, &strength);
            Settings s;
            s.depth = strength;
            const auto live = stream(k.dirty, s);
            const double ra = removalDb(k.clean, k.dirty, app, 3000.0, 16000.0);
            const double rl = removalDb(k.clean, k.dirty, live.out, 3000.0, 16000.0);
            const double ba = changeDb(k.dirty, app, 150.0, 2000.0), bl = changeDb(k.dirty, live.out, 150.0, 2000.0);
            INFO("%-15s %-12s (strength %.2f) haze+shimmer error 3-16 kHz reduced: app %.2f dB, live %.2f dB; body change app %.1f, live %.1f dB; shimmer index up to %.2f",
                 cw::lab::toString(m), cw::clean::presetSettings(p).presetName.c_str(), strength, ra, rl, ba, bl, live.maxShimmer);
            CHECK(rl > ra - 0.5);
            CHECK(bl < -40.0);
        }
    }
}

TEST(haze_on_clean_material) {
    for (auto m : {cw::lab::Material::Mix, cw::lab::Material::HarmonicVoice, cw::lab::Material::HiHats, cw::lab::Material::PluckedString}) {
        const auto c = f32(cw::lab::makeCleanStereo(m, kFs, 8.0, 2026));
        double strength = 0.0;
        const auto app = runApp(c, cw::clean::Preset::DeepClean, &strength);
        Settings s;
        s.depth = 1.0;
        const auto live = stream(c, s);
        INFO("clean %-15s Deep: change app %.1f dB, live %.1f dB re signal (app strength after back-off %.2f)", cw::lab::toString(m),
             changeDb(c, app), changeDb(c, live.out), strength);
        CHECK(changeDb(c, live.out) < changeDb(c, app) + 3.0);
    }
}

TEST(haze_every_control_changes_the_output) {
    const auto k = hazeCase(cw::lab::Material::HarmonicVoice);
    Settings base;
    base.depth = 1.0;
    const auto ref = stream(k.dirty, base);
    INFO("base (depth 100 %%): removed %.2f dB 3-16 kHz", removalDb(k.clean, k.dirty, ref.out, 3000.0, 16000.0));
    struct C { const char* name; Settings s; bool listen; };
    std::vector<C> cs;
    auto mk = [&](const char* n, auto f, bool listen = false) { Settings s = base; f(s); cs.push_back({n, s, listen}); };
    mk("HAZE DEPTH 50 %", [](Settings& s) { s.depth = 0.5; });
    mk("THRESHOLD +6 dB", [](Settings& s) { s.thresholdDb = 6.0; });
    mk("THRESHOLD -6 dB", [](Settings& s) { s.thresholdDb = -6.0; });
    mk("HF FOCUS 10 kHz", [](Settings& s) { s.focusHz = 10000.0; });
    mk("TRANSIENT PRESERVE 0 %", [](Settings& s) { s.transient = 0.0; });
    mk("TRANSIENT PRESERVE 100 %", [](Settings& s) { s.transient = 1.0; });
    mk("SMOOTHING FAST", [](Settings& s) { s.smoothRadius = 0; });
    mk("SMOOTHING DEEP", [](Settings& s) { s.smoothRadius = 2; });
    mk("MODE MANUAL", [](Settings& s) { s.autoMode = false; });
    mk("MIX 50 %", [](Settings& s) { s.mix = 0.5; });
    mk("AUTO CLEAN 0.5 dB", [](Settings& s) { s.budget = true; s.budgetDb = 0.5; });
    mk("LISTEN", [](Settings&) {}, true);
    for (const auto& c : cs) {
        auto r = stream(k.dirty, c.s, c.listen);
        const double moved = db(cw::lab::bandEnergy(diff(r.out, ref.out), 20.0, 20000.0) / cw::lab::bandEnergy(k.dirty, 20.0, 20000.0));
        INFO("%-26s output moved %.1f dB re signal; removed %.2f dB 3-16 kHz; budget used %.0f %%", c.name, moved,
             c.listen ? 0.0 : removalDb(k.clean, k.dirty, r.out, 3000.0, 16000.0), r.maxBudget * 100.0);
        CHECK(cw::lab::bandEnergy(diff(r.out, ref.out), 20.0, 20000.0) > 0.0);
        if (std::strcmp(c.name, "AUTO CLEAN 0.5 dB") == 0) CHECK(r.maxBudget <= 1.0001f);
    }
}

TEST(haze_cpu_and_realtime_safety) {
    const auto k = hazeCase(cw::lab::Material::Mix);
    Settings s;
    s.depth = 1.0;
    s.smoothRadius = 2;
    s.budget = true;
    auto r = stream(k.dirty, s);
    const double audio = static_cast<double>(r.out.frames()) / kFs;
    INFO("CPU %.1f %% of one core at 48 kHz / 256 (stereo, DEEP smoothing, AUTO CLEAN), %llu allocations in process(), HF reduction up to %.1f dB",
         100.0 * r.seconds / audio, static_cast<unsigned long long>(r.allocs), r.maxRed);
    CHECK(r.allocs == 0);
    CHECK(r.seconds / audio < 0.5);
}
