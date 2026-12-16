// HEM ChannelMatrix - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   channelmatrix_editor_shot <resource-dir> <out-default.png> <out-live.png> [<out-help.png> [<out-link.png>]]
// The "live" picture is real: the engine runs drum-like hits with noise through the "808 Sub Control" preset pushed
// harder; the band GR meters, output meter and VU show the engine's own measurements.
#include "ChannelMatrixEditor.h"
#include "ChannelMatrixText.h"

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

using namespace hem::cmatrix;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    std::array<double, kNumParams> p = defaultParams();
    double out[kOutListening - kOutInPeakL + 1]{};
    std::string label = "Studio Clean";
    std::string insName, insErr;
    int insLatency = 0, ch = 1, linked = 0;
    std::vector<int> open{1};
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < static_cast<Steinberg::Vst::ParamID>(kNumParams)) return p[id];
        if (id >= kOutInPeakL && id <= kOutListening) return out[id - kOutInPeakL];
        return 0.0;
    }
    std::string presetLabel() const override { return label; }
    int abSlot() const override { return 0; }
    int channel() const override { return ch; }
    std::vector<int> channels() const override { return open; }
    int partners() const override { return linked; }
    std::string insertName() const override { return insName; }
    std::string insertError() const override { return insErr; }
    int insertLatency() const override { return insLatency; }
};

bool shoot(const PanelData& d, const char* path, HelpPage help = HelpPage::None) {
    ChannelMatrixPanel panel = ChannelMatrixPanel::build(d, nullptr, PanelActions{});
    if (help != HelpPage::None) {
        panel.showHelp(help);
        panel.refresh(d, 0.0);
    }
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
        std::fprintf(stderr, "usage: channelmatrix_editor_shot <resource-dir> <default.png> <live.png> [<help.png> [<link.png>]]\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    { // every parameter has a control on the plate (the dropdowns and GROUP drive theirs through actions)
        ChannelMatrixPanel panel = ChannelMatrixPanel::build(def, nullptr, PanelActions{});
        std::array<bool, kNumParams> seen{};
        for (auto& [c, id] : panel.controls) seen[id] = true;
        for (auto id : {kParamPreSlope, kParamInsScExt, kParamKeySource, kParamKeyChannel, kParamGroup, kParamPreset}) seen[id] = true;
        int missing = 0;
        for (int i = 0; i < kNumParams; ++i)
            if (!seen[static_cast<std::size_t>(i)]) {
                std::fprintf(stderr, "no control on the plate for parameter %d (%s)\n", i, paramText(static_cast<std::uint32_t>(i)).title);
                ++missing;
            }
        std::printf("plate controls: %zu, parameters without a control: %d\n", panel.controls.size(), missing);
        panel.root->forget();
        if (missing) return 3;
    }
    if (!shoot(def, argv[2])) return 1;

    Data live;
    const auto snap = factorySnapshot(1); // 808 Sub Control
    for (int i = 0; i < kSnapshotParams; ++i) live.p[static_cast<std::size_t>(i)] = snap[static_cast<std::size_t>(i)];
    live.p[kParamB1Thresh] = linNorm(-30.0, -60.0, 0.0);
    live.p[kParamB2Thresh] = linNorm(-40.0, -60.0, 0.0);
    live.p[kParamCompThresh] = linNorm(-26.0, -60.0, 0.0);
    live.p[kParamVuSource] = 0.5;
    live.p[kParamFocus] = listNorm(kModComp, kNumModules);
    live.p[kParamPreset] = normFromPreset(1);
    live.p[kParamLinkMode] = 1.0;
    live.label = std::string(kFactory[1].name) + " *";
    live.insName = "HEM GraphicForge";
    live.insLatency = 0;
    live.open = {1, 2, 3};
    live.ch = 2;
    live.linked = 1;
    ChannelMatrixEngine core;
    core.prepare(48000.0, 2);
    const Settings s = settingsFromNorm(live.p.data());
    std::mt19937 rng(3);
    std::normal_distribution<double> nd(0.0, 1.0);
    std::vector<float> a(256), b(256), oa(256), ob(256);
    float outL = 0.0f, outR = 0.0f, b1 = 0.0f, b2 = 0.0f;
    const int blocks = 48000 * 3 / 256;
    for (int blk = 0; blk < blocks; ++blk) {
        for (int i = 0; i < 256; ++i) {
            const double t = (blk * 256 + i) / 48000.0, ph = std::fmod(t, 0.5);
            const double hit = 0.6 * std::exp(-ph * 6.0) * std::sin(2.0 * 3.14159265 * 55.0 * ph);
            a[static_cast<std::size_t>(i)] = static_cast<float>(hit + 0.06 * nd(rng));
            b[static_cast<std::size_t>(i)] = static_cast<float>(hit * 0.9 + 0.06 * nd(rng));
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s);
        const float pl = core.takeOutputPeak(0), pr = core.takeOutputPeak(1), g1 = core.takeBandGrDb(0), g2 = core.takeBandGrDb(1);
        (void)core.takeInputPeak(0);
        (void)core.takeInputPeak(1);
        (void)core.takeCompGrDb();
        (void)core.takeGateGrDb();
        if (blk >= blocks - 7) { // about the last 35 ms: one meter update of the editor
            outL = std::max(outL, pl);
            outR = std::max(outR, pr);
            b1 = std::max(b1, g1);
            b2 = std::max(b2, g2);
        }
    }
    const auto db = [](float v) { return 20.0 * std::log10(std::max(1e-7f, v)); };
    live.out[kOutOutPeakL - kOutInPeakL] = meterNorm(db(outL));
    live.out[kOutOutPeakR - kOutInPeakL] = meterNorm(db(outR));
    live.out[kOutB1Gr - kOutInPeakL] = grNorm(b1);
    live.out[kOutB2Gr - kOutInPeakL] = grNorm(b2);
    live.out[kOutVu - kOutInPeakL] = vuNorm(core.vuDb());
    std::printf("live: band 1 GR %.1f dB, band 2 GR %.1f dB, output %.1f / %.1f dBFS, VU %+.1f\n", b1, b2, db(outL), db(outR), core.vuDb());
    if (!shoot(live, argv[3])) return 1;
    if (argc > 4 && !shoot(def, argv[4], HelpPage::Guide)) return 1;
    if (argc > 5 && !shoot(def, argv[5], HelpPage::Link)) return 1;
    VSTGUI::exit();
    return 0;
}
