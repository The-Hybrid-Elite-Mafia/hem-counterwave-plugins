// HEM MotionField - engine tests: dry defaults / bypass, chorus voices + width, delay times (sync / ms / L-R offset),
// feedback + in-loop filters, ping pong, reverb decay / predelay / damp / types, routing sends, morph (manual, range,
// invert, A / B / reverse / reset param), morph AUTO from the input level, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MotionFieldEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::motionfield;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<MotionFieldEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf impulse(double seconds) {
    Buf b = silence(seconds);
    b.ch[0][100] = b.ch[1][100] = 0.5f;
    return b;
}
// index of the largest |sample| in [from, to) of channel c
int peakAt(const Buf& b, int c, int from, int to) {
    int k = from;
    for (int i = from; i < to; ++i)
        if (std::fabs(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]) > std::fabs(b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)])) k = i;
    return k;
}
double at(const Buf& b, int c, int i) { return b.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]; }
const Settings kOnlyChorus = {{kDlOn, 0.0}, {kRvOn, 0.0}, {kWetDry, 100.0}};
const Settings kOnlyDelay = {{kChOn, 0.0}, {kRvOn, 0.0}, {kWetDry, 100.0}};
const Settings kOnlyReverb = {{kChOn, 0.0}, {kDlOn, 0.0}, {kWetDry, 100.0}};
Settings with(Settings s, const Settings& more) {
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
} // namespace

TEST(motionfield_dry_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf y = run(info(), s, {{kWetDry, 70.0}, {kChIntensity, 60.0}, {kDlFeedback, 60.0}, {kRvDecay, 5.0}, {kOutput, 6.0}, {kBypass, 1.0}});
    INFO("defaults %.1f dB; MASTER BYPASS with everything moved %.1f dB", diffDb(s, o), diffDb(s, y));
    CHECK(diffDb(s, o) < -200.0);
    CHECK(diffDb(s, y) < -200.0);
}

TEST(motionfield_chorus) {
    const Buf x = sine(1000.0, -12.0, 3.0);
    const Buf still = run(info(), x, kOnlyChorus);
    const Buf moving = run(info(), x, with(kOnlyChorus, {{kChIntensity, 100.0}}));
    // a still chorus is a plain 12 ms delay of the tone (both voices land in the middle at WIDTH 0); a moving one smears it
    const double a = toneDb(still, 1000.0, 48000), b = toneDb(moving, 1000.0, 48000);
    INFO("1 kHz tone through the chorus: INTENSITY 0 %.2f dBFS, INTENSITY 100 %.2f dBFS (pitch wobble spreads it)", a, b);
    CHECK(std::fabs(a + 12.0) < 0.2);
    CHECK(b < a - 1.0);
    const Buf n = noise(-12.0, 1.0, 48000.0, 1);
    Buf st = n;
    st.ch.push_back(n.ch[0]);
    const Buf w0 = run(info(), st, with(kOnlyChorus, {{kChIntensity, 50.0}}));
    const Buf w1 = run(info(), st, with(kOnlyChorus, {{kChIntensity, 50.0}, {kChWidth, 100.0}}));
    const Buf t2 = run(info(), st, with(kOnlyChorus, {{kChIntensity, 50.0}, {kChWidth, 100.0}, {kChType, kType2}}));
    Buf d0 = w0, d1 = w1, d2 = t2;
    for (int i = 0; i < 48000; ++i) {
        d0.ch[0][static_cast<std::size_t>(i)] -= w0.ch[1][static_cast<std::size_t>(i)];
        d1.ch[0][static_cast<std::size_t>(i)] -= w1.ch[1][static_cast<std::size_t>(i)];
        d2.ch[0][static_cast<std::size_t>(i)] -= t2.ch[1][static_cast<std::size_t>(i)];
    }
    for (auto* d : {&d0, &d1, &d2}) d->ch.resize(1); // measure L - R only
    INFO("mono noise in: L-R at WIDTH 0 %.1f dBFS, WIDTH 100 %.1f dBFS; TYPE 2 at WIDTH 100 %.1f dBFS", rmsDb(d0, 2400), rmsDb(d1, 2400), rmsDb(d2, 2400));
    CHECK(rmsDb(d0, 2400) < -100.0);
    CHECK(rmsDb(d1, 2400) > -20.0);
    CHECK(rmsDb(d2, 2400) > -24.0 && diffDb(w1, t2) > -20.0);
}

TEST(motionfield_delay_times) {
    const Buf x = impulse(3.0);
    const Buf q = run(info(), x, with(kOnlyDelay, {}));                                  // SYNC 1/4 at 120 BPM = 500 ms
    const Buf e = run(info(), x, with(kOnlyDelay, {{kDlNote, 3}}));                      // 1/8 dotted = 375 ms
    const Buf m = run(info(), x, with(kOnlyDelay, {{kDlSync, 0.0}, {kDlMs, 250.0}}));    // 250 ms
    const Buf o = run(info(), x, with(kOnlyDelay, {{kDlSync, 0.0}, {kDlMs, 200.0}, {kDlLrOffset, 100.0}}));
    const int pq = peakAt(q, 0, 200, 140000), pe = peakAt(e, 0, 200, 140000), pm = peakAt(m, 0, 200, 140000);
    const int oL = peakAt(o, 0, 200, 140000), oR = peakAt(o, 1, 200, 140000);
    INFO("echo at: 1/4 %d (24000), 1/8D %d (18000), 250 ms %d (12000), L/R OFFSET +100: L %d (9600) R %d (14400)", pq - 100, pe - 100, pm - 100, oL - 100, oR - 100);
    CHECK(std::abs(pq - 100 - 24000) <= 1);
    CHECK(std::abs(pe - 100 - 18000) <= 1);
    CHECK(std::abs(pm - 100 - 12000) <= 1);
    CHECK(std::abs(oL - 100 - 9600) <= 1 && std::abs(oR - 100 - 14400) <= 1);
    auto eng = std::make_unique<MotionFieldEngine>();
    rack::applyDefaults(info(), *eng);
    eng->setHostTempo(90.0);
    eng->prepare(48000.0, 256, 2);
    const Buf t90 = run(info(), x, kOnlyDelay, 256, eng.get());
    INFO("host tempo 90 BPM, 1/4: echo at %d (32000)", peakAt(t90, 0, 200, 140000) - 100);
    CHECK(std::abs(peakAt(t90, 0, 200, 140000) - 100 - 32000) <= 1);
}

TEST(motionfield_feedback_filters_pingpong) {
    const Buf x = impulse(2.0);
    const Settings base = with(kOnlyDelay, {{kDlSync, 0.0}, {kDlMs, 200.0}, {kDlFeedback, 60.0}});
    const Buf f = run(info(), x, base);
    const double e1 = at(f, 0, 100 + 9600), e2 = at(f, 0, 100 + 19200), e3 = at(f, 0, 100 + 28800);
    INFO("FEEDBACK 60: echoes %.4f, %.4f, %.4f (ratio %.3f, expected 0.57)", e1, e2, e3, e2 / e1);
    CHECK(std::fabs(e1 - 0.5) < 1e-3);
    CHECK(std::fabs(e2 / e1 - 0.57) < 0.01 && std::fabs(e3 / e2 - 0.57) < 0.01);
    // in-loop HP: a 60 Hz tone's repeats thin out more with every pass
    const Buf lo = sine(60.0, -12.0, 0.1);
    Buf lx = silence(2.0);
    for (int i = 0; i < lo.frames(); ++i) lx.ch[0][static_cast<std::size_t>(i)] = lx.ch[1][static_cast<std::size_t>(i)] = lo.ch[0][static_cast<std::size_t>(i)];
    const Buf open = run(info(), lx, base), hp = run(info(), lx, with(base, {{kDlHp, 600.0}}));
    const double r1 = rmsDb(hp, 9600 + 1000, 9600 + 4000) - rmsDb(open, 9600 + 1000, 9600 + 4000);
    const double r2 = rmsDb(hp, 19200 + 1000, 19200 + 4000) - rmsDb(open, 19200 + 1000, 19200 + 4000);
    INFO("HP 600 on a 60 Hz burst: 1st repeat %+.1f dB, 2nd %+.1f dB", r1, r2);
    CHECK(r1 < -15.0);
    CHECK(r2 < r1 - 10.0);
    // ping pong: first echo left only, second right only
    const Buf pp = run(info(), x, with(base, {{kDlPing, 1.0}}));
    INFO("PING PONG: echo 1 L %.3f R %.3f; echo 2 L %.3f R %.3f", at(pp, 0, 9700), at(pp, 1, 9700), at(pp, 0, 19300), at(pp, 1, 19300));
    CHECK(std::fabs(at(pp, 0, 9700)) > 0.2 && std::fabs(at(pp, 1, 9700)) < 1e-6);
    CHECK(std::fabs(at(pp, 1, 19300)) > 0.1 && std::fabs(at(pp, 0, 19300)) < 1e-6);
}

TEST(motionfield_reverb) {
    const Buf x = impulse(6.0);
    auto rt = [&](const Settings& s) {
        const Buf y = run(info(), x, with(kOnlyReverb, s));
        // energy decay: level 0.3-0.5 s vs 1.3-1.5 s -> dB per second -> RT60
        const double a = rmsDb(y, 14400, 24000), b = rmsDb(y, 62400, 72000);
        return 60.0 / (a - b);
    };
    const double p2 = rt({{kRvDecay, 2.0}}), h4 = rt({{kRvDecay, 4.0}, {kRvType, kHuge}});
    INFO("RT60 measured: PLATE 2 s -> %.2f s, HUGE 4 s -> %.2f s", p2, h4);
    CHECK(std::fabs(p2 - 2.0) < 0.4);
    CHECK(std::fabs(h4 - 4.0) < 0.8);
    const Buf a = run(info(), x, with(kOnlyReverb, {})), pd = run(info(), x, with(kOnlyReverb, {{kRvPredelay, 300.0}}));
    INFO("PREDELAY 300: first 280 ms %.1f dBFS (none: %.1f)", rmsDb(pd, 0, 13440), rmsDb(a, 0, 13440));
    CHECK(rmsDb(pd, 0, 13440) < -200.0);
    CHECK(rmsDb(a, 0, 13440) > -60.0);
    const Buf d0 = run(info(), x, with(kOnlyReverb, {{kRvDecay, 3.0}})), d1 = run(info(), x, with(kOnlyReverb, {{kRvDecay, 3.0}, {kRvDamp, 100.0}}));
    const double hf0 = toneDb(d0, 8000.0, 48000, 96000), hf1 = toneDb(d1, 8000.0, 48000, 96000);
    INFO("8 kHz in the tail (1-2 s): DAMP 0 %.1f dB, DAMP 100 %.1f dB", hf0, hf1);
    CHECK(hf1 < hf0 - 20.0);
    const Buf m0 = run(info(), x, with(kOnlyReverb, {{kRvWidth, 0.0}}));
    Buf side = m0;
    for (int i = 0; i < side.frames(); ++i) side.ch[0][static_cast<std::size_t>(i)] -= m0.ch[1][static_cast<std::size_t>(i)];
    side.ch.resize(1);
    INFO("WIDTH 0: L-R %.1f dBFS", rmsDb(side, 0, -1));
    CHECK(rmsDb(side, 0, -1) < -200.0);
}

TEST(motionfield_routing_sends) {
    const Buf x = impulse(2.0);
    // the delay hears ONLY the chorus (delay input fader at the bottom, -24 dB)
    const Settings s = {{kRvOn, 0.0}, {kWetDry, 100.0}, {kDlSync, 0.0}, {kDlMs, 300.0}, {kDlIn, -24.0}};
    const Buf no = run(info(), x, s), yes = run(info(), x, with(s, {{kChToDelay, 100.0}}));
    const double a = rmsDb(no, 14400 + 100, 14400 + 1600), b = rmsDb(yes, 14400 + 100, 14400 + 1600);
    INFO("echo at 300 ms: CHORUS TO DELAY 0 %.1f dBFS, 100 %.1f dBFS", a, b);
    CHECK(b > a + 15.0);
    const Settings r = {{kChOn, 0.0}, {kWetDry, 100.0}, {kDlSync, 0.0}, {kDlMs, 300.0}, {kRvIn, -24.0}, {kRvDecay, 1.0}};
    const Buf rn = run(info(), x, r), ry = run(info(), x, with(r, {{kDlToReverb, 100.0}}));
    const double c = rmsDb(rn, 24000, 48000), d = rmsDb(ry, 24000, 48000);
    INFO("reverb tail after the echo: DELAY TO REVERB 0 %.1f dBFS, 100 %.1f dBFS", c, d);
    CHECK(d > c + 10.0);
}

TEST(motionfield_morph_manual) {
    // ASSIGN Wet / Dry: slider 0 = dry, 100 = all wet; RANGE 0-50 caps it at half; INVERT runs it backwards
    const Buf s = song();
    const Settings base = {{kAssign, 17}, {kRvDecay, 1.0}};
    const Buf m0 = run(info(), s, with(base, {{kMorph, 0.0}}));
    const Buf m1 = run(info(), s, with(base, {{kMorph, 100.0}}));
    const Buf inv = run(info(), s, with(base, {{kMorph, 100.0}, {kDirection, 1}}));
    INFO("ASSIGN WET/DRY: slider 0 %.1f dB from dry, 100 %.1f dB, 100 INVERT %.1f dB", diffDb(s, m0), diffDb(s, m1), diffDb(s, inv));
    CHECK(diffDb(s, m0) < -200.0);
    CHECK(diffDb(s, m1) > -20.0);
    CHECK(diffDb(s, inv) < -200.0);
    MotionFieldEngine e;
    rack::applyDefaults(info(), e);
    e.setParam(kAssign, 17);
    e.setParam(kRangeMin, 20.0);
    e.setParam(kRangeMax, 60.0);
    e.setParam(kMorph, 50.0);
    e.prepare(48000.0, 256, 2);
    INFO("RANGE 20-60, slider 50: Wet/Dry is %.1f (40 expected), its own knob %.1f", e.effective(kWetDry), e.effective(kOutput));
    CHECK(std::fabs(e.effective(kWetDry) - 40.0) < 1e-9);
    e.setParam(kAssign, 7); // Delay HP is a log control: 50 % of its travel = 200 Hz
    e.setParam(kRangeMin, 0.0);
    e.setParam(kRangeMax, 100.0);
    float bf[2][64] = {};
    const float* in[2] = {bf[0], bf[1]};
    float* out[2] = {bf[0], bf[1]};
    e.process(in, out, 2, 64, nullptr, 0);
    INFO("ASSIGN Delay HP at 50 %%: %.1f Hz", e.effective(kDlHp));
    CHECK(std::fabs(e.effective(kDlHp) - 200.0) < 0.01);
    // A / B / GLOBAL REVERSE / RESET PARAM write the controls back to the host
    auto drain = [&](std::vector<std::pair<int, double>>& got) {
        int k;
        double v;
        while (e.outputParam(k, v)) got.emplace_back(k, v);
    };
    std::vector<std::pair<int, double>> got;
    e.setParam(kMorph, 30.0);
    e.action(3);
    drain(got);
    e.action(5);
    drain(got);
    e.setParam(kRangeMin, 20.0);
    e.setParam(kDirection, 1.0);
    e.action(6);
    drain(got);
    e.action(4);
    drain(got);
    INFO("writes: %zu (REVERSE -> %.0f, END B -> %.0f, RESET -> %.0f/%.0f/%.0f, START A -> %.0f)", got.size(), got.size() > 0 ? got[0].second : -1.0,
         got.size() > 1 ? got[1].second : -1.0, got.size() > 4 ? got[2].second : -1.0, got.size() > 4 ? got[3].second : -1.0,
         got.size() > 4 ? got[4].second : -1.0, got.size() > 5 ? got[5].second : -1.0);
    CHECK(got.size() == 6);
    if (got.size() == 6) {
        CHECK(got[0].first == kMorph && std::fabs(got[0].second - 70.0) < 1e-9);
        CHECK(got[1].first == kMorph && got[1].second == 100.0);
        CHECK(got[2].first == kRangeMin && got[2].second == 0.0 && got[3].first == kRangeMax && got[3].second == 100.0);
        CHECK(got[4].first == kDirection && got[4].second == 0.0);
        CHECK(got[5].first == kMorph && got[5].second == 0.0);
    }
}

TEST(motionfield_morph_auto) {
    // AUTO + ASSIGN Wet / Dry: a loud passage pushes the morph up, silence lets it fall back
    auto e = std::make_unique<MotionFieldEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kMorphAuto, 1.0);
    e->setParam(kAssign, 17);
    e->setParam(kSens, 50.0); // +20 dB: a -20 dBFS envelope = full morph
    e->setParam(kMAttack, 10.0);
    e->setParam(kMRelease, 100.0);
    e->prepare(48000.0, 256, 2);
    run(info(), sine(500.0, -26.0, 0.5), {}, 256, e.get());
    const double loud = e->morphPos();
    run(info(), silence(1.0), {}, 256, e.get());
    const double quiet = e->morphPos();
    run(info(), sine(500.0, -6.0, 0.5), {}, 256, e.get());
    const double full = e->morphPos();
    INFO("AUTO: -26 dBFS tone -> morph %.3f (0.50 expected), after 1 s of silence %.4f, -6 dBFS -> %.3f", loud, quiet, full);
    CHECK(std::fabs(loud - 0.5) < 0.03);
    CHECK(quiet < 0.01);
    CHECK(full > 0.999);
    // slower ATTACK = slower rise
    auto f = std::make_unique<MotionFieldEngine>();
    rack::applyDefaults(info(), *f);
    f->setParam(kMorphAuto, 1.0);
    f->setParam(kMAttack, 1000.0);
    f->prepare(48000.0, 256, 2);
    run(info(), sine(500.0, -26.0, 0.5), {}, 256, f.get());
    INFO("ATTACK 1000 ms: after 0.5 s only %.3f", f->morphPos());
    CHECK(f->morphPos() < 0.3);
}

TEST(motionfield_presets) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset %s: peak %.2f dBFS (song %.2f)", p.name.c_str(), peakDb(y), peakDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
