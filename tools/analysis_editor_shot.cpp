// HEM Analysis Meters - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   analysis_editor_shot <resource-dir> <out-default.png> <out-live.png> [<out-spectrum.png>]
// The "live" picture is real: the Analysis Meters engine runs on 10 s of the lab mix with injected clicks and a hard-
// clipped last 2 s (a "processed" track), with the clean mix on the side-chain as the original; the panel shows the
// engine's own live values and its 8 s analysis (the app's analysers). The optional third picture is the same data
// with DISPLAY MODE = SPECTRUM, DNA WEIGHTING = A and METER SCALE = PEAK.
#include "AnalysisEditor.h"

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

using namespace hem::analysis;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    double p[kNumParams]{};
    DisplayData d;
    double param(Steinberg::Vst::ParamID id) const override { return id < kNumParams ? p[id] : 0.0; }
    const DisplayData& display() const override { return d; }
};

bool shoot(const PanelData& d, const char* path) {
    AnalysisPanel panel = AnalysisPanel::build(d, nullptr);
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
        std::fprintf(stderr, "usage: analysis_editor_shot <resource-dir> <default.png> <live.png> [<spectrum.png>]\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    for (int i = 0; i < kNumParams; ++i) def.p[i] = kDefaults[i];
    if (!shoot(def, argv[2])) return 1;

    constexpr double fs = 48000.0;
    auto orig = cw::lab::makeCleanStereo(cw::lab::Material::Mix, fs, 10.0, 31);
    auto proc = orig;
    cw::lab::ClickSpec cs;
    (void)cw::lab::injectClicks(proc, cs, 5);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = proc.frames() - static_cast<std::size_t>(2.0 * fs); i < proc.frames(); ++i)
            proc.channel(c)[i] = std::clamp(proc.channel(c)[i] * 3.0, -0.5, 0.5);
    AnalysisCore core;
    core.prepare(fs, 2);
    std::vector<float> a(256), b(256), sa(256), sb(256), oa(256), ob(256);
    for (std::size_t p = 0; p + 256 <= proc.frames(); p += 256) {
        for (int i = 0; i < 256; ++i) {
            const std::size_t q = p + static_cast<std::size_t>(i);
            a[static_cast<std::size_t>(i)] = static_cast<float>(proc.channel(0)[q]);
            b[static_cast<std::size_t>(i)] = static_cast<float>(proc.channel(1)[q]);
            sa[static_cast<std::size_t>(i)] = static_cast<float>(orig.channel(0)[q]);
            sb[static_cast<std::size_t>(i)] = static_cast<float>(orig.channel(1)[q]);
        }
        const float* in[2] = {a.data(), b.data()};
        const float* side[2] = {sa.data(), sb.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, 2, side, 2, out, 2, 256, Settings{}, false);
    }
    core.shutdown();
    if (!core.analyzeNow()) return 1;
    Data live;
    for (int i = 0; i < kNumParams; ++i) live.p[i] = kDefaults[i];
    live.d.live = core.live();
    live.d.snap = core.snapshot();
    live.d.valid = true;
    const auto& S = live.d.snap;
    std::printf("live: integrated %.1f LUFS, short-term %.1f, peak %.1f dBFS, crest %.1f dB, residual %.1f dB\n", live.d.live.integratedLufs,
                live.d.live.shortLufs, live.d.live.peakDb, live.d.live.crestDb, live.d.live.residualDb);
    std::printf("analysis: %zu clicks, %zu clip runs, DNA %s %.0f %% (%s), band %.2f dB, other worst %.0f %% (%s)\n", S.clicks, S.clipRuns,
                S.dnaPass ? "PASS" : "FAIL", S.dnaWorstRatio * 100.0, S.dnaWorst.c_str(), S.bandDb, S.budgetOtherSpent * 100.0,
                S.budgetOtherWorst.c_str());
    if (!shoot(live, argv[3])) return 1;
    if (argc > 4) {
        live.p[kParamDisplay] = 1.0;
        live.p[kParamWeighting] = 0.0;
        live.p[kParamScale] = 2.0 / 3.0;
        if (!shoot(live, argv[4])) return 1;
    }
    VSTGUI::exit();
    return 0;
}
