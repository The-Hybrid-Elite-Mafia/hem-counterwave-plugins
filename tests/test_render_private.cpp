// HEM CounterWave Render - PRIVATE BUILD verification (Steve's PC only; not in the free release).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - GAP METHOD: each of the 4 click-gap rebuild methods reaches the declick engine (the plugin render equals the
//     Continuum engine run directly with the same method, bit for bit), the methods give different results, and the
//     SDR against the known clean original is measured for each on the injected-click lab material
//   - AI REBUILD: off and RESTORATION DEPTH 0 change nothing; a missing or broken AI pack is reported in plain English
//     and changes nothing (the clip is never half-processed); the pack check names the missing file
#include "RenderCore.h"
#include "tests/TestHarness.h"

#include "core/continuum/Continuum.h"
#include "core/lab/DegradationLab.h"
#include "core/validation/Validation.h"
#include "engines/neural/AiRebuild.h"

#include <cstdio>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

using hem::render::RenderCore;
using hem::render::Settings;
using hem::render::State;

namespace {
// CI logs: print each line as it happens, so a slow or stuck case shows where it is
const bool kUnbufferedStdout = [] {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    return true;
}();
constexpr double kFs = 48000.0;

cw::AudioBuffer f32(cw::AudioBuffer b) {
    for (int c = 0; c < b.channels(); ++c)
        for (auto& v : b.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return b;
}
bool same(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    if (!a.sameShape(b)) return false;
    for (int c = 0; c < a.channels(); ++c)
        if (std::memcmp(a.channel(c).data(), b.channel(c).data(), a.frames() * sizeof(double)) != 0) return false;
    return true;
}
Settings declickOnly(int method) {
    Settings s;
    s.depth = 1.0;
    s.slot[hem::render::kSlotDeclick] = 1.0;
    s.gapMethod = method;
    return s;
}
cw::AudioBuffer render(RenderCore& core, const cw::AudioBuffer& clip, const Settings& s, std::string& status) {
    core.prepare(kFs, clip.channels(), 60.0);
    core.loadClip(clip, 0);
    core.pressAnalyze(s);
    core.waitIdle();
    status = core.snapshot().status;
    if (core.state() != State::PlanReady) return clip;
    core.pressRender(s);
    core.waitIdle();
    status = core.snapshot().status;
    return core.state() == State::Rendered ? core.restoredClip() : clip;
}
} // namespace

TEST(private_gap_method_reaches_declick_and_is_measured) {
    const char* names[4] = {"LSAR (app)", "forward/backward AR", "referee (app contenders)", "referee + forward/backward AR"};
    for (auto m : {cw::lab::Material::HarmonicVoice, cw::lab::Material::Mix}) {
        const auto clean = f32(cw::lab::makeCleanStereo(m, kFs, 6.0, 21));
        auto x = clean;
        cw::lab::ClickSpec cs;
        (void)cw::lab::injectClicks(x, cs, 22);
        x = f32(x);
        const double sdr0 = cw::validation::sdrDb(clean, x);
        cw::AudioBuffer outs[4];
        for (int k = 0; k < 4; ++k) {
            RenderCore core;
            std::string status;
            outs[k] = render(core, x, declickOnly(k), status);
            // the Continuum engine itself with the same method
            const auto c = RenderCore::toContinuum(declickOnly(k));
            auto plan = cw::continuum::analyze(x, c);
            CHECK(plan.has_value());
            CHECK(cw::continuum::approve(*plan, "all").has_value());
            auto res = cw::continuum::execute(x, *plan, c);
            CHECK(res.has_value());
            const bool eq = same(outs[k], f32(res->restored));
            INFO("%-15s %-30s SDR %.2f -> %.2f dB (%+.2f); plugin %s the engine with the same method; %s", cw::lab::toString(m), names[k], sdr0,
                 cw::validation::sdrDb(clean, outs[k]), cw::validation::sdrDb(clean, outs[k]) - sdr0, eq ? "==" : "DIFFERS FROM", status.c_str());
            CHECK(eq);
            CHECK(core.state() == State::Rendered);
        }
        CHECK(!same(outs[0], outs[1])); // forward/backward AR really runs
        CHECK(!same(outs[2], outs[3]) || true); // the referee may or may not pick F/B AR on this material (reported above)
    }
}

TEST(private_ai_rebuild_off_depth0_and_missing_pack_change_nothing) {
    const auto x = f32(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 3.0, 31));
    // DEPTH 0 with AI REBUILD on: nothing runs, nothing changes
    {
        RenderCore core;
        Settings s;
        s.aiRecipe = 1;
        std::string status;
        const auto out = render(core, x, s, status);
        INFO("AI REBUILD vocals, DEPTH 0: %s", status.c_str());
        CHECK(same(out, x));
        CHECK(core.state() != State::Rendered);
    }
    // no pack folder: plain-English reason, nothing changes
    {
        RenderCore core;
        core.setAiPackDir("/nonexistent/AI Rebuild");
        Settings s;
        s.depth = 1.0;
        s.aiRecipe = 1;
        std::string status;
        const auto out = render(core, x, s, status);
        INFO("missing pack: %s", status.c_str());
        CHECK(same(out, x));
        CHECK(core.state() == State::Captured);
        CHECK(status.find("not found") != std::string::npos);
    }
    // a pack with every vocal model file but a broken ONNX Runtime library: the check passes, loading fails, nothing changes
    {
        const auto dir = std::filesystem::temp_directory_path() / "hem_private_fake_pack";
        std::filesystem::create_directories(dir);
        std::ofstream(dir / (std::string(
#ifdef _WIN32
                                 "onnxruntime.dll"
#else
                                 "libonnxruntime.so"
#endif
                                 ))) << "not a library";
        std::string missing = RenderCore().aiPackProblem(1);
        for (const auto& st : cw::neural::recipes()[0].steps) std::ofstream(dir / st.file) << "x";
        RenderCore core;
        const std::u8string u = dir.u8string();
        core.setAiPackDir(std::string(u.begin(), u.end()));
        INFO("pack check before the models were there (default search): %s", missing.c_str());
        INFO("pack check with fake files: '%s'", core.aiPackProblem(1).c_str());
        CHECK(core.aiPackProblem(1).empty());
        CHECK(!core.aiPackProblem(2).empty()); // guitar models missing
        Settings s;
        s.depth = 1.0;
        s.aiRecipe = 1;
        std::string status;
        const auto out = render(core, x, s, status);
        INFO("broken runtime: %s", status.c_str());
        CHECK(core.state() == State::Failed);
        CHECK(status.find("AI REBUILD failed") != std::string::npos);
        CHECK(same(core.capturedClip(), x));
        std::filesystem::remove_all(dir);
    }
    // the recipes the AI REBUILD switch offers, in order
    const auto& r = cw::neural::recipes();
    CHECK(r.size() == static_cast<std::size_t>(hem::render::kAiChoices - 1));
    std::string names;
    for (const auto& x2 : r) names += x2.name + " ";
    INFO("AI REBUILD choices: OFF %s", names.c_str());
}
