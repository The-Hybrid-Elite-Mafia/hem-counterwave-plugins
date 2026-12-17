// HEM Elite Rack - draws a rack plugin's real faceplate offscreen to PNG (Linux, no host): look checks for Steve.
//   <plugin>_shot <resource-dir> <out.png> [scale] [preset-index] [wav-to-play]
// With a wav, the plugin's engine really plays it (with the preset) and the meters / analyser show the result.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackPlugin.h"
#include "RackUi.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

using namespace VSTGUI;
using namespace hem::rack;

namespace {
struct ShotCtx : UiContext {
    std::vector<double> v;
    Telemetry tel;
    const PluginInfo& info() const override { return pluginInfo(); }
    double norm(int p) const override { return v[static_cast<std::size_t>(p)]; }
    float tele(int s) const override { return tel.get(s); }
    void beginEdit(int) override {}
    void performEdit(int p, double n) override { v[static_cast<std::size_t>(p)] = n; }
    void endEdit(int) override {}
    void action(int) override {}
};

std::vector<std::vector<float>> readWavSimple(const char* path, double& fs) {
    std::ifstream f(path, std::ios::binary);
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<std::vector<float>> out;
    if (d.size() < 44) return out;
    std::size_t p = 12;
    int ch = 0, bits = 0;
    while (p + 8 <= d.size()) {
        const unsigned len = d[p + 4] | (d[p + 5] << 8) | (d[p + 6] << 16) | (static_cast<unsigned>(d[p + 7]) << 24);
        if (!std::memcmp(&d[p], "fmt ", 4)) {
            ch = d[p + 10] | (d[p + 11] << 8);
            fs = d[p + 12] | (d[p + 13] << 8) | (d[p + 14] << 16);
            bits = d[p + 22] | (d[p + 23] << 8);
        } else if (!std::memcmp(&d[p], "data", 4) && ch > 0 && bits == 16) {
            const std::size_t n = len / static_cast<unsigned>(2 * ch);
            out.assign(2, std::vector<float>(n));
            for (std::size_t i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c) {
                    const std::size_t o = p + 8 + (i * static_cast<std::size_t>(ch) + static_cast<std::size_t>(std::min(c, ch - 1))) * 2;
                    out[static_cast<std::size_t>(c)][i] = static_cast<float>(static_cast<short>(d[o] | (d[o + 1] << 8))) / 32768.0f;
                }
            return out;
        }
        p += 8 + len + (len & 1);
    }
    return out;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: shot <resource-dir> <out.png> [scale] [preset] [wav]\n");
        return 2;
    }
    VSTGUI::init(nullptr);
    std::string res = argv[1];
    if (res.back() != '/') res += '/';
    if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(res);
    const double scale = argc > 3 ? std::atof(argv[3]) : 0.7;
    const int preset = argc > 4 ? std::atoi(argv[4]) : -1;

    ShotCtx ctx;
    const auto& inf = pluginInfo();
    for (const auto& p : inf.params) ctx.v.push_back(p.defNorm());
    if (preset >= 0) ctx.applyPreset(preset);
    std::unique_ptr<Engine> keep; // stays alive while the plate is drawn (StemCouncil's strip row reads live instances)
    if (argc > 5) {
        double fs = 48000;
        auto audio = readWavSimple(argv[5], fs);
        auto e = inf.makeEngine();
        for (std::size_t i = 0; i < inf.params.size(); ++i) e->setParam(static_cast<int>(i), inf.params[i].toPlain(ctx.v[i]));
        e->prepare(fs, 512, 2);
        if (!audio.empty()) {
            std::vector<float> o0(512), o1(512);
            const std::size_t n = audio[0].size();
            for (int rep = 0; rep < 3; ++rep)
                for (std::size_t s = 0; s + 512 <= n; s += 512) {
                    const float* ip[2] = {audio[0].data() + s, audio[1].data() + s};
                    float* op[2] = {o0.data(), o1.data()};
                    e->process(ip, op, 2, 512, nullptr, 0);
                    e->publish(ctx.tel);
                    if (s + 1024 > n / 2 && s <= n / 2) break; // freeze the meters mid-song, where it is loud
                }
        }
        ctx.tel.set(Telemetry::kLatencySlot, static_cast<float>(e->latencySamples()));
        keep = std::move(e);
    }
    auto frame = makeOwned<CBitmap>("rack_frame.png");
    auto knob = makeOwned<CBitmap>("rack_knob.png");
    UiBuilder b(ctx, frame, knob);
    inf.buildUi(b);
    Plate* plate = b.plate();
    for (int i = 0; i < 40; ++i) plate->tickAll(); // let needles settle
    const CRect r = plate->getViewSize();
    auto oc = COffscreenContext::create(CPoint(r.getWidth() * scale, r.getHeight() * scale), 1.0);
    if (!oc) return 1;
    oc->beginDraw();
    {
        CDrawContext::Transform t(*oc, CGraphicsTransform().scale(scale, scale));
        plate->drawRect(oc, r);
    }
    oc->endDraw();
    auto png = getPlatformFactory().createBitmapMemoryPNGRepresentation(oc->getBitmap()->getPlatformBitmap());
    plate->forget();
    std::ofstream f(argv[2], std::ios::binary);
    f.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return png.empty() ? 1 : 0;
}
