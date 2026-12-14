// HEM Declip Live - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   declip_editor_shot <resource-dir> <out-default.png> <out-live.png>
// The "live" picture is real: the Declip Live engine runs on the lab voice hard-clipped 6 dB under its peak (the app's
// declip test material) at DRY / WET 100 %; the panel is drawn at the moment of the tallest rebuilt peak, with the
// engine's own scope picture and meters.
#include "DeclipEditor.h"

#include "core/lab/DegradationLab.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

using namespace hem::declip;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    double p[kNumParams + 4]{};
    DisplayData d;
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < kNumParams) return p[id];
        if (id >= kOutInputDb && id <= kOutBudgetUsed) return p[kNumParams + (id - kOutInputDb)];
        return 0.0;
    }
    const DisplayData& display() const override { return d; }
};

bool shoot(const PanelData& d, const char* path) {
    DeclipPanel panel = DeclipPanel::build(d, nullptr);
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
        std::fprintf(stderr, "usage: declip_editor_shot <resource-dir> <default.png> <live.png>\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    for (int i = 0; i < kNumParams; ++i) def.p[i] = kDefaults[i];
    def.d.valid = true;
    def.d.latencySamples = 609.0;
    def.d.sampleRate = 48000.0;
    if (!shoot(def, argv[2])) return 1;

    auto voice = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, 48000.0, 4.0, 93);
    double peak = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (double v : voice.channel(ch)) peak = std::max(peak, std::fabs(v));
    const double g = 0.99 / (peak * std::pow(10.0, -6.0 / 20.0));
    for (int ch = 0; ch < 2; ++ch)
        for (auto& v : voice.channel(ch)) v = std::clamp(v * g, -0.99, 0.99);
    Data live;
    for (int i = 0; i < kNumParams; ++i) live.p[i] = kDefaults[i];
    live.p[kParamMix] = 1.0;
    const Settings s = settingsFromNorm(live.p);
    DeclipCore core;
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
        if (p > 48000 && core.repairDb() > best) {
            best = core.repairDb();
            float lv = 0.0f, th = 0.0f;
            live.d.scopeValid = core.readScope(live.d.scopeIn, live.d.scopeOut, lv, th);
            live.d.level = lv;
            live.d.threshold = th;
            live.d.clipLevelDb = core.clipLevelDb();
            live.d.runsPerSec = core.runsPerSecond();
            live.p[kNumParams + 0] = (core.inputPeakDb() - kMeterFloorDb) / kMeterSpanDb;
            live.p[kNumParams + 1] = core.repairDb() / kMaxRepairDb;
            live.p[kNumParams + 2] = (core.outputPeakDb() - kMeterFloorDb) / kMeterSpanDb;
            live.p[kNumParams + 3] = core.budgetUsed();
        }
    }
    live.d.valid = true;
    live.d.latencySamples = static_cast<double>(core.latencySamples());
    live.d.sampleRate = 48000.0;
    std::printf("tallest rebuilt peak +%.1f dB over the clip level (%.2f dBFS), %.0f clips/s, budget used %.0f %%\n", best, live.d.clipLevelDb,
                live.d.runsPerSec, live.p[kNumParams + 3] * 100.0);
    if (!shoot(live, argv[3])) return 1;
    VSTGUI::exit();
    return 0;
}
