// HEM ConsoleCore - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   consolecore_editor_shot <resource-dir> <out-default.png> <out-live.png> [<out-help.png>]
// The "live" picture is real: the engine runs drum-like hits with noise through the "Vocal Up Front" preset pushed
// harder; the GR meters, output meter, VU and clip lamp show the engine's own measurements.
#include "ConsoleCoreEditor.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <vector>

using namespace hem::ccore;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    std::array<double, kNumParams> p = defaultParams();
    double out[6]{};
    std::string label = "Studio Clean";
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < static_cast<Steinberg::Vst::ParamID>(kNumParams)) return p[id];
        if (id >= kOutCompGr && id <= kOutClip) return out[id - kOutCompGr];
        return 0.0;
    }
    std::string presetLabel() const override { return label; }
    int abSlot() const override { return 0; }
};

bool shoot(const PanelData& d, const char* path, bool help = false) {
    ConsoleCorePanel panel = ConsoleCorePanel::build(d, nullptr, PanelActions{});
    if (help) panel.showHelp(true);
    const CRect r = panel.root->getViewSize();
    auto ctx = COffscreenContext::create(CPoint(r.getWidth(), r.getHeight()), 1.0);
    if (!ctx) return false;
    ctx->beginDraw();
    panel.root->drawRect(ctx, r);
    ctx->endDraw();
    auto* bmp = ctx->getBitmap();
    if (!bmp) return false;
    auto png = getPlatformFactory().createBitmapMemoryPNGRepresentation(bmp->getPlatformBitmap());
    panel.root->forget();
    if (png.empty()) return false;
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return static_cast<bool>(f);
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: consolecore_editor_shot <resource-dir> <default.png> <live.png> [<help.png>]\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    if (!shoot(def, argv[2])) return 1;

    Data live;
    const auto snap = factorySnapshot(3); // Vocal Up Front
    for (int i = 0; i < kSnapshotParams; ++i) live.p[static_cast<std::size_t>(i)] = snap[static_cast<std::size_t>(i)];
    live.p[kParamCompThresh] = linNorm(-30.0, -60.0, 0.0);
    live.p[kParamOutput] = normFromFaderDb(4.0);
    live.p[kParamVuSource] = 1.0;
    live.p[kParamPreset] = normFromPreset(3);
    live.label = std::string(kFactory[3].name) + " *";
    ConsoleCoreEngine core;
    core.prepare(48000.0, 2);
    const Settings s = settingsFromNorm(live.p.data());
    std::mt19937 rng(3);
    std::normal_distribution<double> nd(0.0, 1.0);
    std::vector<float> a(256), b(256), oa(256), ob(256);
    float outL = 0.0f, outR = 0.0f, comp = 0.0f, gate = 0.0f;
    const int blocks = 48000 * 3 / 256;
    for (int blk = 0; blk < blocks; ++blk) {
        for (int i = 0; i < 256; ++i) {
            const double t = (blk * 256 + i) / 48000.0, ph = std::fmod(t, 0.5);
            const double hit = 0.6 * std::exp(-ph * 12.0) * std::sin(2.0 * 3.14159265 * 180.0 * ph);
            a[static_cast<std::size_t>(i)] = static_cast<float>(hit + 0.05 * nd(rng));
            b[static_cast<std::size_t>(i)] = static_cast<float>(hit * 0.9 + 0.05 * nd(rng));
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s);
        const float pl = core.takeOutputPeak(0), pr = core.takeOutputPeak(1), cg = core.takeCompGrDb(), gg = core.takeGateGrDb();
        if (blk >= blocks - 7) { // about the last 35 ms: one meter update of the editor
            outL = std::max(outL, pl);
            outR = std::max(outR, pr);
            comp = std::max(comp, cg);
            gate = std::max(gate, gg);
        }
    }
    const auto db = [](float v) { return 20.0 * std::log10(std::max(1e-7f, v)); };
    live.out[0] = grNorm(comp);
    live.out[1] = grNorm(gate);
    live.out[2] = meterNorm(db(outL));
    live.out[3] = meterNorm(db(outR));
    live.out[4] = vuNorm(core.vuDb());
    live.out[5] = core.clipped() ? 1.0 : 0.0;
    std::printf("live: comp GR %.1f dB, gate GR %.1f dB, output %.1f / %.1f dBFS, VU %+.1f, clip %s\n", comp, gate, db(outL), db(outR), core.vuDb(),
                core.clipped() ? "lit" : "dark");
    if (!shoot(live, argv[3])) return 1;
    if (argc > 4 && !shoot(def, argv[4], true)) return 1;
    VSTGUI::exit();
    return 0;
}
