// HEM GraphicForge - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   graphicforge_editor_shot <resource-dir> <out-default.png> <out-live.png> [<out-help.png>]
// The "live" picture is real: the engine runs pink-ish noise at -12 dBFS through the "Forge Signature" preset with
// OUTPUT +9 dB (so the left channel clips); the panel shows the engine's own meters, peak hold and clip lamps.
#include "GraphicForgeEditor.h"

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

using namespace hem::gforge;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    double p[kNumParams]{};
    double out[5]{};
    std::string label = "EQ Clean";
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < kNumParams) return p[id];
        if (id >= kOutPeakL && id <= kOutClipR) return out[id - kOutPeakL];
        return 0.0;
    }
    std::string presetLabel() const override { return label; }
    int abSlot() const override { return 0; }
};

bool shoot(const PanelData& d, const char* path, bool help = false) {
    GraphicForgePanel panel = GraphicForgePanel::build(d, nullptr, PanelActions{});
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
        std::fprintf(stderr, "usage: graphicforge_editor_shot <resource-dir> <default.png> <live.png> [<help.png>]\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    for (int i = 0; i < kNumParams; ++i) def.p[i] = kDefaults[i];
    if (!shoot(def, argv[2])) return 1;

    Data live;
    for (int i = 0; i < kNumParams; ++i) live.p[i] = kDefaults[i];
    const auto snap = factorySnapshot(1);
    for (int i = 0; i < kSnapshotParams; ++i) live.p[i] = snap[static_cast<std::size_t>(i)];
    live.p[kParamOutput] = normFromOutDb(9.0);
    live.p[kParamPreset] = normFromPreset(1);
    live.label = std::string(kFactory[1].name) + " *";
    GraphicForgeCore core;
    core.prepare(48000.0, 2);
    const Settings s = settingsFromNorm(live.p);
    std::mt19937 rng(3);
    std::normal_distribution<double> nd(0.0, 1.0);
    std::vector<float> a(256), b(256), oa(256), ob(256);
    double lp = 0.0, lp2 = 0.0;
    float pkL = 0.0f, pkR = 0.0f;
    for (int blk = 0; blk < 48000 * 3 / 256; ++blk) {
        for (int i = 0; i < 256; ++i) {
            lp = 0.97 * lp + 0.03 * nd(rng); // darker noise, closer to a mix
            lp2 = 0.97 * lp2 + 0.03 * nd(rng);
            a[static_cast<std::size_t>(i)] = static_cast<float>(lp * 0.9);
            b[static_cast<std::size_t>(i)] = static_cast<float>(lp2 * 0.45);
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s);
        pkL = core.takeBlockPeak(0);
        pkR = core.takeBlockPeak(1);
    }
    live.out[0] = meterNorm(20.0 * std::log10(std::max(1e-7f, pkL)));
    live.out[1] = meterNorm(20.0 * std::log10(std::max(1e-7f, pkR)));
    live.out[2] = meterNorm(core.heldPeakDb());
    live.out[3] = core.clipped(0) ? 1.0 : 0.0;
    live.out[4] = core.clipped(1) ? 1.0 : 0.0;
    std::printf("live: peak L %.1f dBFS, R %.1f dBFS, held %.1f dBFS, clip L %d R %d\n", 20.0 * std::log10(pkL), 20.0 * std::log10(pkR),
                core.heldPeakDb(), core.clipped(0), core.clipped(1));
    if (!shoot(live, argv[3])) return 1;
    if (argc > 4 && !shoot(def, argv[4], true)) return 1;
    VSTGUI::exit();
    return 0;
}
