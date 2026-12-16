// HEM Elite Rack - VST3-level test every rack plugin runs (processor + controller from the plugin's own code):
// stereo/mono buses, defaults safe, every control changes the sound, bypass is exact and latency-aligned,
// state save/restore, parameter text round trip.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackController.h"
#include "RackProcessor.h"
#include "tests/TestHarness.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace hem::rack;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 512;

struct Rig {
    HostApplication host;
    std::unique_ptr<RackProcessor> p;
    std::vector<std::vector<float>> in, out;
    explicit Rig(int channels = 2) {
        p = std::make_unique<RackProcessor>(pluginInfo());
        p->initialize(&host);
        SpeakerArrangement a = channels == 2 ? SpeakerArr::kStereo : SpeakerArr::kMono;
        SpeakerArrangement ins[2] = {a, SpeakerArr::kStereo};
        p->setBusArrangements(ins, pluginInfo().sidechain ? 2 : 1, &a, 1);
        ProcessSetup ps{kRealtime, kSample32, kBlock, kFs};
        p->setupProcessing(ps);
        p->setActive(true);
        p->setProcessing(true);
    }
    ~Rig() {
        p->setProcessing(false);
        p->setActive(false);
        p->terminate();
    }
    // run `src` (channels x frames) through, applying `changes` (param id, normalized) at the first block
    std::vector<std::vector<float>> run(const std::vector<std::vector<float>>& src, std::vector<std::pair<int, double>> changes) {
        const int ch = static_cast<int>(src.size()), n = static_cast<int>(src[0].size());
        std::vector<std::vector<float>> res(static_cast<std::size_t>(ch), std::vector<float>(static_cast<std::size_t>(n)));
        std::vector<float> sideBuf(kBlock, 0.0f);
        for (int s = 0; s < n; s += kBlock) {
            const int m = std::min(kBlock, n - s);
            std::vector<float*> ip, op;
            for (int c = 0; c < ch; ++c) {
                ip.push_back(const_cast<float*>(src[static_cast<std::size_t>(c)].data()) + s);
                op.push_back(res[static_cast<std::size_t>(c)].data() + s);
            }
            float* sp[2] = {sideBuf.data(), sideBuf.data()};
            AudioBusBuffers ib[2]{}, ob{};
            ib[0].numChannels = ch;
            ib[0].channelBuffers32 = ip.data();
            ib[1].numChannels = 2;
            ib[1].channelBuffers32 = sp;
            ob.numChannels = ch;
            ob.channelBuffers32 = op.data();
            ParameterChanges pc;
            if (s == 0)
                for (auto [id, v] : changes) {
                    int32 idx = 0;
                    if (auto* q = pc.addParameterData(static_cast<ParamID>(id), idx)) q->addPoint(0, v, idx);
                }
            ProcessData d{};
            d.processMode = kRealtime;
            d.symbolicSampleSize = kSample32;
            d.numSamples = m;
            d.numInputs = pluginInfo().sidechain ? 2 : 1;
            d.numOutputs = 1;
            d.inputs = ib;
            d.outputs = &ob;
            d.inputParameterChanges = &pc;
            p->process(d);
        }
        return res;
    }
};

std::vector<std::vector<float>> testSignal(int ch, double seconds) {
    // pink-ish noise + a 110 Hz tone + 4 kHz tone bursts: lows, highs, transients and level all present
    // portable Gaussian (Box-Muller on raw mt19937 output): std::normal_distribution differs between GCC and MSVC,
    // so the signal (and every level the tests measure) would differ between the Linux and Windows runs
    std::mt19937 rng(7);
    const auto nd = [](std::mt19937& g) {
        const double u1 = (static_cast<double>(g()) + 1.0) / 4294967297.0, u2 = static_cast<double>(g()) / 4294967296.0;
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * std::numbers::pi * u2);
    };
    const int n = static_cast<int>(seconds * kFs);
    std::vector<std::vector<float>> s(static_cast<std::size_t>(ch), std::vector<float>(static_cast<std::size_t>(n)));
    double b0 = 0, b1 = 0, b2 = 0;
    for (int i = 0; i < n; ++i) {
        const double w = nd(rng);
        b0 = 0.99765 * b0 + w * 0.0990460;
        b1 = 0.96300 * b1 + w * 0.2965164;
        b2 = 0.57000 * b2 + w * 1.0526913;
        const double t = i / kFs;
        const double burst = std::fmod(t, 0.25) < 0.03 ? 1.0 : 0.0;
        const double x = 0.05 * (b0 + b1 + b2 + w * 0.1848) + 0.25 * std::sin(2 * std::numbers::pi * 110 * t) +
                         0.2 * burst * std::sin(2 * std::numbers::pi * 4000 * t);
        for (int c = 0; c < ch; ++c) s[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = static_cast<float>(x * (c ? 0.9 : 1.0));
    }
    return s;
}

double maxDiff(const std::vector<std::vector<float>>& a, const std::vector<std::vector<float>>& b, int from) {
    double m = 0;
    for (std::size_t c = 0; c < a.size(); ++c)
        for (std::size_t i = static_cast<std::size_t>(from); i < a[c].size(); ++i) m = std::max(m, static_cast<double>(std::fabs(a[c][i] - b[c][i])));
    return m;
}
bool finite(const std::vector<std::vector<float>>& a) {
    for (const auto& c : a)
        for (float x : c)
            if (!std::isfinite(x)) return false;
    return true;
}
} // namespace

TEST(rack_defaults_are_safe_stereo_and_mono) {
    for (int ch : {2, 1}) {
        Rig r(ch);
        const auto in = testSignal(ch, 1.0);
        const auto out = r.run(in, {});
        CHECK(finite(out));
        double pk = 0;
        for (const auto& c : out)
            for (float x : c) pk = std::max(pk, static_cast<double>(std::fabs(x)));
        INFO("%s %s defaults: output peak %.2f dBFS", pluginInfo().name.c_str(), ch == 2 ? "stereo" : "mono", 20 * std::log10(pk + 1e-30));
        CHECK(pk < 1.0); // never clips on default load
    }
}

TEST(rack_every_control_changes_the_sound) {
    const auto& inf = pluginInfo();
    const auto in = testSignal(2, 1.5);
    std::vector<std::pair<int, double>> setup;
    for (auto [i, v] : inf.testSetup) setup.push_back({i, inf.params[static_cast<std::size_t>(i)].toNorm(v)});
    Rig base;
    const auto ref = base.run(in, setup);
    int tested = 0;
    for (int i = 0; i < static_cast<int>(inf.params.size()); ++i) {
        const Param& p = inf.params[static_cast<std::size_t>(i)];
        if (p.display || p.hidden || std::find(inf.testSkip.begin(), inf.testSkip.end(), i) != inf.testSkip.end()) continue;
        double cur = p.defNorm();
        for (auto [k, v] : setup)
            if (k == i) cur = v;
        const double alt = p.steps() > 0 ? (cur >= 0.5 ? 0.0 : 1.0) : (cur > 0.5 ? 0.15 : 0.85);
        auto ch = setup;
        ch.push_back({i, alt});
        Rig r;
        const auto out = r.run(in, ch);
        const double d = 20 * std::log10(maxDiff(ref, out, static_cast<int>(0.5 * kFs)) + 1e-30);
        if (d < -60.0) INFO("control '%s' moved to %s made no audible change (%.1f dB)", p.name.c_str(), p.format(p.toPlain(alt)).c_str(), d);
        CHECK(d > -60.0);
        CHECK(finite(out));
        ++tested;
    }
    INFO("%d controls each changed the output", tested);
}

TEST(rack_bypass_is_exact_and_latency_aligned) {
    Rig r;
    const int nParams = static_cast<int>(pluginInfo().params.size());
    const auto in = testSignal(2, 1.0);
    const auto out = r.run(in, {{nParams, 1.0}});
    const int L = static_cast<int>(r.p->getLatencySamples());
    double m = 0;
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = static_cast<std::size_t>(0.1 * kFs); i < in[c].size(); ++i)
            m = std::max(m, static_cast<double>(std::fabs(out[c][i] - in[c][i - static_cast<std::size_t>(L)])));
    INFO("bypass: latency %d samples, largest difference from the dry input %.2e", L, m);
    CHECK(m == 0.0);
}

TEST(rack_state_round_trip_and_parameter_text) {
    const auto& inf = pluginInfo();
    Rig a;
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    std::vector<std::pair<int, double>> ch;
    for (int i = 0; i < static_cast<int>(inf.params.size()); ++i) ch.push_back({i, u(rng)});
    a.run(testSignal(2, 0.05), ch);
    MemoryStream s1, s2;
    CHECK(a.p->getState(&s1) == kResultOk);
    Rig b;
    s1.seek(0, IBStream::kIBSeekSet, nullptr);
    CHECK(b.p->setState(&s1) == kResultOk);
    CHECK(b.p->getState(&s2) == kResultOk);
    int64 l1 = 0, l2 = 0;
    s1.seek(0, IBStream::kIBSeekEnd, &l1);
    s2.seek(0, IBStream::kIBSeekEnd, &l2);
    CHECK(l1 == l2 && l1 > 0);
    CHECK(std::memcmp(s1.getData(), s2.getData(), static_cast<std::size_t>(l1)) == 0);

    HostApplication host;
    RackController c(inf);
    CHECK(c.initialize(&host) == kResultOk);
    CHECK(c.getParameterCount() == static_cast<int32>(inf.params.size()) + 1 + (inf.midiLearn ? 128 : 0));
    s1.seek(0, IBStream::kIBSeekSet, nullptr);
    CHECK(c.setComponentState(&s1) == kResultOk);
    for (auto [i, v] : ch) CHECK_NEAR(c.getParamNormalized(static_cast<ParamID>(i)), v, 1e-12);
    // every parameter's text reads back to the same value
    int bad = 0;
    for (int i = 0; i < static_cast<int>(inf.params.size()); ++i) {
        String128 t{};
        const double n = inf.params[static_cast<std::size_t>(i)].defNorm();
        c.getParamStringByValue(static_cast<ParamID>(i), n, t);
        ParamValue back = -1;
        if (c.getParamValueByString(static_cast<ParamID>(i), t, back) != kResultOk || std::fabs(back - n) > 0.02) ++bad;
    }
    CHECK(bad == 0);
    c.terminate();
}
