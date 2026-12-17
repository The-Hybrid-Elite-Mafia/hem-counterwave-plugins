// HEM ReelAura - engine tests: exact latency-aligned bypass, calibrated clean defaults, SATURATION + character, SPEED
// bump / gap loss, BIAS, wow & flutter, noise, TRACK SELECT, VUs (calibration / source), clip lamp, delay types / sync /
// link / levels / routing / filters, INVERSE LINK, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "ReelAuraEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::reelaura;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<ReelAuraEngine>(); };
        return p;
    }();
    return i;
}
int latency() {
    ReelAuraEngine e;
    rack::applyDefaults(info(), e);
    e.prepare(48000.0, 256, 2);
    return e.latencySamples();
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, double db, const Settings& s, int ch = 0) {
    const Buf x = sine(f, db, 2.0);
    return toneDb(run(info(), x, s), f, 48000, 96000, ch) - toneDb(x, f, 48000, 96000, ch);
}
// 2nd + 3rd harmonic level relative to the fundamental
double thd(double f, double db, const Settings& s) {
    const Buf y = run(info(), sine(f, db, 2.0), s);
    const double h1 = toneDb(y, f, 48000), h2 = toneDb(y, 2 * f, 48000), h3 = toneDb(y, 3 * f, 48000);
    return 10.0 * std::log10(std::pow(10.0, (h2 - h1) / 10.0) + std::pow(10.0, (h3 - h1) / 10.0));
}
Buf impulse(double seconds) {
    Buf b = silence(seconds);
    b.ch[0][1000] = b.ch[1][1000] = 0.25f;
    return b;
}
int peakAt(const Buf& b, int c, int from, int to) {
    int k = from;
    for (int i = from; i < to; ++i)
        if (std::fabs(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]) > std::fabs(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)])) k = i;
    return k;
}
} // namespace

TEST(reelaura_bypass_and_clean_defaults) {
    const Buf s = song();
    const int L = latency();
    const Buf y = run(info(), s, {{kSaturation, 80.0}, {kWowDepth, 60.0}, {kLevelL, 0.0}, {kNoiseOn, 1.0}, {kBypass, 1.0}});
    INFO("latency %d samples (%.2f ms); MASTER BYPASS vs the delayed input %.1f dB", L, L / 48.0, diffDb(s, y, L));
    CHECK(L > 0 && L < 300);
    CHECK(diffDb(s, y, L) < -200.0);
    const double g1k = gainAt(1000.0, -18.0, {}), g100 = gainAt(100.0, -18.0, {}), g10k = gainAt(10000.0, -18.0, {});
    const Buf d = run(info(), s, {});
    INFO("defaults (15 IPS, A, SATURATION 0): 1 kHz %+.2f dB, 100 Hz %+.2f dB, 10 kHz %+.2f dB; song peak %.2f -> %.2f dBFS", g1k, g100, g10k,
         peakDb(s), peakDb(d));
    CHECK(std::fabs(g1k) < 0.3);
    CHECK(std::fabs(g100) < 1.0 && std::fabs(g10k) < 1.0);
    CHECK(peakDb(d) < 0.0);
}

TEST(reelaura_saturation_and_character) {
    const double t0 = thd(200.0, -12.0, {}), t60 = thd(200.0, -12.0, {{kSaturation, 60.0}}), t100 = thd(200.0, -12.0, {{kSaturation, 100.0}});
    const double a = thd(200.0, -12.0, {{kSaturation, 60.0}, {kCharacter, kCharA}}), c = thd(200.0, -12.0, {{kSaturation, 60.0}, {kCharacter, kCharC}});
    const double lvl = gainAt(1000.0, -18.0, {{kSaturation, 60.0}});
    INFO("THD of a -12 dBFS 200 Hz tone: SAT 0 %.1f dB, 60 %.1f dB, 100 %.1f dB; at 60: A %.1f, C %.1f; -18 dBFS level at SAT 60 %+.2f dB", t0, t60, t100,
         a, c, lvl);
    CHECK(t60 > t0 + 15.0);
    CHECK(t100 > t60 + 3.0);
    CHECK(c > a + 3.0);
    CHECK(std::fabs(lvl) < 1.5);
}

TEST(reelaura_speed_and_bias) {
    const double b15 = gainAt(52.0, -24.0, {}), b75 = gainAt(32.0, -24.0, {{kSpeed, 7.5}});
    const double h15 = gainAt(16000.0, -24.0, {}), h75 = gainAt(16000.0, -24.0, {{kSpeed, 7.5}});
    const double nom = gainAt(10000.0, -24.0, {}), b5 = gainAt(10000.0, -24.0, {{kBias, kBias5}});
    INFO("head bump: 15 IPS @52 Hz %+.2f dB, 7.5 IPS @32 Hz %+.2f dB; 16 kHz: 15 IPS %+.2f, 7.5 IPS %+.2f; 10 kHz BIAS NOM %+.2f, +5 %+.2f", b15, b75, h15,
         h75, nom, b5);
    CHECK(b15 > 1.0 && b75 > b15 + 0.3);
    CHECK(h75 < h15 - 3.0);
    CHECK(b5 < nom - 1.5);
}

TEST(reelaura_wow_flutter_noise_track) {
    const double clean = gainAt(3000.0, -18.0, {}), wow = gainAt(3000.0, -18.0, {{kWowDepth, 100.0}, {kWowRate, 2.0}});
    INFO("3 kHz tone energy at its own frequency: clean %+.2f dB, WOW 100 %+.2f dB (the pitch moves)", clean, wow);
    CHECK(wow < clean - 3.0);
    // flutter: 0.15 %% at 8 Hz puts sidebands 8 Hz either side of the tone (about -11 dB); none without it
    auto side = [](const Settings& s) {
        const Buf y = run(info(), sine(3000.0, -18.0, 2.0), s);
        return toneDb(y, 3008.0, 48000, 96000) - toneDb(y, 3000.0, 48000, 96000);
    };
    const double s0 = side({}), s1 = side({{kFlutDepth, 100.0}, {kFlutRate, 8.0}});
    INFO("8 Hz sideband: clean %.1f dB, FLUTTER 100 %.1f dB", s0, s1);
    CHECK(s1 > -16.0);
    CHECK(s0 < -60.0);
    const Buf z = silence(1.0);
    const Buf n0 = run(info(), z, {}), n1 = run(info(), z, {{kNoiseOn, 1.0}, {kNoiseLevel, 100.0}}), n2 = run(info(), z, {{kNoiseOn, 1.0}, {kNoiseLevel, 0.0}});
    INFO("NOISE: off %.1f dBFS, ON level 100 %.1f dBFS, ON level 0 %.1f dBFS; 8 kHz vs 300 Hz in the hiss %.1f dB", rmsDb(n0), rmsDb(n1), rmsDb(n2),
         toneDb(n1, 8000.0, 4800) - toneDb(n1, 300.0, 4800));
    CHECK(rmsDb(n0) < -200.0);
    CHECK(rmsDb(n1) > -66.0 && rmsDb(n1) < -50.0);
    CHECK(rmsDb(n2) < rmsDb(n1) - 30.0);
    Buf st = sine(1000.0, -18.0, 1.0);
    for (auto& v : st.ch[1]) v = 0.0f;
    const Buf ta = run(info(), st, {{kTrack, kTrackA}}), tb = run(info(), st, {{kTrack, kTrackB}});
    INFO("left-only tone: TRACK A -> R %.1f dBFS; TRACK B -> L %.1f dBFS", toneDb(ta, 1000.0, 24000, -1, 1), toneDb(tb, 1000.0, 24000, -1, 0));
    CHECK(std::fabs(toneDb(ta, 1000.0, 24000, -1, 1) + 18.0) < 0.5);
    CHECK(toneDb(tb, 1000.0, 24000, -1, 0) < -200.0);
}

TEST(reelaura_vu_and_clip) {
    auto e = std::make_unique<ReelAuraEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kOutL, 6.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(1000.0, -18.0, 2.0), {}, 256, e.get());
    rack::Telemetry t;
    e->publish(t);
    const float inA = t.get(kTVuA);
    e->setParam(kVuSource, 1.0);
    e->publish(t);
    const float outA = t.get(kTVuA), outB = t.get(kTVuB);
    e->setParam(kCal, 4.0);
    e->publish(t);
    INFO("-18 dBFS: VU A input %.2f, output %.2f (OUTPUT L +6), B output %.2f; CALIBRATION +4 -> %.2f", inA, outA, outB, t.get(kTVuA));
    CHECK(std::fabs(inA) < 0.1f);
    CHECK(std::fabs(outA - 6.0f) < 0.4f);
    CHECK(std::fabs(outB) < 0.4f);
    CHECK(std::fabs(t.get(kTVuA) - (outA - 4.0f)) < 1e-3f);
    CHECK(t.get(kTClip) < 0.5f);
    e->setParam(kOutL, 18.0);
    run(info(), sine(1000.0, -6.0, 0.5), {}, 256, e.get());
    e->publish(t);
    CHECK(t.get(kTClip) > 0.5f);
    e->action(1);
    e->publish(t);
    CHECK(t.get(kTClip) < 0.5f);
}

TEST(reelaura_delay) {
    const int L = latency();
    const Buf x = impulse(3.0);
    const Settings base = {{kLevelL, 0.0}, {kLevelR, 0.0}, {kTimeL, 100.0}, {kTimeR, 250.0}};
    const Buf slap = run(info(), x, base);
    const int pl = peakAt(slap, 0, 1000 + L + 200, 60000) - 1000 - L, pr = peakAt(slap, 1, 1000 + L + 200, 60000) - 1000 - L;
    INFO("SLAP: echo L at %d samples (4800), R at %d (12000)", pl, pr);
    CHECK(std::abs(pl - 4800) <= 3 && std::abs(pr - 12000) <= 3);
    const double second = peakDb(slap, 1000 + L + 9600 - 200, 1000 + L + 9600 + 200);
    const double first = peakDb(slap, 1000 + L + 4800 - 200, 1000 + L + 4800 + 200);
    INFO("SLAP: first echo %.1f dBFS, no second echo (%.1f dBFS: only the tape's own low tail)", first, second);
    CHECK(second < first - 50.0);
    // FEEDBACK: repeats at 4800, 9600, 14400 ... each about half
    const Buf fb = run(info(), x, {{kLevelL, 0.0}, {kTimeL, 100.0}, {kDlType, kFeedback}});
    const double e1 = std::fabs(fb.ch[0][static_cast<std::size_t>(peakAt(fb, 0, 1000 + L + 4700, 1000 + L + 4900))]);
    const double e2 = std::fabs(fb.ch[0][static_cast<std::size_t>(peakAt(fb, 0, 1000 + L + 9500, 1000 + L + 9700))]);
    INFO("FEEDBACK: echo 1 %.4f, echo 2 %.4f (ratio %.3f)", e1, e2, e2 / e1);
    CHECK(e2 / e1 > 0.4 && e2 / e1 < 0.55);
    // PING PONG: first echo left, second right
    const Buf pp = run(info(), x, {{kLevelL, 0.0}, {kLevelR, 0.0}, {kTimeL, 100.0}, {kLink, 1.0}, {kDlType, kPingPong}});
    const double l1 = rmsDb(pp, 1000 + L + 4700, 1000 + L + 4900), r1 = 0.0;
    Buf ppR = pp;
    ppR.ch[0] = pp.ch[1];
    const double rr1 = rmsDb(ppR, 1000 + L + 4700, 1000 + L + 4900), rr2 = rmsDb(ppR, 1000 + L + 9500, 1000 + L + 9700);
    INFO("PING PONG: echo 1 L %.1f / R %.1f dBFS, echo 2 R %.1f dBFS", l1, rr1, rr2);
    (void)r1;
    CHECK(l1 > rr1 + 20.0);
    CHECK(rr2 > -60.0);
    // SYNC at 120 BPM: 480 ms snaps to 1/4 = 500 ms; LINK copies the left time to the right
    ReelAuraEngine e;
    rack::applyDefaults(info(), e);
    e.setParam(kTimeL, 480.0);
    e.setParam(kSyncL, 1.0);
    e.prepare(48000.0, 256, 2);
    const double sL = e.timeMs(0), sR0 = e.timeMs(1);
    e.setParam(kLink, 1.0);
    float bf[2][32] = {};
    const float* in[2] = {bf[0], bf[1]};
    float* out[2] = {bf[0], bf[1]};
    e.process(in, out, 2, 32, nullptr, 0);
    const double linked = e.timeMs(1);
    e.setParam(kTimeL, 400.0); // 120 BPM: nearest 1/8D = 375 ms; 90 BPM: nearest 1/4T = 444.4 ms
    e.process(in, out, 2, 32, nullptr, 0);
    const double t120 = e.timeMs(0);
    e.setHostTempo(90.0);
    e.process(in, out, 2, 32, nullptr, 0);
    INFO("SYNC 480 ms @120 -> %.1f ms; right before LINK %.0f, after %.1f; 400 ms @120 -> %.1f, @90 -> %.1f (right %.1f)", sL, sR0, linked, t120, e.timeMs(0),
         e.timeMs(1));
    CHECK(std::fabs(sL - 500.0) < 1e-9 && sR0 == 350.0);
    CHECK(std::fabs(linked - 500.0) < 1e-9);
    CHECK(std::fabs(t120 - 375.0) < 1e-9);
    CHECK(std::fabs(e.timeMs(0) - 444.444) < 0.01 && e.timeMs(1) == e.timeMs(0));
    // SEND - RETURN: no dry; levels
    const Buf sr = run(info(), x, {{kLevelL, -6.0}, {kTimeL, 100.0}, {kRouting, kSendReturn}});
    const double dryPart = rmsDb(sr, 1000 + L - 50, 1000 + L + 50), echo = std::fabs(sr.ch[0][static_cast<std::size_t>(1000 + L + 4800)]);
    INFO("SEND - RETURN: dry part %.1f dBFS, echo %.4f (0.25 x -6 dB = %.4f)", dryPart, echo, 0.25 * 0.501);
    CHECK(dryPart < -200.0);
    CHECK(std::fabs(echo - 0.25 * 0.501) < 0.02);
    // filters on the echo
    const Buf lo = run(info(), sine(100.0, -18.0, 1.0), {{kLevelL, 0.0}, {kTimeL, 50.0}, {kRouting, kSendReturn}});
    const Buf hp = run(info(), sine(100.0, -18.0, 1.0), {{kLevelL, 0.0}, {kTimeL, 50.0}, {kRouting, kSendReturn}, {kDlHp, 1000.0}});
    INFO("100 Hz echo: open %.1f dBFS, HP 1 kHz %.1f dBFS", toneDb(lo, 100.0, 24000), toneDb(hp, 100.0, 24000));
    CHECK(toneDb(hp, 100.0, 24000) < toneDb(lo, 100.0, 24000) - 30.0);
}

TEST(reelaura_inverse_link) {
    std::vector<double> v(kNumParams, 0.0);
    v[kInvLink] = 1.0;
    v[kInL] = 6.0;
    v[kOutL] = 0.0;
    const auto m = linkedMoves(v, kInL, 0.0);
    std::vector<double> w(kNumParams, 0.0);
    w[kOutR] = -4.0;
    const auto off = linkedMoves(w, kOutR, 0.0);
    INFO("INVERSE LINK: INPUT L +6 -> %zu move(s), OUTPUT L %.1f; link off -> %zu", m.size(), m.empty() ? 99.0 : m[0].second, off.size());
    CHECK(m.size() == 1 && m[0].first == kOutL && m[0].second == -6.0);
    CHECK(off.empty());
}

TEST(reelaura_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
