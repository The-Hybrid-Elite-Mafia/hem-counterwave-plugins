// HEM ImpactCrown - engine tests: neutral defaults / bypass, LOW tuned to the NOTE, BODY / FOCUS / HIGH bands and their
// ENABLEs, ENHANCE adds harmonics only above the SENSITIVITY point, DYNAMIC PUNCH, STEREO IMAGE, the final stage
// (LIMIT / CLIP at OUTPUT PEAK, DRIVE), OUTPUT ATTENUATION, meters, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactCrownEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::impactcrown;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ImpactCrownEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, double db, const Settings& s) {
    const Buf x = sine(f, db, 1.0);
    return toneDb(run(info(), x, s), f, 24000) - toneDb(x, f, 24000);
}
Buf hits(double peakDb, double seconds = 2.0) {
    const int n = static_cast<int>(seconds * 48000.0);
    Buf b;
    b.ch.assign(2, std::vector<float>(static_cast<std::size_t>(n)));
    const double a = std::pow(10.0, peakDb / 20.0);
    for (int i = 0; i < n; ++i) {
        const int t = i % 24000;
        const double v = a * std::exp(-t / (0.12 * 48000.0)) * std::sin(2.0 * 3.14159265358979 * 200.0 * t / 48000.0);
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(v);
    }
    return b;
}
double segDb(const Buf& b, int from, int to) {
    double e = 0.0;
    for (int i = from; i < to; ++i) e += static_cast<double>(b.ch[0][static_cast<std::size_t>(i)]) * b.ch[0][static_cast<std::size_t>(i)];
    return 10.0 * std::log10(e / (to - from) + 1e-30);
}
} // namespace

TEST(impactcrown_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kLow, 80.0}, {kEnhance, 80.0}, {kPunch, 50.0}, {kDrive, 12.0}, {kImage, 60.0}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o, 0), diffDb(s, y, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, y, 0) < -200.0);
}

TEST(impactcrown_low_note) {
    // LOW 100 = +9 dB on the NOTE: G1 at 49 Hz, A1 at 55 Hz
    const double g49 = gainAt(49.0, -24.0, {{kLow, 100.0}}), g55 = gainAt(55.0, -24.0, {{kLow, 100.0}, {kNote, 7.0}});
    const double g200 = gainAt(200.0, -24.0, {{kLow, 100.0}}), off = gainAt(49.0, -24.0, {{kLow, 100.0}, {kLowOn, 0.0}});
    INFO("LOW 100: G1 49 Hz %+.2f dB, A1 55 Hz %+.2f dB, 200 Hz %+.2f dB; ENABLE off %+.3f dB", g49, g55, g200, off);
    CHECK(std::fabs(g49 - 9.0) < 0.3);
    CHECK(std::fabs(g55 - 9.0) < 0.3);
    CHECK(g200 < 1.5);
    CHECK(std::fabs(off) < 0.01);
}

TEST(impactcrown_bands) {
    const double body = gainAt(220.0, -24.0, {{kBody, 100.0}}), focus = gainAt(1600.0, -24.0, {{kFocus, 100.0}});
    const double high = gainAt(16000.0, -24.0, {{kHigh, 100.0}}), highOff = gainAt(16000.0, -24.0, {{kHigh, 100.0}, {kHighOn, 0.0}});
    const double bodyOff = gainAt(220.0, -24.0, {{kBody, 100.0}, {kBodyOn, 0.0}});
    INFO("BODY 100 at 220 Hz %+.2f (off %+.3f); FOCUS 100 at 1.6 kHz %+.2f; HIGH 100 at 16 kHz %+.2f (off %+.3f)", body, bodyOff, focus, high, highOff);
    CHECK(std::fabs(body - 6.0) < 0.2);
    CHECK(std::fabs(focus - 6.0) < 0.2);
    CHECK(high > 7.0 && high < 8.6);
    CHECK(std::fabs(highOff) < 0.01 && std::fabs(bodyOff) < 0.01);
}

TEST(impactcrown_enhance) {
    // a 4 kHz tone at -12 dBFS: ENHANCE adds its 3rd harmonic (12 kHz) above the SENSITIVITY point; at -40 dBFS
    // (below MED -24) nothing happens
    const Buf x = sine(4000.0, -12.0, 1.0), q = sine(4000.0, -40.0, 1.0);
    const Buf y = run(info(), x, {{kEnhance, 100.0}}), yq = run(info(), q, {{kEnhance, 100.0}});
    const Buf yo = run(info(), x, {{kEnhance, 100.0}, {kEnhOn, 0.0}});
    const double h3 = toneDb(y, 12000.0, 24000) - toneDb(y, 4000.0, 24000), h3off = toneDb(yo, 12000.0, 24000);
    const double quiet = toneDb(yq, 4000.0, 24000) - toneDb(q, 4000.0, 24000), quietH = toneDb(yq, 12000.0, 24000);
    INFO("ENHANCE 100, -12 dBFS 4 kHz: 3rd harmonic %.1f dB under the tone (ENABLE off: %.1f dBFS); -40 dBFS tone %+.3f dB, harmonic %.1f dBFS", h3,
         h3off, quiet, quietH);
    CHECK(h3 > -40.0);
    CHECK(h3off < -120.0);
    CHECK(std::fabs(quiet) < 0.05 && quietH < -120.0);
    // SENSITIVITY HIGH (-36) wakes it at -30 dBFS, LOW (-12) does not
    const Buf m = sine(4000.0, -30.0, 1.0);
    const double hHigh = toneDb(run(info(), m, {{kEnhance, 100.0}, {kSens, kSensHigh}}), 12000.0, 24000);
    const double hLow = toneDb(run(info(), m, {{kEnhance, 100.0}, {kSens, kSensLow}}), 12000.0, 24000);
    INFO("-30 dBFS: harmonic with SENSITIVITY HIGH %.1f dBFS, LOW %.1f dBFS", hHigh, hLow);
    CHECK(hHigh > hLow + 40.0);
}

TEST(impactcrown_punch) {
    const Buf x = hits(-12.0, 2.5);
    const Buf y = run(info(), x, {{kPunch, 100.0}});
    double st = 0.0, tl = 0.0;
    for (int h = 2; h < 4; ++h) {
        st += segDb(y, h * 24000, h * 24000 + 600) - segDb(x, h * 24000, h * 24000 + 600);
        tl += segDb(y, h * 24000 + 12000, h * 24000 + 20000) - segDb(x, h * 24000 + 12000, h * 24000 + 20000);
    }
    INFO("DYNAMIC PUNCH 100: hit start %+.1f dB, tail %+.2f dB", st / 2, tl / 2);
    CHECK(st / 2 > 3.0);
    CHECK(std::fabs(tl / 2) < 0.5);
}

TEST(impactcrown_image) {
    Buf x = sine(1000.0, -18.0, 1.0);
    for (auto& v : x.ch[1]) v *= 0.5f; // L louder than R: M 0.75, S 0.25
    const Buf y = run(info(), x, {{kImage, 100.0}});
    Buf right;
    right.ch = {y.ch[1], y.ch[1]};
    const double l = toneDb(y, 1000.0, 24000), r = toneDb(right, 1000.0, 24000);
    const double l0 = toneDb(x, 1000.0, 24000);
    // sides x2: L = 0.75 + 0.5 = 1.25, R = 0.75 - 0.5 = 0.25
    INFO("STEREO IMAGE 100: L %+.2f dB (expected %+.2f), R %+.2f dB re L in (expected %+.2f)", l - l0, 20 * std::log10(1.25), r - l0, 20 * std::log10(0.25));
    CHECK(std::fabs(l - l0 - 20 * std::log10(1.25)) < 0.05);
    CHECK(std::fabs(r - l0 - 20 * std::log10(0.25)) < 0.05);
    const Buf mono = sine(1000.0, -18.0, 1.0);
    CHECK(diffDb(mono, run(info(), mono, {{kImage, 100.0}}), 0) < -120.0);
}

TEST(impactcrown_final_stage) {
    const Buf x = song();
    const double lim = peakDb(run(info(), x, {{kDrive, 12.0}}));
    const double clip = peakDb(run(info(), x, {{kDrive, 12.0}, {kFinal, kClip}}));
    const double ceil = peakDb(run(info(), x, {{kDrive, 12.0}, {kCeiling, -6.0}}));
    const double att = peakDb(run(info(), x, {{kDrive, 12.0}, {kOutAtt, -6.0}}));
    const double louder = segDb(run(info(), x, {{kDrive, 12.0}}), 0, 144000) - segDb(x, 0, 144000);
    INFO("DRIVE 12: LIMIT peak %.2f, CLIP peak %.2f dBFS; OUTPUT PEAK -6: %.2f; ATTENUATION -6: %.2f; loudness %+.1f dB", lim, clip, ceil, att,
         louder);
    CHECK(lim <= -0.99 && lim > -1.2);
    CHECK(clip <= -0.99 && clip > -1.5);
    CHECK(ceil <= -5.99 && ceil > -6.2);
    CHECK(std::fabs(att - lim + 6.0) < 0.05);
    CHECK(louder > 4.0);
}

TEST(impactcrown_meters) {
    auto e = std::make_unique<ImpactCrownEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kDrive, 12.0);
    e->prepare(48000.0, 256, 2);
    run(info(), song(), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    INFO("peak %.2f dBFS, GR %.1f dB, detector %.1f dBFS (%+.1f over MED)", t.get(kTPeak), t.get(kTGr), t.get(kTDet), t.get(kTOver));
    CHECK(t.get(kTPeak) <= -0.99f && t.get(kTPeak) > -1.2f);
    CHECK(t.get(kTGr) > 0.5f);
    CHECK(std::fabs(t.get(kTOver) - (t.get(kTDet) + 24.0f)) < 1e-3f);
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTPeak) < -200.0f);
}

TEST(impactcrown_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
