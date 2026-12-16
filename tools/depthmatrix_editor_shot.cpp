// HEM DepthMatrix - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   depthmatrix_editor_shot <resource-dir> <out-default.png> <out-live.png> [<out-help.png>]
// The "live" picture is real: the engine runs drum-like hits with noise through the "Banjo Space" preset on the
// SLAPBACK / HALL tabs with the TRIGGER ECHO firing; the meters and trigger lamp show the engine's own measurements.
#include "DepthMatrixEditor.h"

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

using namespace hem::dmatrix;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    std::array<double, kNumParams> p = defaultParams();
    double out[5]{};
    std::string label = "Init Preset";
    double param(Steinberg::Vst::ParamID id) const override {
        if (id < static_cast<Steinberg::Vst::ParamID>(kNumParams)) return p[id];
        if (id >= kOutInPeakL && id <= kOutTrigger) return out[id - kOutInPeakL];
        return 0.0;
    }
    std::string presetLabel() const override { return label; }
    int abSlot() const override { return 0; }
};

bool shoot(const PanelData& d, const char* path, bool help = false) {
    DepthMatrixPanel panel = DepthMatrixPanel::build(d, nullptr, PanelActions{});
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
        std::fprintf(stderr, "usage: depthmatrix_editor_shot <resource-dir> <default.png> <live.png> [<help.png>]\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    Data def;
    if (!shoot(def, argv[2])) return 1;

    Data live;
    const auto snap = factorySnapshot(3); // Banjo Space
    for (int i = 0; i < kSnapshotParams; ++i) live.p[static_cast<std::size_t>(i)] = snap[static_cast<std::size_t>(i)];
    live.p[stripId(kTriggerEcho, kSEn)] = 1.0;
    live.p[matrixId(kTriggerEcho, 4)] = normFromSendDb(-6.0);
    live.p[kParamDelayTab] = listNorm(kSlapback, kDelays);
    live.p[kParamReverbTab] = listNorm(kHall, kReverbs);
    live.p[stripId(kDelays + kRoom, kSMute)] = 1.0;
    live.p[stripId(kDelays + kHall, kSSolo)] = 0.0;
    live.p[kParamLockMix] = 1.0;
    live.p[kParamPreset] = normFromPreset(3);
    live.label = std::string(kFactoryNames[3]) + " *";
    DepthMatrixCore core;
    core.prepare(48000.0, 2);
    const Settings s = settingsFromNorm(live.p.data(), 120.0);
    std::mt19937 rng(3);
    std::normal_distribution<double> nd(0.0, 1.0);
    std::vector<float> a(256), b(256), oa(256), ob(256);
    float inL = 0.0f, inR = 0.0f, outL = 0.0f, outR = 0.0f;
    bool lamp = false;
    const int blocks = 48000 * 3 / 256;
    for (int blk = 0; blk < blocks; ++blk) {
        for (int i = 0; i < 256; ++i) {
            const double t = (blk * 256 + i) / 48000.0, ph = std::fmod(t, 0.5);
            const double hit = 0.5 * std::exp(-ph * 30.0) * std::sin(2.0 * 3.14159265 * 80.0 * ph);
            a[static_cast<std::size_t>(i)] = static_cast<float>(hit + 0.04 * nd(rng));
            b[static_cast<std::size_t>(i)] = static_cast<float>(hit * 0.9 + 0.04 * nd(rng));
        }
        const float* in[2] = {a.data(), b.data()};
        float* out[2] = {oa.data(), ob.data()};
        core.process(in, out, 2, 256, s);
        if (blk >= blocks - 4) { // the last ~20 ms, like the editor's 30 Hz meter update
            inL = std::max(inL, core.takeInputPeak(0));
            inR = std::max(inR, core.takeInputPeak(1));
            outL = std::max(outL, core.takeOutputPeak(0));
            outR = std::max(outR, core.takeOutputPeak(1));
            lamp = lamp || core.triggerOpen();
        } else {
            core.takeInputPeak(0), core.takeInputPeak(1), core.takeOutputPeak(0), core.takeOutputPeak(1);
        }
    }
    const auto db = [](float v) { return 20.0 * std::log10(std::max(1e-7f, v)); };
    live.out[0] = meterNorm(db(inL));
    live.out[1] = meterNorm(db(inR));
    live.out[2] = meterNorm(db(outL));
    live.out[3] = meterNorm(db(outR));
    live.out[4] = lamp ? 1.0 : 0.0;
    std::printf("live: input %.1f / %.1f dBFS, output %.1f / %.1f dBFS, trigger %s\n", db(inL), db(inR), db(outL), db(outR), lamp ? "open" : "closed");
    if (!shoot(live, argv[3])) return 1;
    if (argc > 4 && !shoot(def, argv[4], true)) return 1;
    VSTGUI::exit();
    return 0;
}
