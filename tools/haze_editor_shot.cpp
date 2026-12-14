// HEM Haze Clean - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   haze_editor_shot <resource-dir> <out-default.png> <out-live.png>
// The "live" picture is real: the Haze Clean engine runs on the lab voice with haze + shimmer added (-24 dB, the core
// test's material) at HAZE DEPTH 100 % and AUTO CLEAN lit; the panel is drawn at the moment of the biggest reduction,
// with the engine's own spectra, haze floor and meters.
#include "HazeEditor.h"

#include "core/lab/DegradationLab.h"
#include "core/lab/SpectralDefects.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

using namespace hem::haze;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    double p[kNumParams + 4]{};
    DisplayData d;
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < kNumParams) return p[id];
        if (id >= kOutInputDb && id <= kOutShimmer) return p[kNumParams + (id - kOutInputDb)];
        return 0.0;
    }
    const DisplayData& display() const override { return d; }
};

bool shoot(const PanelData& d, const char* path) {
    HazePanel panel = HazePanel::build(d, nullptr);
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
        std::fprintf(stderr, "usage: haze_editor_shot <resource-dir> <default.png> <live.png>\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    for (int i = 0; i < kNumParams; ++i) def.p[i] = kDefaults[i];
    if (!shoot(def, argv[2])) return 1;

    const auto clean = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, 48000.0, 8.0, 2026);
    auto voice = clean;
    cw::lab::addInto(voice, cw::lab::makeHaze(clean, -24.0, 11));
    cw::lab::addInto(voice, cw::lab::makeShimmer(clean, -24.0, 12));
    Data live;
    for (int i = 0; i < kNumParams; ++i) live.p[i] = kDefaults[i];
    live.p[kParamDepth] = 1.0;
    live.p[kParamAutoClean] = 1.0;
    const Settings s = settingsFromNorm(live.p);
    HazeCore core;
    core.prepare(48000.0, 2);
    std::vector<float> a(256), b(256), oa(256), ob(256);
    float best = 0.0f;
    for (std::size_t p = 0; p + 256 <= voice.frames(); p += 256) {
        for (int i = 0; i < 256; ++i) {
            a[static_cast<std::size_t>(i)] = static_cast<float>(voice.channel(0)[p + static_cast<std::size_t>(i)]);
            b[static_cast<std::size_t>(i)] = static_cast<float>(voice.channel(1)[p + static_cast<std::size_t>(i)]);
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s, false, false);
        if (p > 48000 && core.reductionDb() > best) {
            best = core.reductionDb();
            core.readDisplay(live.d.inDb, live.d.outDb, live.d.floorDb);
            live.p[kNumParams + 0] = (core.inputPeakDb() + 60.0) / 60.0;
            live.p[kNumParams + 1] = core.reductionDb() / kMaxRedDb;
            live.p[kNumParams + 2] = core.budgetUsed();
            live.p[kNumParams + 3] = core.shimmerIndex();
        }
    }
    live.d.valid = true;
    live.d.latencySamples = static_cast<double>(core.latencySamples());
    live.d.sampleRate = 48000.0;
    std::printf("haze reduction %.1f dB, budget used %.0f %%, shimmer index %.2f\n", best, live.p[kNumParams + 2] * 100.0, live.p[kNumParams + 3]);
    if (!shoot(live, argv[3])) return 1;
    VSTGUI::exit();
    return 0;
}
