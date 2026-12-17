// HEM ImpactGuide - engine tests: THRESHOLD 0 / bypass = the time-aligned dry, a resonance sticking out of noise is
// cut while the noise around it stays, THRESHOLD limits the depth, FOCUS and TILT move where it works, SPEED and KNEE,
// WET / DRY, AUTO GAIN, LEVEL MATCH, LOW LATENCY mode, meters, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactGuideEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::impactguide;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ImpactGuideEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
// pink noise with a loud ringing tone in it
Buf ringing(double f, double toneDb = -20.0) {
    Buf n = pink(-30.0, 3.0);
    const Buf t = sine(f, toneDb, 3.0);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < n.ch[0].size(); ++i) n.ch[static_cast<std::size_t>(c)][i] += t.ch[static_cast<std::size_t>(c)][i];
    return n;
}
struct Res {
    double tone, band; // tone change, change of the noise an octave away (dB)
};
Res measure(double f, const Settings& s, double ringDb = -20.0) {
    const Buf x = ringing(f, ringDb);
    auto e = std::make_unique<ImpactGuideEngine>();
    rack::applyDefaults(info(), *e);
    for (auto [k, v] : s) e->setParam(k, v);
    e->prepare(48000.0, 256, 2);
    const Buf y = run(info(), x, s, 256, e.get());
    const int L = e->latencySamples();
    const double tone = toneDb(y, f, 96000 + L, 144000 + L) - toneDb(x, f, 96000, 144000);
    const double fo = f * 2.0 * 1.07;
    const double band = toneDb(y, fo, 96000 + L, 144000 + L) - toneDb(x, fo, 96000, 144000);
    return {tone, band};
}
} // namespace

TEST(impactguide_defaults_and_bypass) {
    const Buf s = song();
    auto e = std::make_unique<ImpactGuideEngine>();
    rack::applyDefaults(info(), *e);
    e->prepare(48000.0, 256, 2);
    const int L = e->latencySamples();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kThreshold, -30.0}, {kFocusGain, 12.0}, {kMix, 50.0}, {kOutput, 6.0}, {kBypass, 1.0}});
    INFO("latency %d samples; THRESHOLD 0 vs the input %d samples later %.1f dB; MASTER BYPASS %.1f dB", L, L, diffDb(s, o, L), diffDb(s, y, L));
    CHECK(L == 2048);
    CHECK(diffDb(s, o, L) < -200.0);
    CHECK(diffDb(s, y, L) < -200.0);
}

TEST(impactguide_cuts_resonance) {
    const Res r = measure(1000.0, {{kThreshold, -24.0}});
    const Res shallow = measure(1000.0, {{kThreshold, -3.0}});
    INFO("a -20 dBFS 1 kHz ring in -30 dBFS pink noise: THRESHOLD -24 cuts it %+.1f dB (noise an octave up %+.2f dB); THRESHOLD -3 %+.1f dB",
         r.tone, r.band, shallow.tone);
    CHECK(r.tone < -10.0);
    CHECK(std::fabs(r.band) < 1.5);
    CHECK(shallow.tone > -3.3 && shallow.tone < -1.5);
}

TEST(impactguide_focus_tilt) {
    // a small ring at 3 kHz: FOCUS +12 on it cuts more, FOCUS -12 lets it through
    const Res base = measure(3000.0, {{kThreshold, -24.0}}, -32.0);
    const Res up = measure(3000.0, {{kThreshold, -24.0}, {kFocusFreq, 3000.0}, {kFocusGain, 12.0}}, -32.0);
    const Res dn = measure(3000.0, {{kThreshold, -24.0}, {kFocusFreq, 3000.0}, {kFocusGain, -12.0}}, -32.0);
    const Res bright = measure(3000.0, {{kThreshold, -24.0}, {kTilt, 100.0}}, -32.0);
    const Res dark = measure(3000.0, {{kThreshold, -24.0}, {kTilt, -100.0}}, -32.0);
    INFO("a -32 dBFS 3 kHz ring: plain %+.1f, FOCUS +12 %+.1f, FOCUS -12 %+.1f, TILT BRIGHT %+.1f, DARK %+.1f dB", base.tone, up.tone, dn.tone,
         bright.tone, dark.tone);
    CHECK(up.tone < base.tone - 3.0);
    CHECK(dn.tone > base.tone + 3.0);
    CHECK(bright.tone > base.tone + 1.5);
    CHECK(dark.tone < base.tone - 1.5);
}

TEST(impactguide_speed_knee) {
    // a ring that switches on at 1 s: after 20 ms FAST has cut far more than SLOW
    Buf x = ringing(1000.0);
    const Buf n = pink(-30.0, 3.0, 48000.0, 2, 1);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 48000; ++i) x.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = n.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
    const auto early = [&](double speed) {
        auto e = std::make_unique<ImpactGuideEngine>();
        rack::applyDefaults(info(), *e);
        e->setParam(kThreshold, -24.0);
        e->setParam(kSpeed, speed);
        e->prepare(48000.0, 256, 2);
        const Buf y = run(info(), x, {{kThreshold, -24.0}, {kSpeed, speed}}, 256, e.get());
        const int L = e->latencySamples();
        return toneDb(y, 1000.0, 48000 + 2400 + L, 48000 + 7200 + L) - toneDb(x, 1000.0, 48000 + 2400, 48000 + 7200);
    };
    const double fast = early(100.0), slow = early(0.0);
    // a ring that only just sticks out: HARD leaves it, SOFT's knee already starts to work on it
    const Res hard = measure(1000.0, {{kThreshold, -24.0}, {kKnee, kHard}}, -58.0), soft = measure(1000.0, {{kThreshold, -24.0}, {kKnee, kSoft}}, -58.0);
    INFO("50-150 ms after a ring starts: FAST %+.1f dB, SLOW %+.1f dB; a faint ring: KNEE HARD %+.2f, SOFT %+.2f dB", fast, slow, hard.tone, soft.tone);
    CHECK(fast < slow - 4.0);
    CHECK(soft.tone < hard.tone - 0.4);
}

TEST(impactguide_mix_auto_lowlatency) {
    const Res full = measure(1000.0, {{kThreshold, -24.0}});
    const Res half = measure(1000.0, {{kThreshold, -24.0}, {kMix, 50.0}});
    const Res ll = measure(1000.0, {{kThreshold, -24.0}, {kMode, kLowLatency}});
    const Res out = measure(1000.0, {{kOutput, -6.0}});
    INFO("WET 100 %+.1f dB, WET 50 %+.1f dB; LOW LATENCY %+.1f dB; OUTPUT -6 at THRESHOLD 0: %+.2f dB", full.tone, half.tone, ll.tone, out.tone);
    CHECK(half.tone > -6.5 && half.tone < full.tone + 12.0 && half.tone < -3.0);
    CHECK(ll.tone < -5.0); // 512-point frames: the ring stands out less from the noise in each wider bin
    CHECK(std::fabs(out.tone + 6.0) < 0.05);
    auto e = std::make_unique<ImpactGuideEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kMode, kLowLatency);
    e->prepare(48000.0, 256, 2);
    CHECK(e->latencySamples() == 512);
    // AUTO GAIN: the power lost to the cut comes back
    auto a = std::make_unique<ImpactGuideEngine>();
    rack::applyDefaults(info(), *a);
    a->setParam(kThreshold, -24.0);
    a->setParam(kAutoGain, 1.0);
    a->prepare(48000.0, 256, 2);
    const Buf x = ringing(1000.0);
    const Buf y = run(info(), x, {{kThreshold, -24.0}, {kAutoGain, 1.0}}, 256, a.get());
    const Buf yn = run(info(), x, {{kThreshold, -24.0}});
    const double pa = rmsDb(y, 120000), pn = rmsDb(yn, 120000), px = rmsDb(x, 120000);
    INFO("power: input %.2f, cut %.2f, cut + AUTO GAIN %.2f dBFS (auto %+.2f dB)", px, pn, pa, a->autoGainDb());
    CHECK(std::fabs(pa - px) < 1.0);
    CHECK(pn < px - 3.0);
}

TEST(impactguide_level_match) {
    auto e = std::make_unique<ImpactGuideEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kThreshold, -24.0);
    e->prepare(48000.0, 256, 2);
    run(info(), ringing(1000.0), {{kThreshold, -24.0}}, 256, e.get());
    int idx = -1;
    double v = 0.0;
    CHECK(!e->outputParam(idx, v));
    e->action(2);
    CHECK(e->outputParam(idx, v));
    INFO("LEVEL MATCH sets OUTPUT GAIN to %+.2f dB", v);
    CHECK(idx == kOutput && v > 3.0 && v < 12.0);
    CHECK(!e->outputParam(idx, v));
}

TEST(impactguide_meters) {
    auto e = std::make_unique<ImpactGuideEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kThreshold, -24.0);
    e->prepare(48000.0, 256, 2);
    run(info(), ringing(1000.0), {{kThreshold, -24.0}}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    // the GR display peaks near 1 kHz
    int best = 0;
    for (int i = 0; i < dsp::Analyzer::kPoints; ++i)
        if (t.get(kTGr + i) > t.get(kTGr + best)) best = i;
    INFO("GR display peaks at %.0f Hz (%.1f dB); max %.1f; VU in %.1f out %.1f", dsp::Analyzer::freqOf(best), t.get(kTGr + best), t.get(kTMaxGr),
         t.get(kTVuIn), t.get(kTVuOut));
    CHECK(std::fabs(std::log2(dsp::Analyzer::freqOf(best) / 1000.0)) < 0.1);
    CHECK(t.get(kTMaxGr) > 10.0f);
    CHECK(t.get(kTVuOut) < t.get(kTVuIn) - 3.0f);
    CHECK(t.get(kTClipIn) < 0.5f);
}

TEST(impactguide_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
