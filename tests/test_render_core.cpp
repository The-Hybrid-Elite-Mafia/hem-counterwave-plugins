// HEM CounterWave Render - verification of the capture-then-render core.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - pass-through is bit-identical in every state when nothing was rendered (default load = untouched)
//   - capture through 256-sample host blocks stores the audio exactly
//   - the plugin's render equals the app engine (continuum::analyze + approve + execute) on the same clip, bit for bit
//   - the rendered clip played back through playBlock equals the render, sample for sample, at the right timeline position
//   - the audio-thread calls never allocate
//   - capture stops on a transport jump
//   - restoration measurably improves the ground-truth lab song (SDR vs the known clean original)
#include "AllocCounter.h"
#include "RenderCore.h"
#include "tests/TestHarness.h"

#include "core/benchmark/Benchmark.h"
#include "core/continuum/Continuum.h"
#include "core/validation/Validation.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

using hem::render::RenderCore;
using hem::render::Settings;
using hem::render::State;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

cw::AudioBuffer toFloatPrecision(const cw::AudioBuffer& b) {
    cw::AudioBuffer r = b;
    for (int c = 0; c < r.channels(); ++c)
        for (auto& v : r.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return r;
}

// Feeds a buffer through the audio-thread API in host-sized blocks, starting at timeline position 'start'.
// Returns the output. Counts allocations made on this thread inside the audio calls.
cw::AudioBuffer runHost(RenderCore& core, const cw::AudioBuffer& in, std::int64_t start, bool removed, std::uint64_t& allocs,
                        bool& usedRender) {
    const int ch = in.channels();
    const std::size_t n = in.frames();
    std::vector<std::vector<float>> ib(static_cast<std::size_t>(ch), std::vector<float>(kBlock)),
        ob(static_cast<std::size_t>(ch), std::vector<float>(kBlock));
    std::vector<const float*> ip(static_cast<std::size_t>(ch));
    std::vector<float*> op(static_cast<std::size_t>(ch));
    cw::AudioBuffer out(ch, n, in.sampleRate());
    usedRender = false;
    for (std::size_t p = 0; p < n; p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
        for (int c = 0; c < ch; ++c) {
            for (int i = 0; i < f; ++i) ib[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = static_cast<float>(in.channel(c)[p + static_cast<std::size_t>(i)]);
            ip[static_cast<std::size_t>(c)] = ib[static_cast<std::size_t>(c)].data();
            op[static_cast<std::size_t>(c)] = ob[static_cast<std::size_t>(c)].data();
        }
        const auto pos = start + static_cast<std::int64_t>(p);
        hemtest::AllocScope scope;
        core.captureBlock(ip.data(), ch, f, pos, true, true);
        usedRender |= core.playBlock(ip.data(), op.data(), ch, f, pos, true, removed, 1.0f);
        allocs += scope.count();
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < f; ++i) out.channel(c)[p + static_cast<std::size_t>(i)] = ob[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
    }
    return out;
}

bool bitIdentical(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    if (!a.sameShape(b)) return false;
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}

Settings labSettings() {
    Settings s;
    s.depth = 1.0;
    s.slot[hem::render::kSlotDeclick] = 1.0;
    s.slot[hem::render::kSlotDeclip] = 1.0;
    s.slot[hem::render::kSlotDenoise] = 1.0;
    s.slot[hem::render::kSlotHum] = 1.0;
    s.slot[hem::render::kSlotSpectral] = 1.0;
    return s;
}
} // namespace

TEST(render_passthrough_bit_identical_default_load) {
    const auto song = cw::bench::makeLabSong(4.0, kFs, 11);
    const auto x = toFloatPrecision(song.damaged);
    RenderCore core;
    core.prepare(kFs, 2, 30.0);
    std::uint64_t allocs = 0;
    bool used = false;
    const auto y = runHost(core, x, 1000, false, allocs, used);
    CHECK(bitIdentical(x, y));
    CHECK(!used);
    CHECK(allocs == 0);
    CHECK(core.state() == State::Empty);
}

TEST(render_capture_exact_and_stops_on_jump) {
    const auto song = cw::bench::makeLabSong(3.0, kFs, 12);
    const auto x = toFloatPrecision(song.damaged);
    RenderCore core;
    core.prepare(kFs, 2, 30.0);
    core.pressAnalyze(Settings{}); // arm
    CHECK(core.state() == State::Armed);
    std::uint64_t allocs = 0;
    bool used = false;
    const auto y = runHost(core, x, 48000, false, allocs, used);
    CHECK(bitIdentical(x, y)); // capturing never changes what you hear
    CHECK(allocs == 0);
    CHECK(core.state() == State::Capturing);
    CHECK(core.capturedFrames() == x.frames());
    CHECK(bitIdentical(core.capturedClip(), x));
    // the transport jumps back (loop): capture ends by itself
    std::vector<float> z(kBlock, 0.0f);
    const float* ip[2] = {z.data(), z.data()};
    core.captureBlock(ip, 2, kBlock, 48000, true, true);
    CHECK(core.state() == State::Captured);
    CHECK(core.capturedFrames() == x.frames());
    CHECK_NEAR(core.snapshot().clipStartSeconds, 1.0, 1e-12);
}

TEST(render_zero_settings_propose_nothing) {
    const auto song = cw::bench::makeLabSong(6.0, kFs, 13);
    RenderCore core;
    core.prepare(kFs, 2, 30.0);
    CHECK(core.loadClip(song.damaged, 0));
    core.pressAnalyze(Settings{}); // everything at 0
    core.waitIdle();
    const auto snap = core.snapshot();
    INFO("%s", snap.status.c_str());
    CHECK(snap.actionsProposed == 0);
    CHECK(core.state() == State::Captured);
    core.pressRender(Settings{}); // still nothing: never reaches Rendered
    core.waitIdle();
    CHECK(core.state() != State::Rendered);
}

// De-Hum cannot tell mains hum from a quiet bass note held through the whole song. When it takes such a tone out the
// status line has to say so; when there was nothing to take it must not. (0.5.4's first builds said nothing.)
TEST(render_says_when_it_took_out_a_steady_low_tone) {
    const auto statusWith = [](double tone, double until = 99.0) {
        cw::AudioBuffer x(2, static_cast<std::size_t>(12 * kFs), kFs);
        std::uint32_t seed = 9;
        for (std::size_t i = 0; i < x.frames(); ++i) {
            const double t = static_cast<double>(i) / kFs, u = std::fmod(t, 0.5), w = 2.0 * 3.14159265358979323846;
            static constexpr double kNotes[] = {330.0, 392.0, 440.0, 523.0};
            const double f = kNotes[static_cast<std::size_t>(t * 2.0) % 4];
            seed = seed * 1664525u + 1013904223u;
            double v = 0.3 * std::exp(-4.0 * u) * (std::sin(w * f * t) + 0.5 * std::sin(w * 2.0 * f * t)) +
                       0.05 * std::exp(-40.0 * u) * (seed / 2147483648.0 - 1.0);
            for (int h = 1; h <= 3 && t < until; ++h) v += tone / h * std::sin(w * 60.0 * h * t);
            for (int c = 0; c < 2; ++c) x.channel(c)[i] = v;
        }
        Settings s;
        s.depth = 1.0;
        s.slot[hem::render::kSlotHum] = 1.0;
        RenderCore core;
        core.prepare(kFs, 2, 30.0);
        CHECK(core.loadClip(x, 0));
        core.pressAnalyze(s);
        core.waitIdle();
        core.pressRender(s);
        core.waitIdle();
        const auto status = core.snapshot().status;
        INFO("60 Hz at %.4f: %s", tone, status.c_str());
        return status;
    };
    CHECK(statusWith(0.004).find("took out a steady low tone") != std::string::npos);
    CHECK(statusWith(0.05).find("took out a steady low tone") != std::string::npos); // loud steady hum goes as well
    CHECK(statusWith(0.05, 10.8).find("may be a bass note") != std::string::npos);    // it stops 1.2 s early
    CHECK(statusWith(0.0).find("steady low tone") == std::string::npos);
}

TEST(render_matches_app_engine_bit_for_bit_and_improves_lab_song) {
    const double seconds = 20.0;
    const auto song = cw::bench::makeLabSong(seconds, kFs, 7);
    const auto x = toFloatPrecision(song.damaged);
    const Settings s = labSettings();

    // ---- plugin path: capture through host blocks, ANALYZE, RENDER, play back
    RenderCore core;
    core.prepare(kFs, 2, 60.0);
    core.pressAnalyze(s); // arm
    std::uint64_t allocs = 0;
    bool used = false;
    const std::int64_t start = 96000;
    (void)runHost(core, x, start, false, allocs, used);
    core.pressAnalyze(s); // stop + analyse
    core.waitIdle();
    auto snap = core.snapshot();
    INFO("analyze: %s (%llu ms)", snap.status.c_str(), static_cast<unsigned long long>(snap.jobMs));
    CHECK(core.state() == State::PlanReady);
    CHECK(snap.actionsProposed > 0);
    core.pressRender(s);
    core.waitIdle();
    snap = core.snapshot();
    INFO("render: %s (%llu ms)", snap.status.c_str(), static_cast<unsigned long long>(snap.jobMs));
    CHECK(core.state() == State::Rendered);
    const auto pluginOut = core.restoredClip();

    // ---- app path: the unchanged CounterWave engine on the same clip
    const auto cs = RenderCore::toContinuum(s);
    auto plan = cw::continuum::analyze(x, cs);
    CHECK(plan.has_value());
    CHECK(cw::continuum::approve(*plan, "all").has_value());
    auto res = cw::continuum::execute(x, *plan, cs);
    CHECK(res.has_value());
    const auto appOut = toFloatPrecision(res->restored);
    CHECK(bitIdentical(pluginOut, appOut));

    // ---- playback through the host blocks equals the render
    allocs = 0;
    const auto played = runHost(core, x, start, false, allocs, used);
    CHECK(used);
    CHECK(allocs == 0);
    CHECK(bitIdentical(played, appOut));
    // REMOVED monitor = restored - original
    const auto removed = runHost(core, x, start, true, allocs, used);
    double maxErr = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x.frames(); ++i)
            maxErr = std::max(maxErr, std::abs(removed.channel(c)[i] - (static_cast<double>(static_cast<float>(appOut.channel(c)[i] - x.channel(c)[i])))));
    CHECK(maxErr < 1e-6);
    // outside the clip's time range: untouched input
    const auto outside = runHost(core, x, start + static_cast<std::int64_t>(x.frames()) + 4800, false, allocs, used);
    CHECK(!used);
    CHECK(bitIdentical(outside, x));

    // ---- measured improvement on the ground-truth lab song
    const double sdrBefore = cw::validation::sdrDb(song.clean, x);
    const double sdrAfter = cw::validation::sdrDb(song.clean, pluginOut);
    INFO("lab song %.0f s: SDR before %.2f dB, after %.2f dB (gain %+.2f dB); change %.1f dB re song; DNA %d/%d; budget worst %.0f%%",
         seconds, sdrBefore, sdrAfter, sdrAfter - sdrBefore, snap.changeDbReSong, snap.dnaPassed, snap.dnaChecks, snap.budgetWorstSpent * 100.0);
    CHECK(sdrAfter > sdrBefore);
}

TEST(render_audio_thread_cpu) {
    RenderCore core;
    core.prepare(kFs, 2, 60.0);
    const auto song = cw::bench::makeLabSong(10.0, kFs, 5);
    const auto x = toFloatPrecision(song.damaged);
    std::uint64_t allocs = 0;
    bool used = false;
    const auto t0 = std::chrono::steady_clock::now();
    (void)runHost(core, x, 0, false, allocs, used);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    INFO("pass-through of 10 s audio in 256-sample blocks: %.3f ms (%.3f%% of real time, includes test copying)", sec * 1000.0, sec / 10.0 * 100.0);
    CHECK(sec < 1.0);
}
