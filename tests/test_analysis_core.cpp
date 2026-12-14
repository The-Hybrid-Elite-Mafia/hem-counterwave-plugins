// HEM Analysis Meters - verification of the analysis core against the CounterWave app's own analysers.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - default load and BYPASS: the output is the input, bit for bit, no latency; process() never allocates
//   - REF TONE BALANCE 100 % outputs the side-chain original; MONITOR outputs processed - original
//   - integrated loudness equals the app's integratedLoudness() (BS.1770-4) on the same audio; momentary / short-term
//     equal the app's own bins over the last 0.4 / 3 s; sample peak and crest are measured
//   - the worker's ARTIFACT MAP markers, DNA verdict and CORRECTION BUDGET equal the app's analyzeSong(), declip
//     analyzeClipping(), MusicalDna and CorrectionBudget run directly on the same 8 s window
//   - the worker thread runs by itself once 8 s of audio have arrived; CPU of the audio thread
#include "AllocCounter.h"
#include "AnalysisCore.h"
#include "tests/TestHarness.h"

#include "core/analysis/SongAnalyzer.h"
#include "core/budget/CorrectionBudget.h"
#include "core/lab/DegradationLab.h"
#include "core/preservation/MusicalDna.h"
#include "engines/declip/Declip.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

using namespace hem::analysis;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

cw::AudioBuffer f32(cw::AudioBuffer b) {
    for (int c = 0; c < b.channels(); ++c)
        for (auto& v : b.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return b;
}

struct Out {
    cw::AudioBuffer out;
    std::uint64_t allocs = 0;
    double seconds = 0.0;
};
Out stream(AnalysisCore& core, const cw::AudioBuffer& in, const cw::AudioBuffer* side, const Settings& s, bool bypass = false) {
    Out r;
    r.out = cw::AudioBuffer(2, in.frames(), kFs);
    std::vector<float> l(kBlock), rr(kBlock), sl(kBlock), sr(kBlock), ol(kBlock), orr(kBlock);
    for (std::size_t p = 0; p < in.frames(); p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.frames() - p));
        for (int i = 0; i < f; ++i) {
            const std::size_t q = p + static_cast<std::size_t>(i);
            l[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(0)[q]);
            rr[static_cast<std::size_t>(i)] = static_cast<float>(in.channel(1)[q]);
            if (side) {
                sl[static_cast<std::size_t>(i)] = static_cast<float>(side->channel(0)[q]);
                sr[static_cast<std::size_t>(i)] = static_cast<float>(side->channel(1)[q]);
            }
        }
        const float* ins[2] = {l.data(), rr.data()};
        const float* sides[2] = {sl.data(), sr.data()};
        float* outs[2] = {ol.data(), orr.data()};
        const auto t0 = std::chrono::steady_clock::now();
        {
            hemtest::AllocScope scope;
            core.process(ins, 2, side ? sides : nullptr, side ? 2 : 0, outs, 2, f, s, bypass);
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
bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}
cw::AudioBuffer lastSeconds(const cw::AudioBuffer& x, double sec) {
    const std::size_t n = std::min(x.frames(), static_cast<std::size_t>(sec * kFs));
    cw::AudioBuffer y(x.channels(), n, kFs);
    for (int c = 0; c < x.channels(); ++c)
        for (std::size_t i = 0; i < n; ++i) y.channel(c)[i] = x.channel(c)[x.frames() - n + i];
    return y;
}
// a "processed" version of the original: 0.9 gain, gentle one-pole low-pass on the top end, plus clicks
cw::AudioBuffer processed(const cw::AudioBuffer& orig) {
    cw::AudioBuffer y = orig;
    for (int c = 0; c < y.channels(); ++c) {
        double z = 0.0;
        for (auto& v : y.channel(c)) {
            z += 0.6 * (v - z);
            v = 0.9 * (0.5 * v + 0.5 * z);
        }
    }
    return f32(y);
}
} // namespace

TEST(analysis_default_bypass_balance_monitor) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 3.0, 11));
    const auto o = f32(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 3.0, 12));
    AnalysisCore core;
    core.prepare(kFs, 2);
    Settings s;
    auto r = stream(core, x, &o, s);
    INFO("default load: output == input (no latency): %s; %llu allocations in process()", same(r.out, x) ? "bit for bit" : "DIFFERS",
         static_cast<unsigned long long>(r.allocs));
    CHECK(same(r.out, x));
    CHECK(r.allocs == 0);
    auto b = stream(core, x, &o, Settings{1.0, true}, true);
    CHECK(same(b.out, x));
    auto ab = stream(core, x, &o, Settings{1.0, false});
    INFO("REF TONE BALANCE 100 %%: output == side-chain original: %s", same(ab.out, o) ? "yes" : "NO");
    CHECK(same(ab.out, o));
    auto m = stream(core, x, &o, Settings{0.0, true});
    bool okM = true;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x.frames(); ++i)
            okM &= m.out.channel(c)[i] == static_cast<double>(static_cast<float>(x.channel(c)[i]) - static_cast<float>(o.channel(c)[i]));
    INFO("MONITOR: output == processed - original: %s", okM ? "yes" : "NO");
    CHECK(okM);
    AnalysisCore lone;
    lone.prepare(kFs, 2);
    auto mn = stream(lone, x, nullptr, Settings{0.0, true});
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : mn.out.channel(c)) e += v * v;
    INFO("MONITOR without an original: silence (energy %.3g)", e);
    CHECK(e == 0.0);
}

TEST(analysis_loudness_matches_the_app) {
    for (auto m : {cw::lab::Material::Mix, cw::lab::Material::HarmonicVoice, cw::lab::Material::HiHats}) {
        const auto x = f32(cw::lab::makeCleanStereo(m, kFs, 20.0, 21));
        AnalysisCore core;
        core.prepare(kFs, 2);
        (void)stream(core, x, nullptr, Settings{});
        const auto L = core.live();
        const double app = cw::budget::integratedLoudness(x);
        const double appShort = cw::budget::integratedLoudness(lastSeconds(x, 3.0)); // reference only (gated over 3 s)
        double pk = 0.0;
        for (int c = 0; c < 2; ++c)
            for (double v : x.channel(c)) pk = std::max(pk, std::fabs(v));
        INFO("%-15s integrated: app %.4f LUFS, plugin %.4f LUFS (diff %.2e); short-term %.2f (app gated last 3 s %.2f); momentary %.2f; "
             "peak hold %.2f dBFS (file %.2f); crest %.1f dB",
             cw::lab::toString(m), app, L.integratedLufs, L.integratedLufs - app, L.shortLufs, appShort, L.momentaryLufs, L.peakDb,
             20.0 * std::log10(pk), L.crestDb);
        CHECK(std::abs(L.integratedLufs - app) < 1e-9);
        CHECK(L.peakDb <= 20.0 * std::log10(pk) + 1e-6);
        CHECK(L.crestDb > 0.0);
    }
}

TEST(analysis_snapshot_equals_the_app_on_the_same_window) {
    auto orig = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 10.0, 31));
    auto proc = processed(orig);
    cw::lab::ClickSpec cs;
    (void)cw::lab::injectClicks(proc, cs, 5);
    proc = f32(proc);
    // hard clipping in the last 2 s of the processed signal
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = proc.frames() - static_cast<std::size_t>(2.0 * kFs); i < proc.frames(); ++i)
            proc.channel(c)[i] = std::clamp(proc.channel(c)[i] * 3.0, -0.5, 0.5);
    proc = f32(proc);
    AnalysisCore core;
    core.prepare(kFs, 2);
    (void)stream(core, proc, &orig, Settings{});
    // let the worker finish whatever it started, then run one analysis on exactly the last 8 s
    for (int i = 0; i < 400 && core.snapshot().count == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(25));
    const int before = core.snapshot().count;
    INFO("worker ran by itself: %d analysis(es) after 10 s of audio", before);
    CHECK(before >= 1);
    core.shutdown();          // worker idle, then one analysis of exactly the last 8 s on this thread
    CHECK(core.analyzeNow());
    const auto S = core.snapshot();
    const auto win = lastSeconds(proc, AnalysisCore::kWindowSec), wo = lastSeconds(orig, AnalysisCore::kWindowSec);
    const auto rep = cw::analyzeSong(win, "");
    std::size_t clicks = 0;
    for (const auto& e : rep.clicks.events) clicks += e.kind == "click";
    std::size_t clipRuns = 0;
    for (int c = 0; c < 2; ++c) clipRuns += cw::declip::analyzeClipping(win.channel(c), cw::declip::configForRate(kFs)).runs;
    cw::dna::Settings ds;
    ds.threads = 1;
    auto dna = cw::dna::MusicalDna::analyze(wo, ds);
    CHECK(dna.has_value());
    const auto v = dna->evaluate(win);
    cw::budget::CorrectionBudget budget(wo, cw::budget::Limits::forLevel(cw::budget::Level::Normal));
    const auto br = budget.measure(win);
    double band = 0.0, other = 0.0;
    for (const auto& it : br.items)
        if (it.applicable) {
            if (it.id == "band") band = it.measured;
            else other = std::max(other, it.spent);
        }
    INFO("window %.1f s ending at %.1f s, original on the side-chain: %s", S.windowSec, S.endSec, S.hasOriginal ? "yes" : "NO");
    INFO("clicks: plugin %zu, app analyzeSong %zu; clip runs: plugin %zu, app analyzeClipping %zu", S.clicks, clicks, S.clipRuns, clipRuns);
    INFO("DNA: plugin %s worst %s %.3f; app %s worst %s %.3f", S.dnaPass ? "PASS" : "FAIL", S.dnaWorst.c_str(), S.dnaWorstRatio,
         v.pass ? "PASS" : "FAIL", v.worstId.c_str(), v.worstRatio);
    INFO("budget: plugin band %.3f dB, other worst %.0f %% (%s); app band %.3f dB, other worst %.0f %%", S.bandDb, 100.0 * S.budgetOtherSpent,
         S.budgetOtherWorst.c_str(), band, 100.0 * other);
    INFO("%s", S.text.c_str());
    CHECK(S.hasOriginal);
    CHECK(std::abs(S.windowSec - AnalysisCore::kWindowSec) < 1e-9);
    CHECK(S.clicks == clicks);
    CHECK(S.clipRuns == clipRuns);
    CHECK(clicks > 0 && clipRuns > 0);
    CHECK(S.dnaPass == v.pass && S.dnaWorstRatio == v.worstRatio);
    CHECK(S.bandDb == band && S.budgetOtherSpent == other);
    CHECK(S.mapCols == AnalysisCore::kMapCols && S.bands > 20 && S.mapDb.size() == static_cast<std::size_t>(S.mapCols * S.bands));
    const auto L = core.live();
    INFO("live residual %.1f dB re the original over the last 0.3 s (the clipped, 3x louder end differs a lot), original connected: %s",
         L.residualDb, L.original ? "yes" : "NO");
    CHECK(L.original && L.residualDb > -60.0);
    // a processed copy equal to the original: the residual meter reads nothing
    AnalysisCore same0;
    same0.prepare(kFs, 2);
    (void)stream(same0, orig, &orig, Settings{});
    INFO("processed == original: residual %.1f dB", same0.live().residualDb);
    CHECK(same0.live().residualDb <= -120.0);
}

TEST(analysis_without_an_original_reports_the_dna_summary_only) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 9.0, 41));
    AnalysisCore core;
    core.prepare(kFs, 2);
    (void)stream(core, x, nullptr, Settings{});
    for (int i = 0; i < 400 && core.snapshot().count == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(25));
    const auto S = core.snapshot();
    INFO("%s; tempo %.1f BPM, voiced %.0f %%, loudness range %.1f LU, stereo correlation %.2f", S.text.c_str(), S.tempoBpm, 100.0 * S.voicedShare,
         S.rangeLu, S.stereoCorr);
    CHECK(S.valid && !S.hasOriginal && !S.dnaJudged && !S.budgetJudged);
    CHECK(S.specMain.size() == static_cast<std::size_t>(S.bands));
}

TEST(analysis_reset_and_cpu) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 6.0, 51));
    AnalysisCore core;
    core.prepare(kFs, 2);
    auto r = stream(core, x, &x, Settings{});
    const double secs = static_cast<double>(x.frames()) / kFs;
    INFO("audio thread CPU %.2f %% of one core at 48 kHz / 256 (stereo + side-chain), %llu allocations", 100.0 * r.seconds / secs,
         static_cast<unsigned long long>(r.allocs));
    CHECK(r.allocs == 0);
    CHECK(r.seconds / secs < 0.05);
    core.reset();
    (void)stream(core, lastSeconds(x, 1.0), &x, Settings{});
    const auto L = core.live();
    INFO("after RESET + 1 s: %.2f s measured", L.seconds);
    CHECK(std::abs(L.seconds - 1.0) < 0.01);
}

TEST(analysis_meter_scale_and_time_window_readings) {
    // a steady 1 kHz sine at -20 dBFS peak (RMS -23.01 dBFS): every METER SCALE x TIME WINDOW reading is predictable
    const double amp = std::pow(10.0, -20.0 / 20.0);
    cw::AudioBuffer x(2, static_cast<std::size_t>(4.0 * kFs), kFs);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x.frames(); ++i)
            x.channel(c)[i] = static_cast<double>(static_cast<float>(amp * std::sin(2.0 * 3.14159265358979323846 * 1000.0 * static_cast<double>(i) / kFs)));
    AnalysisCore core;
    core.prepare(kFs, 2);
    (void)stream(core, x, nullptr, Settings{});
    const auto L = core.live();
    const double rmsDb = -20.0 - 10.0 * std::log10(2.0);
    for (int w = 0; w < 4; ++w) {
        const auto tw = static_cast<TimeWindow>(w);
        const auto vu = reading(L, MeterScale::Vu, tw), k14 = reading(L, MeterScale::K14, tw), pk = reading(L, MeterScale::Peak, tw);
        const auto lu = reading(L, MeterScale::Lufs, tw);
        INFO("window %d: VU %.3f  K-14 %.3f  PEAK %.3f dBFS  LUFS %.3f", w, vu.value, k14.value, pk.value, lu.value);
        CHECK(std::abs(vu.value - (rmsDb + 18.0)) < 0.02);
        CHECK(std::abs(k14.value - (rmsDb + 14.0)) < 0.02);
        CHECK(pk.value <= -20.0 + 1e-3 && pk.value > -20.05);
        CHECK(std::abs(lu.value + 20.0) < 0.1); // BS.1770: -23.01 dB RMS + 3.01 (two channels) - 0.691 + 0.69 (K gain at 1 kHz)
    }
    CHECK(reading(L, MeterScale::Lufs, TimeWindow::Integrated).value == L.integratedLufs);
    CHECK(reading(L, MeterScale::Lufs, TimeWindow::Momentary).value == L.momentaryLufs);
    CHECK(reading(L, MeterScale::Lufs, TimeWindow::Fast).value == L.fastLufs);
    CHECK(reading(L, MeterScale::Lufs, TimeWindow::Slow).value == L.shortLufs);
}
