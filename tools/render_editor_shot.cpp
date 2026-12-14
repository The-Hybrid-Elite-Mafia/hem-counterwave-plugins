// HEM CounterWave Render - draws the real plugin faceplate offscreen and saves it as PNG (look check, no host needed).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
//   render_editor_shot <resource-dir> <out-default.png> <out-rendered.png>
// The "rendered" picture is real: it runs the Render core on the ground-truth lab song (the same core the plugin
// uses) and shows exactly what the panel shows after ANALYZE + RENDER. Nothing on it is a made-up number.
#include "RenderEditor.h"

#include "core/benchmark/Benchmark.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <cstdio>
#include <fstream>
#include <map>


using namespace hem::render;
using namespace VSTGUI;

namespace {
struct Data : PanelData {
    std::map<Steinberg::Vst::ParamID, double> p;
    const Snapshot* snap = nullptr;
    double param(Steinberg::Vst::ParamID id) const override {
        auto it = p.find(id);
        return it == p.end() ? 0.0 : it->second;
    }
    const Snapshot* snapshot() const override { return snap; }
};

bool shoot(const PanelData& d, const char* path) {
    RenderPanel panel = RenderPanel::build(d, nullptr);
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
        std::fprintf(stderr, "usage: render_editor_shot <resource-dir> <default.png> <rendered.png>\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);

    // 1) default load: every control dead flat
    Data def;
    def.p[kParamGain] = 0.5;
    def.p[kParamGuard] = 1.0;
    def.p[kOutState] = 0.0;
    if (!shoot(def, argv[2])) return 1;

    // 2) after ANALYZE + RENDER on the 12 s ground-truth lab song (real numbers from the real core)
    const auto song = cw::bench::makeLabSong(12.0, 48000.0, 7);
    RenderCore core;
    core.prepare(48000.0, 2, 60.0);
    Settings s;
    s.depth = 0.8;
    s.slot[kSlotDeclick] = 0.7;
    s.slot[kSlotDeclip] = 0.5;
    s.slot[kSlotDenoise] = 0.6;
    s.slot[kSlotHum] = 1.0;
    s.slot[kSlotSpectral] = 0.4;
    core.loadClip(song.damaged, 0);
    core.pressAnalyze(s);
    core.waitIdle();
    core.pressRender(s);
    core.waitIdle();
    const Snapshot snap = core.snapshot();
    std::printf("%s\n", snap.status.c_str());
    Data rd;
    rd.snap = &snap;
    rd.p[kParamDenoise] = s.slot[kSlotDenoise];
    rd.p[kParamDeclip] = s.slot[kSlotDeclip];
    rd.p[kParamDeclick] = s.slot[kSlotDeclick];
    rd.p[kParamHum] = s.slot[kSlotHum];
    rd.p[kParamSpectral] = s.slot[kSlotSpectral];
    rd.p[kParamDepth] = s.depth;
    rd.p[kParamGain] = 0.5;
    rd.p[kParamGuard] = 1.0;
    rd.p[kParamGapMethod] = listNorm(1, kGapMethods); // PRIVATE BUILD: show a chip lit (display only)
    rd.p[kOutState] = static_cast<double>(static_cast<int>(core.state())) / 8.0;
    rd.p[kOutCaptured] = static_cast<double>(core.capturedFrames()) / 48000.0 / kMaxCaptureSeconds;
    rd.p[kOutDnaPass] = core.meter(0);
    rd.p[kOutDnaMargin] = core.meter(1);
    rd.p[kOutBudgetUsed] = core.meter(2);
    rd.p[kOutChange] = (core.meter(3) + 60.0) / 60.0;
    if (!shoot(rd, argv[3])) return 1;
    VSTGUI::exit();
    return 0;
}
