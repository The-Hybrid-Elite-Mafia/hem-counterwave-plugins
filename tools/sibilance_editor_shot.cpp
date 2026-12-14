// HEM Sibilance Zero - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   sibilance_editor_shot <resource-dir> <out-default.png> <out-live.png>
// The "live" picture is real: the Sibilance Zero engine runs on the lab voice with injected sibilance and the panel
// is drawn at the moment of the deepest cut, with the engine's own spectrum, gain curve and meter values.
#include "SibilanceEditor.h"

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

using namespace hem::sib;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    double p[kNumParams + 3]{};
    DisplayData d;
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < kNumParams) return p[id];
        if (id >= kOutInputDb && id <= kOutBudgetUsed) return p[kNumParams + (id - kOutInputDb)];
        return 0.0;
    }
    const DisplayData& display() const override { return d; }
};

bool shoot(const PanelData& d, const char* path) {
    SibilancePanel panel = SibilancePanel::build(d, nullptr);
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
        std::fprintf(stderr, "usage: sibilance_editor_shot <resource-dir> <default.png> <live.png>\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    for (int i = 0; i < kNumParams; ++i) def.p[i] = kDefaults[i];
    if (!shoot(def, argv[2])) return 1;

    // live: RANGE 9 dB on the lab voice + sibilance, panel captured at the deepest cut
    auto voice = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, 48000.0, 8.0, 2026);
    auto sib = cw::lab::makeSibilance(voice, -6.0, 21, nullptr);
    cw::lab::addInto(voice, sib);
    Data live;
    for (int i = 0; i < kNumParams; ++i) live.p[i] = kDefaults[i];
    live.p[kParamRange] = 9.0 / kRangeMaxDb;
    const Settings s = settingsFromNorm(live.p);
    SibilanceCore core;
    core.prepare(48000.0, 2, 6);
    std::vector<float> a(256), b(256), oa(256), ob(256);
    float best = 0.0f, peakIn = -120.0f;
    for (std::size_t p = 0; p + 256 <= voice.frames(); p += 256) {
        for (int i = 0; i < 256; ++i) {
            a[static_cast<std::size_t>(i)] = static_cast<float>(voice.channel(0)[p + static_cast<std::size_t>(i)]);
            b[static_cast<std::size_t>(i)] = static_cast<float>(voice.channel(1)[p + static_cast<std::size_t>(i)]);
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s, false, false);
        if (core.reductionDb() > best) {
            best = core.reductionDb();
            peakIn = core.inputPeakDb();
            core.readDisplay(live.d.specDb, live.d.gainDb);
            live.p[kNumParams + 0] = (core.inputPeakDb() + 60.0) / 60.0;
            live.p[kNumParams + 1] = core.reductionDb() / kRangeMaxDb;
            live.p[kNumParams + 2] = core.budgetUsed();
        }
    }
    live.d.valid = true;
    live.d.latencySamples = static_cast<double>(core.latencySamples());
    live.d.lookahead = core.lookahead();
    live.d.sampleRate = 48000.0;
    std::printf("deepest cut %.1f dB (input peak %.1f dBFS), budget used %.0f %%\n", best, peakIn, live.p[kNumParams + 2] * 100.0);
    if (!shoot(live, argv[3])) return 1;
    VSTGUI::exit();
    return 0;
}
