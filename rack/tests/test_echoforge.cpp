// HEM EchoForge - engine tests: neutral defaults / bypass, exact echo times (MS, HOST tempo, BPM box, dotted / triplet),
// FEEDBACK repeats and the >100 % self-oscillation held by the loop limiter, FILTER (HP / LP / OFF), CHARACTER and LOFI,
// PING PONG + DIRECTION, POLARITY, MODULATION, DUAL LINK / FILTER LINK / ms-knob sync switch, MIDI LEARN, presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EchoForgeEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::echoforge;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<EchoForgeEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
Buf impulse(double seconds, int at = 0, bool leftOnly = false) {
    Buf b = silence(seconds);
    b.ch[0][static_cast<std::size_t>(at)] = 0.5f;
    if (!leftOnly) b.ch[1][static_cast<std::size_t>(at)] = 0.5f;
    return b;
}
// sample index and value of the biggest |sample| in [from, to)
std::pair<int, float> peakAt(const std::vector<float>& x, int from, int to) {
    int bi = from;
    for (int i = from; i < to; ++i)
        if (std::fabs(x[static_cast<std::size_t>(i)]) > std::fabs(x[static_cast<std::size_t>(bi)])) bi = i;
    return {bi, x[static_cast<std::size_t>(bi)]};
}
const Settings kWet = {{kMix, 100.0}, {kSyncMode, kSyncMs}, {kLeftMs, 100.0}, {kRightMs, 150.0}};
Settings with(Settings s, const Settings& more) {
    s.insert(s.end(), more.begin(), more.end());
    return s;
}
std::unique_ptr<EchoForgeEngine> prepared(const Settings& s) {
    auto e = std::make_unique<EchoForgeEngine>();
    rack::applyDefaults(info(), *e);
    for (const auto& [i, v] : s) e->setParam(i, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
std::vector<std::pair<int, double>> drain(EchoForgeEngine& e) {
    std::vector<std::pair<int, double>> v;
    int i = 0;
    double p = 0.0;
    while (e.outputParam(i, p)) v.push_back({i, p});
    return v;
}
} // namespace

TEST(echoforge_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    const Buf b = run(info(), s, {{kMix, 80.0}, {kFeedback, 120.0}, {kCharacter, kChar4}, {kLofi, 1.0}, {kOutput, 6.0}, {kBypass, 1.0}});
    INFO("defaults (WET / DRY 0): difference %.1f dB; MASTER BYPASS with everything up %.1f dB", diffDb(s, o, 0), diffDb(s, b, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, b, 0) < -200.0);
}

TEST(echoforge_times) {
    const Buf o = run(info(), impulse(0.5), kWet);
    const auto l = peakAt(o.ch[0], 10, 24000), r = peakAt(o.ch[1], 10, 24000);
    INFO("MS 100 / 150: left echo at %d (%.3f), right at %d (%.3f)", l.first, l.second, r.first, r.second);
    CHECK(l.first == 4800 && std::fabs(l.second - 0.5f) < 0.01f);
    CHECK(r.first == 7200 && std::fabs(r.second - 0.5f) < 0.01f);
    // HOST tempo 100 BPM, 1/4 = 600 ms; BPM box 150, 1/8 = 200 ms; dotted 1/8 at 120 = 375 ms; 1/4T at 120 = 333.3 ms
    auto e = prepared({{kMix, 100.0}, {kSyncMode, kSyncHost}, {kLeftNote, 10}, {kRightNote, 8}});
    e->setHostTempo(100.0);
    INFO("HOST 100 BPM: 1/4 = %.1f ms, 1/8D = %.1f ms", e->timeMs(0), e->timeMs(1));
    CHECK(std::fabs(e->timeMs(0) - 600.0) < 1e-9);
    CHECK(std::fabs(e->timeMs(1) - 450.0) < 1e-9);
    auto f = prepared({{kSyncMode, kSyncBpm}, {kBpm, 150.0}, {kLeftNote, 7}, {kRightNote, 9}});
    INFO("BPM box 150: 1/8 = %.2f ms, 1/4T = %.2f ms", f->timeMs(0), f->timeMs(1));
    CHECK(std::fabs(f->timeMs(0) - 200.0) < 1e-9);
    CHECK(std::fabs(f->timeMs(1) - 266.6667) < 1e-3);
    const Buf h = run(info(), impulse(0.5), {{kMix, 100.0}, {kSyncMode, kSyncBpm}, {kBpm, 150.0}, {kLeftNote, 7}, {kRightNote, 7}}, 256);
    INFO("BPM 150 1/8 echo at sample %d (9600 expected)", peakAt(h.ch[0], 10, 24000).first);
    CHECK(peakAt(h.ch[0], 10, 24000).first == 9600);
}

TEST(echoforge_feedback) {
    const Buf o = run(info(), impulse(0.5), with(kWet, {{kFeedback, 50.0}}));
    const auto e1 = peakAt(o.ch[0], 10, 7000), e2 = peakAt(o.ch[0], 7000, 12000);
    INFO("FEEDBACK 50 %%: echo 1 %.3f at %d, echo 2 %.3f at %d", e1.second, e1.first, e2.second, e2.first);
    CHECK(e2.first == 9600);
    CHECK(std::fabs(e2.second / e1.second - 0.5f) < 0.01f);
    // 150 %: grows, but the loop limiter holds it under full scale
    Buf burst = sine(1000.0, -20.0, 4.0);
    for (std::size_t i = 4800; i < burst.ch[0].size(); ++i) burst.ch[0][i] = burst.ch[1][i] = 0.0f;
    const Buf g = run(info(), burst, with(kWet, {{kFeedback, 150.0}}));
    INFO("FEEDBACK 150 %%: 0.1-0.2 s %.1f dB, 3.5-4 s %.1f dB, peak %.2f dBFS", rmsDb(g, 4800, 9600), rmsDb(g, 168000, 192000), peakDb(g));
    CHECK(rmsDb(g, 168000, 192000) > rmsDb(g, 4800, 9600) + 6.0);
    CHECK(peakDb(g) < 0.5);
    CHECK(allFinite(g));
}

TEST(echoforge_filter_character_lofi) {
    const Buf n = noise(-20.0, 1.0);
    const auto echoHf = [&](const Settings& s) {
        const Buf o = run(info(), n, with(kWet, s));
        return std::pair<double, double>(toneDb(o, 300.0, 24000), rmsDb(o, 24000, 48000));
    };
    const Buf lp = run(info(), n, with(kWet, {{kLowPass, 1000.0}})), open = run(info(), n, kWet);
    const Buf off = run(info(), n, with(kWet, {{kLowPass, 1000.0}, {kFilterOff, 1.0}}));
    const Buf hp = run(info(), n, with(kWet, {{kHighPass, 15000.0}}));
    INFO("echo RMS: open %.1f, LOW PASS 1 kHz %.1f, + OFF %.1f, HIGH PASS 15 kHz %.1f dB", rmsDb(open, 24000, 48000), rmsDb(lp, 24000, 48000),
         rmsDb(off, 24000, 48000), rmsDb(hp, 24000, 48000));
    CHECK(rmsDb(lp, 24000, 48000) < rmsDb(open, 24000, 48000) - 8.0);
    CHECK(std::fabs(rmsDb(off, 24000, 48000) - rmsDb(open, 24000, 48000)) < 0.01);
    CHECK(rmsDb(hp, 24000, 48000) < rmsDb(open, 24000, 48000) - 3.0);
    (void)echoHf;
    // CHARACTER: each one changes the echo; 3 (12-bit) only adds quantisation noise
    const Buf t = sine(1000.0, -6.0, 1.0);
    const Buf clean = run(info(), t, kWet);
    for (int c = kChar1; c <= kChar4; ++c) {
        const Buf o = run(info(), t, with(kWet, {{kCharacter, static_cast<double>(c)}}));
        INFO("CHARACTER %d: difference to clean %.1f dB, 3 kHz harmonic %.1f dB", c, diffDb(clean, o, 0), toneDb(o, 3000.0, 24000));
        CHECK(diffDb(clean, o, 0) > -60.0);
    }
    const Buf lo = run(info(), t, with(kWet, {{kLofi, 1.0}}));
    INFO("LOFI: difference to clean %.1f dB (aliases at 11 kHz - 1 kHz: %.1f dB)", diffDb(clean, lo, 0), toneDb(lo, 10025.0, 24000));
    CHECK(diffDb(clean, lo, 0) > -30.0);
}

TEST(echoforge_stereo) {
    // PING PONG L -> R: a left-only click echoes left at 100 ms, then right at 100 + 150 ms, then left again
    const Buf x = impulse(0.6, 0, true);
    const Buf p = run(info(), x, with(kWet, {{kPingPong, 1.0}, {kFeedback, 100.0}}));
    const auto l1 = peakAt(p.ch[0], 10, 7000), r1 = peakAt(p.ch[1], 10, 14000), l2 = peakAt(p.ch[0], 7000, 20000);
    INFO("PING PONG L->R: left %d, right %d, left again %d", l1.first, r1.first, l2.first);
    CHECK(l1.first == 4800);
    CHECK(r1.first == 12000);
    CHECK(l2.first == 16800); // 100 + 150 + 100 ms
    const Buf q = run(info(), x, with(kWet, {{kPingPong, 1.0}, {kFeedback, 100.0}, {kDirection, kRtoL}}));
    INFO("PING PONG R->L: right %d, left %d", peakAt(q.ch[1], 10, 9000).first, peakAt(q.ch[0], 10, 14000).first);
    CHECK(peakAt(q.ch[1], 10, 9000).first == 7200);
    CHECK(peakAt(q.ch[0], 10, 14000).first == 12000);
    // POLARITY L flips only the left echo
    const Buf pol = run(info(), impulse(0.5), with(kWet, {{kPolL, 1.0}}));
    INFO("POLARITY L: left echo %.3f, right %.3f", peakAt(pol.ch[0], 10, 24000).second, peakAt(pol.ch[1], 10, 24000).second);
    CHECK(peakAt(pol.ch[0], 10, 24000).second < -0.45f);
    CHECK(peakAt(pol.ch[1], 10, 24000).second > 0.45f);
    // MODULATION moves the echo in time: a steady tone's echo now wobbles in pitch (changes the output)
    const Buf t = sine(1000.0, -12.0, 1.0);
    const Buf m0 = run(info(), t, kWet), m1 = run(info(), t, with(kWet, {{kModDepth, 100.0}, {kModRate, 2.0}}));
    const Buf fm = run(info(), t, with(kWet, {{kModDepth, 100.0}, {kModRate, 300.0}}));
    INFO("MODULATION 100 %% at 2 Hz: difference %.1f dB; at 300 Hz FM sidebands 1300 Hz %.1f dB", diffDb(m0, m1, 0), toneDb(fm, 1300.0, 24000));
    CHECK(diffDb(m0, m1, 0) > -20.0);
    CHECK(toneDb(fm, 1300.0, 24000) > -50.0);
}

TEST(echoforge_links) {
    const auto base = [] {
        std::vector<double> v;
        for (const auto& p : params()) v.push_back(p.def);
        return v;
    };
    auto v = base();
    v[kDualLink] = 1.0;
    v[kSyncMode] = kSyncMs;
    v[kRightMs] = 300.0;
    v[kLeftMs] = 400.0; // the user turned LEFT from 200 to 400
    auto m = linkedMoves(v, kLeftMs, 200.0);
    INFO("DUAL LINK: left 200 -> 400 moves right 300 -> %.1f ms (%zu moves)", m.empty() ? 0.0 : m[0].second, m.size());
    CHECK(m.size() == 1 && m[0].first == kRightMs && std::fabs(m[0].second - 600.0) < 1e-9);
    v[kLeftNote] = 9.0; // 7 -> 9: right 10 -> 12
    m = linkedMoves(v, kLeftNote, 7.0);
    CHECK(m.size() == 1 && m[0].first == kRightNote && std::lround(m[0].second) == 12);
    auto f = base();
    f[kFilterLink] = 1.0;
    f[kHighPass] = 200.0;
    f[kLowPass] = 4000.0;
    m = linkedMoves(f, kHighPass, 100.0);
    INFO("FILTER LINK: high pass 100 -> 200 moves low pass to %.0f Hz", m.empty() ? 0.0 : m[0].second);
    CHECK(m.size() == 1 && m[0].first == kLowPass && std::fabs(m[0].second - 8000.0) < 1e-6);
    // a ms knob turned while synced switches SYNC MODE to MS; links off = nothing else moves
    auto g = base();
    g[kLeftMs] = 123.0;
    m = linkedMoves(g, kLeftMs, 250.0);
    CHECK(m.size() == 1 && m[0].first == kSyncMode && std::lround(m[0].second) == kSyncMs);
    CHECK(linkedMoves(g, kMix, 0.0).empty());
}

TEST(echoforge_midi_learn) {
    auto e = prepared({{kSyncMode, kSyncMs}, {kLeftMs, 100.0}});
    e->midiCC(20, 1.0); // nothing learned: ignored
    CHECK(drain(*e).empty());
    e->setParam(kLearn, 1.0);
    e->midiCC(20, 0.3); // no control touched yet: still waiting
    CHECK(drain(*e).empty());
    e->setParam(kMix, 40.0); // the user moves WET / DRY
    e->midiCC(20, 0.3);
    const auto out = drain(*e);
    INFO("learned: %zu host updates, slot 1 CC %.0f -> parameter %.0f, LEARN %.0f", out.size(), e->param(mapCc(0)), e->param(mapTarget(0)),
         e->param(kLearn));
    CHECK(std::lround(e->param(mapCc(0))) == 21 && std::lround(e->param(mapTarget(0))) == kMix && e->param(kLearn) < 0.5);
    CHECK(out.size() == 3);
    e->midiCC(20, 1.0);
    const auto mv = drain(*e);
    INFO("CC 20 to the top: WET / DRY %.1f %%", e->param(kMix));
    CHECK(std::fabs(e->param(kMix) - 100.0) < 1e-9);
    CHECK(mv.size() == 1 && mv[0].first == kMix);
    // and it really changes the sound: the learned control is live in the engine
    const Buf t = run(info(), impulse(0.6, 14400), {}, 256, e.get());
    INFO("click at 0.3 s through the learned 100 %% WET: dry %.5f, echo %.3f", t.ch[0][14400], t.ch[0][19200]);
    CHECK(std::fabs(t.ch[0][19200] - 0.5f) < 0.01f);
    CHECK(std::fabs(t.ch[0][14400]) < 1e-4f); // fully wet: (almost) no dry click
}

TEST(echoforge_presets_on_a_song) {
    const Buf s = song();
    for (std::size_t p = 0; p < info().presets.size(); ++p) {
        Settings st(info().presets[p].values.begin(), info().presets[p].values.end());
        const Buf o = run(info(), s, st);
        INFO("preset %-22s peak %+.1f dBFS", info().presets[p].name.c_str(), peakDb(o));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 3.0);
    }
}
