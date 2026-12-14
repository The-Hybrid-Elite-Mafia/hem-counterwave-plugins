// HEM Declip Live - verification of the low-latency engine against the app's stage 5b (declipRuns, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - DRY / WET 0 % (default load) and BYPASS are the input delayed by the reported latency, bit for bit; DELTA LISTEN
//     at 0 % is silence; the latency is confirmed with an impulse
//   - on the app's own declip test material (lab voice / mix / plucks scaled so the clip level lands at 0.99 full
//     scale, hard-clipped 3 and 6 dB under their peak) the live engine at the app settings (AUTO, HARD, PUNCH 100 %,
//     HF RESTORE 6, MIX 100 %) gives the same samples as the app's stage 5b; SDR against the unclipped original is
//     reported for the input, the app, the live engine and (for reference) the app's heavier A-SPADE declipper
//   - unclipped material is not touched
//   - every control changes the output; process() never allocates; CPU at 48 kHz / 256-sample blocks
#include "AllocCounter.h"
#include "DeclipCore.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"
#include "engines/clean/CleanStages.h"
#include "engines/declip/Declip.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

using hem::declip::DeclipCore;
using hem::declip::Settings;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-300)); }

struct Run {
    cw::AudioBuffer out;
    std::uint64_t allocs = 0, runs = 0;
    double seconds = 0.0;
    float maxRepair = 0.0f, maxBudget = 0.0f, maxOutDb = -120.0f, levelDb = -120.0f;
    std::size_t latency = 0;
};
Run stream(const cw::AudioBuffer& in, const Settings& s, bool listen = false, bool bypass = false) {
    DeclipCore core;
    core.prepare(kFs, 2);
    const std::size_t lat = core.latencySamples();
    const std::size_t n = in.frames() + lat;
    Run r;
    r.latency = lat;
    cw::AudioBuffer raw(2, n, kFs);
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
        r.maxRepair = std::max(r.maxRepair, core.repairDb());
        r.maxBudget = std::max(r.maxBudget, core.budgetUsed());
        r.maxOutDb = std::max(r.maxOutDb, core.outputPeakDb());
        r.levelDb = std::max(r.levelDb, core.clipLevelDb());
        for (int i = 0; i < f; ++i) {
            raw.channel(0)[p + static_cast<std::size_t>(i)] = ol[static_cast<std::size_t>(i)];
            raw.channel(1)[p + static_cast<std::size_t>(i)] = orr[static_cast<std::size_t>(i)];
        }
    }
    r.runs = core.runsRepaired();
    r.out = cw::AudioBuffer(2, in.frames(), kFs);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < in.frames(); ++i) r.out.channel(c)[i] = raw.channel(c)[i + lat];
    return r;
}

bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}
std::size_t differing(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    std::size_t n = 0;
    for (int c = 0; c < a.channels(); ++c)
        for (std::size_t i = 0; i < a.frames(); ++i) n += a.channel(c)[i] != b.channel(c)[i];
    return n;
}
double sdr(const cw::AudioBuffer& ref, const cw::AudioBuffer& est) {
    double s = 0.0, e = 0.0;
    for (int c = 0; c < ref.channels(); ++c)
        for (std::size_t i = 0; i < ref.frames(); ++i) {
            const double d = ref.channel(c)[i] - est.channel(c)[i];
            s += ref.channel(c)[i] * ref.channel(c)[i];
            e += d * d;
        }
    return db(s / std::max(e, 1e-300));
}
cw::AudioBuffer f32(cw::AudioBuffer b) {
    for (int c = 0; c < b.channels(); ++c)
        for (auto& v : b.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return b;
}

struct Case {
    cw::AudioBuffer clean, clipped;
};
// The app's declip test: clean lab material scaled so that clipping clipDb under its peak lands at 0.99 full scale.
Case clipCase(cw::lab::Material m, double clipDb, double seconds = 4.0) {
    Case k;
    auto c = cw::lab::makeCleanStereo(m, kFs, seconds, 93);
    double peak = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (double v : c.channel(ch)) peak = std::max(peak, std::fabs(v));
    const double t = 0.99;
    const double g = t / (peak * std::pow(10.0, clipDb / 20.0));
    for (int ch = 0; ch < 2; ++ch)
        for (auto& v : c.channel(ch)) v *= g;
    k.clean = f32(c);
    k.clipped = k.clean;
    const double tf = static_cast<double>(static_cast<float>(t));
    for (int ch = 0; ch < 2; ++ch)
        for (auto& v : k.clipped.channel(ch)) v = std::clamp(v, -tf, tf);
    return k;
}
cw::AudioBuffer appStage5b(const cw::AudioBuffer& in, std::size_t* runs = nullptr) {
    cw::AudioBuffer out = in;
    std::size_t total = 0;
    for (int c = 0; c < out.channels(); ++c) total += cw::clean::declipRuns(out.channel(c), static_cast<std::size_t>(0.002 * kFs), 1.0).runsRepaired;
    if (runs) *runs = total;
    return f32(out);
}
cw::AudioBuffer appSpade(const cw::AudioBuffer& in) {
    const auto cfg = cw::declip::configForRate(kFs);
    cw::AudioBuffer out = in;
    for (int c = 0; c < out.channels(); ++c) {
        const auto a = cw::declip::analyzeClipping(in.channel(c), cfg);
        if (a.clipped()) out.channel(c) = cw::declip::spadeDeclip(in.channel(c), a, cfg);
    }
    return f32(out);
}
Settings appSettings() {
    Settings s;
    s.mix = 1.0;
    return s;
}
} // namespace

TEST(declip_default_bypass_listen_are_exact_and_latency_is_true) {
    const auto k = clipCase(cw::lab::Material::HarmonicVoice, -6.0);
    Settings s; // default load: DRY / WET 0 %
    auto r = stream(k.clipped, s);
    INFO("latency %zu samples (%.2f ms) = 2 ms run limit + 512 context + 1", r.latency, 1000.0 * static_cast<double>(r.latency) / kFs);
    CHECK(r.latency == 96u + 512u + 1u);
    INFO("DRY / WET 0 %%: output == input delayed by the latency: %s, %llu allocations", same(r.out, k.clipped) ? "bit for bit" : "DIFFERS",
         static_cast<unsigned long long>(r.allocs));
    CHECK(same(r.out, k.clipped));
    CHECK(r.allocs == 0);
    auto b = stream(k.clipped, appSettings(), false, true);
    INFO("BYPASS at 100 %%: %s", same(b.out, k.clipped) ? "bit for bit the delayed input" : "DIFFERS");
    CHECK(same(b.out, k.clipped));
    auto li = stream(k.clipped, s, true);
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : li.out.channel(c)) e += v * v;
    INFO("DELTA LISTEN at 0 %%: energy %.3g (silence)", e);
    CHECK(e == 0.0);
    // impulse: comes out exactly latency samples later
    cw::AudioBuffer imp(2, 4096, kFs);
    imp.channel(0)[100] = 0.5;
    imp.channel(1)[100] = 0.5;
    auto ir = stream(imp, appSettings());
    CHECK(ir.out.channel(0)[100] == 0.5 && ir.out.channel(1)[100] == 0.5);
}

TEST(declip_matches_app_stage5b) {
    for (auto m : {cw::lab::Material::HarmonicVoice, cw::lab::Material::Mix, cw::lab::Material::PluckedString}) {
        for (double clipDb : {-3.0, -6.0}) {
            const auto k = clipCase(m, clipDb);
            std::size_t appRuns = 0;
            const auto app = appStage5b(k.clipped, &appRuns);
            const auto live = stream(k.clipped, appSettings());
            const auto sp = appSpade(k.clipped);
            const std::size_t diffs = differing(app, live.out);
            const double s0 = sdr(k.clean, k.clipped), sa = sdr(k.clean, app), sl = sdr(k.clean, live.out), ss = sdr(k.clean, sp);
            INFO("%-15s clip %+.0f dB: runs app %zu / live %llu; samples differing from the app %zu; SDR in %.1f -> app %.1f, live %.1f dB "
                 "(A-SPADE %.1f); restored peaks up to %.1f dB over the level; output peak %+.1f dBFS; budget used %.0f %%",
                 cw::lab::toString(m), clipDb, appRuns, static_cast<unsigned long long>(live.runs), diffs, s0, sa, sl, ss, live.maxRepair,
                 live.maxOutDb, live.maxBudget * 100.0);
            if (diffs) {
                for (int c = 0; c < 2; ++c)
                    for (std::size_t i = 0; i < app.frames(); ++i)
                        if (app.channel(c)[i] != live.out.channel(c)[i]) INFO("  ch %d sample %zu: in %.6f app %.6f live %.6f", c, i, k.clipped.channel(c)[i], app.channel(c)[i], live.out.channel(c)[i]);
            }
            CHECK(diffs == 0);
            CHECK(static_cast<std::size_t>(live.runs) == appRuns);
            CHECK(live.maxBudget < 1.0f); // the default 3 dB budget never held a repair back here
            CHECK(sl == sa); // same samples, same SDR (on the 1-run pluck case neither engine improves the SDR)
        }
    }
}

TEST(declip_leaves_unclipped_material_alone) {
    for (auto m : {cw::lab::Material::HarmonicVoice, cw::lab::Material::Mix, cw::lab::Material::PluckedString, cw::lab::Material::HiHats}) {
        auto c = cw::lab::makeCleanStereo(m, kFs, 4.0, 2026);
        double peak = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (double v : c.channel(ch)) peak = std::max(peak, std::fabs(v));
        for (int ch = 0; ch < 2; ++ch)
            for (auto& v : c.channel(ch)) v *= 0.99 / peak; // peak at 0.99 full scale, not clipped
        c = f32(c);
        std::size_t appRuns = 0;
        const auto app = appStage5b(c, &appRuns);
        const auto live = stream(c, appSettings());
        INFO("%-15s unclipped at 0.99 FS: samples changed app %zu, live %zu; live == app: %s", cw::lab::toString(m), differing(app, c),
             differing(live.out, c), same(app, live.out) ? "yes" : "NO");
        CHECK(same(app, live.out));
        CHECK(differing(live.out, c) == 0);
    }
}

TEST(declip_every_control_changes_the_output) {
    const auto k = clipCase(cw::lab::Material::HarmonicVoice, -6.0);
    const auto base = stream(k.clipped, appSettings()).out;
    struct C { const char* name; Settings s; bool listen; };
    std::vector<C> cases;
    auto add = [&](const char* name, auto fn, bool listen = false) {
        Settings s = appSettings();
        fn(s);
        cases.push_back({name, s, listen});
    };
    add("DRY / WET 50 %", [](Settings& s) { s.mix = 0.5; });
    add("AUTO THRESH off, -9 dB", [](Settings& s) { s.autoThresh = false; s.thresholdDb = -9.0; });
    add("CLIP THRESHOLD -9 dB vs -3 dB", [](Settings& s) { s.autoThresh = false; s.thresholdDb = -3.0; });
    add("REPAIR CURVE SOFT", [](Settings& s) { s.curve = 0; });
    add("REPAIR CURVE LINEAR", [](Settings& s) { s.curve = 1; });
    add("PUNCH / TRANSIENT 0 %", [](Settings& s) { s.punch = 0.0; });
    add("PUNCH / TRANSIENT 30 %", [](Settings& s) { s.punch = 0.3; });
    add("HF RESTORE 0 (order 8)", [](Settings& s) { s.arOrder = 8; });
    add("HF RESTORE 10 (order 48)", [](Settings& s) { s.arOrder = 48; });
    add("OUTPUT TRIM -3 dB", [](Settings& s) { s.trimDb = -3.0; });
    add("BUDGET LIMIT 0.5 dB", [](Settings& s) { s.budgetDb = 0.5; });
    add("PEAK LOCK (from the start)", [](Settings& s) { s.lock = true; });
    add("DELTA LISTEN", [](Settings&) {}, true);
    for (const auto& c : cases) {
        const auto r = stream(k.clipped, c.s, c.listen);
        double e = 0.0, eb = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (std::size_t i = 0; i < base.frames(); ++i) {
                const double d = r.out.channel(ch)[i] - base.channel(ch)[i];
                e += d * d;
                eb += base.channel(ch)[i] * base.channel(ch)[i];
            }
        INFO("%-30s output moved %.1f dB re the signal; SDR %.1f dB; runs %llu; budget used up to %.0f %%", c.name, db(e / eb),
             sdr(k.clean, r.out), static_cast<unsigned long long>(r.runs), r.maxBudget * 100.0);
        CHECK(e > 0.0);
    }
}

TEST(declip_cpu_and_realtime_safety) {
    const auto k = clipCase(cw::lab::Material::Mix, -6.0, 8.0);
    const auto r = stream(k.clipped, appSettings());
    const double audio = static_cast<double>(k.clipped.frames()) / kFs;
    INFO("CPU %.2f %% of one core at 48 kHz / 256 (stereo mix clipped 6 dB, %llu runs repaired), %llu allocations in process()",
         100.0 * r.seconds / audio, static_cast<unsigned long long>(r.runs), static_cast<unsigned long long>(r.allocs));
    CHECK(r.allocs == 0);
    CHECK(r.seconds / audio < 0.25);
}
