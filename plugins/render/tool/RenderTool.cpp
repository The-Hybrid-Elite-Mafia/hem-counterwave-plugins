// HEM CounterWave Render - standalone tool (same core as the plugin, works on a WAV file).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   HEM_CounterWave_Render_Tool in.wav out.wav [--depth 0-100] [--declick 0-100] [--declip 0-100]
//                              [--denoise 0-100] [--hum 0-100] [--spectral 0-100] [--deep] [--no-budget]
//                              [--analyze-only]
// Everything starts at 0: with no options the output is bit-identical to the input.
// The output keeps the input's sample format. 100% offline.
#include "RenderCore.h"

#include "core/audio/WavFile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
int usage() {
    std::printf("HEM CounterWave Render Tool (Hybrid Elite Mafia)\n"
                "usage: HEM_CounterWave_Render_Tool in.wav out.wav [--depth N] [--declick N] [--declip N] [--denoise N]\n"
                "       [--hum N] [--spectral N] [--deep] [--no-budget] [--analyze-only]\n"
                "N = 0..100 (percent). Everything defaults to 0 = untouched.\n");
    return 2;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    const std::string inPath = argv[1], outPath = argv[2];
    hem::render::Settings s;
    bool analyzeOnly = false;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        auto num = [&](double& dst) -> bool {
            if (i + 1 >= argc) return false;
            dst = std::atof(argv[++i]) / 100.0;
            return dst >= 0.0 && dst <= 1.0;
        };
        bool ok = true;
        if (a == "--depth") ok = num(s.depth);
        else if (a == "--declick") ok = num(s.slot[hem::render::kSlotDeclick]);
        else if (a == "--declip") ok = num(s.slot[hem::render::kSlotDeclip]);
        else if (a == "--denoise") ok = num(s.slot[hem::render::kSlotDenoise]);
        else if (a == "--hum") ok = num(s.slot[hem::render::kSlotHum]);
        else if (a == "--spectral") ok = num(s.slot[hem::render::kSlotSpectral]);
        else if (a == "--deep") s.deep = true;
        else if (a == "--no-budget") s.budgetGuard = false;
        else if (a == "--analyze-only") analyzeOnly = true;
        else ok = false;
        if (!ok) return usage();
    }
    auto wav = cw::readWav(inPath);
    if (!wav) {
        std::fprintf(stderr, "cannot read %s: %s\n", inPath.c_str(), wav.error().c_str());
        return 1;
    }
    const auto& in = wav->audio;
    hem::render::RenderCore core;
    core.prepare(in.sampleRate(), in.channels(), in.durationSeconds() + 1.0);
    // The plugin captures 32-bit float; the tool does the same so its result matches the plugin exactly.
    if (!core.loadClip(in, 0)) {
        std::fprintf(stderr, "clip did not load\n");
        return 1;
    }
    core.pressAnalyze(s);
    core.waitIdle();
    auto snap = core.snapshot();
    std::printf("%s\n\n%s\n", snap.status.c_str(), snap.planText.c_str());
    if (analyzeOnly) return 0;
    cw::AudioBuffer out = in; // nothing proposed: write the input unchanged (bit-identical)
    if (core.state() == hem::render::State::PlanReady) {
        core.pressRender(s);
        core.waitIdle();
        snap = core.snapshot();
        std::printf("%s\n", snap.status.c_str());
        if (core.state() != hem::render::State::Rendered) return 1;
        out = core.restoredClip();
    }
    cw::EncodeOptions opt;
    opt.format = wav->info.format;
    auto w = cw::writeWav(outPath, out, opt);
    if (!w) {
        std::fprintf(stderr, "cannot write %s: %s\n", outPath.c_str(), w.error().c_str());
        return 1;
    }
    std::printf("wrote %s (%llu clipped samples)\n", outPath.c_str(), static_cast<unsigned long long>(w->clippedSamples));
    return 0;
}
