// HEM SilkContour - engine tests: flat defaults / bypass, every curve against its analog prototype (matched transform),
// the low boost + atten trick, BANDWIDTH, MIDRANGE bells, EQ IN/OUT + section BYPASS, NOISE FILTER notches, TRIM,
// VU + CLIP RESET, gliding knob without clicks, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "SilkContourEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::silkcontour;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<SilkContourEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, const Settings& s) {
    const Buf x = sine(f, -30.0, 1.0);
    return toneDb(run(info(), x, s), f, 24000) - toneDb(x, f, 24000);
}
double curve(const Settings& s, int section, double f) {
    SilkContourEngine e;
    rack::applyDefaults(info(), e);
    for (auto [k, v] : s) e.setParam(k, v);
    return e.sectionDb(section, f);
}
} // namespace

TEST(silkcontour_flat_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf off = run(info(), s, {{kLowBoost, 8.0}, {kHighBoost, 6.0}, {kMidDip, 7.0}, {kBbIn, 0.0}, {kMrIn, 0.0}});
    const Buf by = run(info(), s, {{kLowBoost, 8.0}, {kHighBoost, 6.0}, {kBbTrim, 6.0}, {kMidDip, 7.0}, {kMrNoise, kHum60}, {kBbBypass, 1.0}, {kMrBypass, 1.0}});
    INFO("defaults %.1f dB; both EQ OUT %.1f dB; both BYPASS with everything moved %.1f dB", diffDb(s, o), diffDb(s, off), diffDb(s, by));
    CHECK(diffDb(s, o) < -200.0);
    CHECK(diffDb(s, off) < -200.0);
    CHECK(diffDb(s, by) < -200.0);
}

TEST(silkcontour_curves_match_the_analog_prototypes) {
    struct C { Settings s; int sec; double f; };
    const std::vector<C> cs = {
        {{{kLowBoost, 10.0}}, 0, 20.0}, {{{kLowBoost, 10.0}, {kLowFreq, 3}}, 0, 50.0}, {{{kLowAtten, 10.0}}, 0, 30.0},
        {{{kHighBoost, 10.0}}, 0, 12000.0}, {{{kHighBoost, 10.0}, {kHighFreq, 6}}, 0, 16000.0}, {{{kHighBoost, 6.0}, {kHighFreq, 0}}, 0, 3000.0},
        {{{kHighAtten, 10.0}, {kAttenFreq, 0}}, 0, 15000.0}, {{{kLmBoost, 10.0}}, 1, 500.0}, {{{kMidDip, 10.0}, {kMidFreq, 10}}, 1, 7000.0},
        {{{kHmBoost, 10.0}, {kHmFreq, 4}}, 1, 5000.0},
    };
    for (const auto& c : cs) {
        const double m = gainAt(c.f, c.s), a = curve(c.s, c.sec, c.f);
        INFO("at %.0f Hz: measured %+.2f dB, analog %+.2f dB", c.f, m, a);
        CHECK(std::fabs(m - a) < 0.35);
    }
    // the knob ranges at their centre frequencies
    INFO("HIGH BOOST 10 at 12k %+.2f, LM 10 at 500 %+.2f, MID DIP 10 at 1k %+.2f", gainAt(12000.0, {{kHighBoost, 10.0}}), gainAt(500.0, {{kLmBoost, 10.0}}),
         gainAt(1000.0, {{kMidDip, 10.0}}));
    CHECK(std::fabs(gainAt(12000.0, {{kHighBoost, 10.0}}) - 18.0) < 0.3);
    CHECK(std::fabs(gainAt(500.0, {{kLmBoost, 10.0}}) - 10.0) < 0.2);
    CHECK(std::fabs(gainAt(1000.0, {{kMidDip, 10.0}}) + 10.0) < 0.2);
}

TEST(silkcontour_low_trick) {
    // LOW FREQ 60: boost alone lifts the lows; boost + atten = a bump down low and a dip just above the corner
    const Settings both = {{kLowBoost, 10.0}, {kLowAtten, 10.0}};
    double lowest = 0.0, fDip = 0.0, top = -99.0, fTop = 0.0;
    for (double f = 15.0; f < 600.0; f *= 1.03) {
        const double d = curve(both, 0, f);
        if (d < lowest) { lowest = d; fDip = f; }
        if (d > top) { top = d; fTop = f; }
    }
    const double m = gainAt(fDip, both), mTop = gainAt(fTop, both);
    INFO("boost + atten at 60 Hz: bump %+.2f dB at %.0f Hz, dip %+.2f dB at %.0f Hz (measured %+.2f / %+.2f); boost alone at 30 Hz %+.2f", top, fTop,
         lowest, fDip, mTop, m, gainAt(30.0, {{kLowBoost, 10.0}}));
    CHECK(top > 1.0 && fTop < 60.0);
    CHECK(lowest < -1.0 && fDip > 60.0);
    CHECK(std::fabs(m - lowest) < 0.3);
    CHECK(gainAt(30.0, {{kLowBoost, 10.0}}) > 9.0);
}

TEST(silkcontour_bandwidth) {
    const double sharp = gainAt(6000.0, {{kHighBoost, 10.0}, {kBandwidth, kSharp}});
    const double med = gainAt(6000.0, {{kHighBoost, 10.0}, {kBandwidth, kMedium}});
    const double wide = gainAt(6000.0, {{kHighBoost, 10.0}, {kBandwidth, kWide}});
    INFO("HIGH BOOST 10 at 12 kHz, an octave down at 6 kHz: SHARP %+.2f, MEDIUM %+.2f, WIDE %+.2f", sharp, med, wide);
    CHECK(sharp < med - 2.0);
    CHECK(med < wide - 2.0);
}

TEST(silkcontour_noise_filter_and_trim) {
    for (int n : {kHum50, kHum60}) {
        const double f0 = n == kHum50 ? 50.0 : 60.0;
        const double h1 = gainAt(f0, {{kBbNoise, n}}), h3 = gainAt(3.0 * f0, {{kMrNoise, n}}), pass = gainAt(1000.0, {{kBbNoise, n}});
        INFO("NOISE FILTER %.0f Hz: hum %+.1f dB, 3rd harmonic %+.1f dB, 1 kHz %+.3f dB", f0, h1, h3, pass);
        CHECK(h1 < -30.0);
        CHECK(h3 < -30.0);
        CHECK(std::fabs(pass) < 0.05);
    }
    INFO("TRIMs: broadband -6 %+.2f, midrange +4 %+.2f, both %+.2f", gainAt(1000.0, {{kBbTrim, -6.0}}), gainAt(1000.0, {{kMrTrim, 4.0}}),
         gainAt(1000.0, {{kBbTrim, -6.0}, {kMrTrim, 4.0}}));
    CHECK(std::fabs(gainAt(1000.0, {{kBbTrim, -6.0}}) + 6.0) < 0.02);
    CHECK(std::fabs(gainAt(1000.0, {{kBbTrim, -6.0}, {kMrTrim, 4.0}}) + 2.0) < 0.02);
}

TEST(silkcontour_vu_and_clip) {
    auto e = std::make_unique<SilkContourEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kMrTrim, 6.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -18.0, 2.0), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    INFO("-18 dBFS sine: broadband VU %.2f, midrange VU %.2f (TRIM +6); clip %.0f / %.0f", t.get(kTVuBb), t.get(kTVuMr), t.get(kTClipBb), t.get(kTClipMr));
    CHECK(std::fabs(t.get(kTVuBb)) < 0.1f);
    CHECK(std::fabs(t.get(kTVuMr) - 6.0f) < 0.1f);
    CHECK(t.get(kTClipMr) < 0.5f);
    e->setParam(kMrTrim, 18.0);
    run(info(), sine(1000.0, -12.0, 0.5), {}, 256, e.get());
    e->publish(t);
    CHECK(t.get(kTClipMr) > 0.5f);
    CHECK(t.get(kTClipBb) < 0.5f);
    e->action(2);
    e->publish(t);
    CHECK(t.get(kTClipMr) < 0.5f);
}

TEST(silkcontour_knob_glides) {
    // turning HIGH BOOST 0 -> 10 while a tone plays: the level slides up with no click (largest sample step stays small)
    auto e = std::make_unique<SilkContourEngine>();
    rack::applyDefaults(info(), *e);
    e->prepare(48000.0, 256, 2);
    const Buf x = sine(8000.0, -20.0, 0.6);
    Buf y = x;
    const float* in[2] = {x.ch[0].data(), x.ch[1].data()};
    float* out[2] = {y.ch[0].data(), y.ch[1].data()};
    e->process(in, out, 2, 14400, nullptr, 0);
    e->setParam(kHighBoost, 10.0);
    e->setParam(kBandwidth, kWide);
    const float* in2[2] = {in[0] + 14400, in[1] + 14400};
    float* out2[2] = {out[0] + 14400, out[1] + 14400};
    e->process(in2, out2, 2, 14400, nullptr, 0);
    double step = 0.0, maxAmp = 0.0;
    for (int i = 14000; i < 28800; ++i) {
        step = std::max(step, std::fabs(static_cast<double>(y.ch[0][static_cast<std::size_t>(i)] - y.ch[0][static_cast<std::size_t>(i - 1)])));
        maxAmp = std::max(maxAmp, std::fabs(static_cast<double>(y.ch[0][static_cast<std::size_t>(i)])));
    }
    const double settled = toneDb(y, 8000.0, 24000, 28800) - toneDb(x, 8000.0, 24000, 28800);
    // an 8 kHz sine of amplitude A moves at most 2 pi f / fs * A per sample
    const double ideal = 2.0 * 3.14159265 * 8000.0 / 48000.0 * maxAmp;
    INFO("glide: settled %+.2f dB (analog %+.2f), largest sample step %.4f (a clean sine of that size: %.4f)", settled, curve({{kHighBoost, 10.0}, {kBandwidth, kWide}}, 0, 8000.0),
         step, ideal);
    // (WIDE Q 0.5 at 12 kHz: the matched transform sits ~0.5 dB over the analog curve an octave below)
    CHECK(std::fabs(settled - curve({{kHighBoost, 10.0}, {kBandwidth, kWide}}, 0, 8000.0)) < 0.7);
    CHECK(step < ideal * 1.1);
}

TEST(silkcontour_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
