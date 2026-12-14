// HEM Hum Null - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   humnull_editor_shot <resource-dir> <out-default.png> <out-live.png>
// The "live" picture is real: the Hum Null processor runs on the lab voice with injected 60 Hz hum and a 15.734 kHz
// whine, and the panel is drawn from the processor's own screen data and meter values after 10 s.
#include "HumEditor.h"
#include "HumProcessor.h"

#include "core/lab/DegradationLab.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <vector>

using namespace hem::hum;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    double p[kNumParams + 4]{};
    DisplayData d;
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < kNumParams) return p[id];
        if (id >= kOutInputDb && id <= kOutWhineDb) return p[kNumParams + (id - kOutInputDb)];
        return 0.0;
    }
    const DisplayData& display() const override { return d; }
};

bool shoot(const PanelData& d, const char* path) {
    HumPanel panel = HumPanel::build(d, nullptr);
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
        std::fprintf(stderr, "usage: humnull_editor_shot <resource-dir> <default.png> <live.png>\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    for (int i = 0; i < kNumParams; ++i) def.p[i] = kDefaults[i];
    if (!shoot(def, argv[2])) return 1;

    // live: HUM DEPTH 100 %, WHINE FILTER 15734 Hz, on the lab voice + 60 Hz hum (-22 dB) + whine (-60 dBFS)
    constexpr double fs = 48000.0, tw = 2.0 * std::numbers::pi;
    auto x = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, fs, 10.0, 2026);
    double ms = 0.0;
    for (double v : x.channel(0)) ms += v * v;
    const double a1 = std::sqrt(2.0 * ms / static_cast<double>(x.frames())) * std::pow(10.0, -22.0 / 20.0);
    const int ks[] = {1, 2, 3, 5};
    const double rel[] = {1.0, 0.5, 0.35, 0.2};
    for (std::size_t t = 0; t < x.frames(); ++t) {
        double v = 0.001 * std::sin(tw * 15734.0 * static_cast<double>(t) / fs);
        for (int k = 0; k < 4; ++k) v += a1 * rel[k] * std::sin(tw * ks[k] * 60.0 * static_cast<double>(t) / fs + k);
        x.channel(0)[t] += v;
        x.channel(1)[t] += v;
    }
    Data live;
    for (int i = 0; i < kNumParams; ++i) live.p[i] = kDefaults[i];
    live.p[kParamDepth] = 1.0;
    live.p[kParamWhine] = normFromWhineHz(15734.0);
    auto* proc = new HumProcessor();
    proc->initialize(nullptr);
    proc->setActive(true);
    proc->setProcessing(true);
    const Settings s = settingsFromNorm(live.p);
    HumCore& core = proc->core();
    std::vector<float> a(256), b(256), oa(256), ob(256);
    for (std::size_t p = 0; p + 256 <= x.frames(); p += 256) {
        for (int i = 0; i < 256; ++i) {
            a[static_cast<std::size_t>(i)] = static_cast<float>(x.channel(0)[p + static_cast<std::size_t>(i)]);
            b[static_cast<std::size_t>(i)] = static_cast<float>(x.channel(1)[p + static_cast<std::size_t>(i)]);
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s, false, false);
    }
    std::vector<float> disp(kDisplayFloats);
    proc->makeDisplay(disp.data());
    live.d.fromFloats(disp.data());
    live.p[kNumParams + 0] = (core.inputPeakDb() + 60.0) / 60.0;
    live.p[kNumParams + 1] = (core.reductionDb() + 60.0) / 60.0;
    live.p[kNumParams + 2] = core.lockedHarmonics() / 16.0;
    live.p[kNumParams + 3] = (core.whineDb() + 90.0) / 90.0;
    std::printf("f0 %.3f Hz, %d lines locked, removed %.1f dB re input, whine %.1f dBFS\n", core.fundamentalHz(), core.lockedHarmonics(),
                core.reductionDb(), core.whineDb());
    proc->setProcessing(false);
    proc->setActive(false);
    proc->terminate();
    proc->release();
    if (!shoot(live, argv[3])) return 1;
    VSTGUI::exit();
    return 0;
}
