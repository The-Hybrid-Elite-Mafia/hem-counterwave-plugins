// HEM StemCouncil - engine tests: exact bypass and untouched defaults, INPUT (trim, pad, polarity, hum, HPF / LPF,
// colour), EQ bands + SOLO, DYNAMICS (compressor types, ratio, mix, gate / expand / duck, external key, listen,
// stereo modes), INSERT processors, OUTPUT (width, protect lows, reverse, pan, L / R, fader, mute, monitor), stage
// chips, linked instances (solo, remote moves, groups, lock, clear, rename, track order), OUTPUT LINK, presets.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "StemCouncilEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::stemcouncil;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<StemCouncilEngine>(); };
        p.sidechain = true;
        return p;
    }();
    return i;
}
std::unique_ptr<StemCouncilEngine> make(const Settings& s) {
    auto e = std::make_unique<StemCouncilEngine>();
    rack::applyDefaults(info(), *e);
    for (auto [p, v] : s) e->setParam(p, v);
    e->prepare(48000.0, 256, 2);
    return e;
}
Buf proc(StemCouncilEngine& e, const Buf& x, const Buf* side = nullptr) {
    Buf y = x;
    const int n = x.frames();
    for (int i = 0; i < n; i += 256) {
        const int f = std::min(256, n - i);
        const float* in[2] = {x.ch[0].data() + i, x.ch[1].data() + i};
        float* out[2] = {y.ch[0].data() + i, y.ch[1].data() + i};
        const float* sc[2] = {side ? side->ch[0].data() + i : nullptr, side ? side->ch[1].data() + i : nullptr};
        e.process(in, out, 2, f, side ? sc : nullptr, side ? 2 : 0);
    }
    return y;
}
std::vector<std::pair<int, double>> drain(StemCouncilEngine& e, bool echo = true) {
    std::vector<std::pair<int, double>> w;
    int i;
    double v;
    while (e.outputParam(i, v)) w.emplace_back(i, v);
    if (echo)
        for (auto [p, x] : w) e.setParam(p, x);
    return w;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, const Settings& s, double db = -18.0, int ch = 0) {
    const Buf x = sine(f, db, 1.0);
    return toneDb(run(info(), x, s), f, 24000, -1, ch) - toneDb(x, f, 24000, -1, ch);
}
double thd(const Buf& y, double f) {
    const double h1 = toneDb(y, f, 24000), h2 = toneDb(y, 2 * f, 24000), h3 = toneDb(y, 3 * f, 24000);
    return 10.0 * std::log10(std::pow(10.0, (h2 - h1) / 10.0) + std::pow(10.0, (h3 - h1) / 10.0));
}
Buf one(const Buf& b, int c) {
    Buf r;
    r.ch.push_back(b.ch[static_cast<std::size_t>(c)]);
    return r;
}
} // namespace

TEST(stemcouncil_bypass_and_untouched_defaults) {
    const Buf s = song();
    const Buf d = run(info(), s, {});
    const Buf b = run(info(), s, {{kTrim, 12.0}, {kCompThr, -30.0}, {kIns, kInsClip}, {kInsAmount, 100.0}, {kBypass, 1.0}});
    INFO("defaults vs input %.1f dB, MASTER BYPASS vs input %.1f dB", diffDb(s, d), diffDb(s, b));
    CHECK(diffDb(s, d) < -200.0);
    CHECK(diffDb(s, b) < -200.0);
}

TEST(stemcouncil_input) {
    const double tr = gainAt(1000.0, {{kTrim, 6.0}}), pad = gainAt(1000.0, {{kTrim, 6.0}, {kPad, 1.0}});
    const double hum50 = gainAt(50.0, {{kNoise, 1.0}}), hum100 = gainAt(100.0, {{kNoise, 1.0}}), hum60 = gainAt(60.0, {{kNoise, 1.0}, {kHumHz, 1}});
    const double hum1k = gainAt(1000.0, {{kNoise, 1.0}});
    const double hp = gainAt(40.0, {{kHpf, 80.0}}), lp = gainAt(16000.0, {{kLpf, 8000.0}});
    const Buf x = sine(1000.0, -18.0, 0.3);
    const Buf y = run(info(), x, {{kPolarity, 1.0}});
    double inv = 0.0;
    for (std::size_t i = 0; i < x.ch[0].size(); ++i) inv = std::max(inv, std::fabs(static_cast<double>(x.ch[0][i]) + y.ch[0][i]));
    const Buf t = sine(200.0, -6.0, 1.0);
    const double line = thd(run(info(), t, {}), 200.0), mic = thd(run(info(), t, {{kInType, kMic}}), 200.0), an = thd(run(info(), t, {{kInType, kAnalog}}), 200.0);
    INFO("TRIM +6 %+.2f, + PAD %+.2f; hum filter 50 Hz %+.1f, 100 Hz %+.1f, 1 kHz %+.2f; 60 Hz mode %+.1f; HPF 80 at 40 Hz %+.1f; LPF 8k at 16k %+.1f",
         tr, pad, hum50, hum100, hum1k, hum60, hp, lp);
    INFO("POLARITY |x + y| %.1e; THD of -6 dBFS 200 Hz: LINE %.1f, MIC %.1f, ANALOG %.1f dB", inv, line, mic, an);
    CHECK(std::fabs(tr - 6.0) < 0.05 && std::fabs(pad + 14.0) < 0.05);
    CHECK(hum50 < -20.0 && hum100 < -20.0 && hum60 < -20.0 && std::fabs(hum1k) < 0.2);
    CHECK(std::fabs(hp + 12.3) < 1.0 && lp < -12.0);
    CHECK(inv < 1e-7);
    CHECK(line < -100.0 && mic > -60.0 && an > mic + 6.0);
}

TEST(stemcouncil_eq_and_solo) {
    const double lf = gainAt(40.0, {{kLfGain, 6.0}}), lfb = gainAt(80.0, {{kLfGain, 6.0}, {kLfType, kBellType}}), lfb20 = gainAt(20.0, {{kLfGain, 6.0}, {kLfType, kBellType}});
    const double lmf = gainAt(400.0, {{kLmfGain, -6.0}}), hmf = gainAt(3000.0, {{kHmfGain, 6.0}}), hf = gainAt(18000.0, {{kHfGain, 6.0}});
    const double q1 = gainAt(600.0, {{kLmfGain, 6.0}, {kLmfQ, 0.5}}), q2 = gainAt(600.0, {{kLmfGain, 6.0}, {kLmfQ, 5.0}});
    const double solo = gainAt(3000.0, {{kHmfGain, 6.0}, {kEqSolo, 1.0}}), solo200 = gainAt(200.0, {{kHmfGain, 6.0}, {kEqSolo, 1.0}});
    const double off = gainAt(3000.0, {{kHmfGain, 6.0}, {kEqOn, 0.0}});
    INFO("LF shelf +6 at 40 Hz %+.2f; LF bell at 80 / 20 Hz %+.2f / %+.2f; LMF -6 %+.2f; HMF +6 %+.2f; HF shelf at 18k %+.2f", lf, lfb, lfb20, lmf, hmf, hf);
    INFO("LMF +6 at 600 Hz: Q 0.5 %+.2f, Q 5 %+.2f; EQ SOLO: 3 kHz %+.2f, 200 Hz %+.2f (only the change plays); EQ chip off %+.2f", q1, q2, solo, solo200,
         off);
    CHECK(std::fabs(lf - 6.0) < 0.6 && std::fabs(lfb - 6.0) < 0.2 && lfb20 < 3.0);
    CHECK(std::fabs(lmf + 6.0) < 0.2 && std::fabs(hmf - 6.0) < 0.2 && std::fabs(hf - 6.0) < 1.0);
    CHECK(q1 > q2 + 2.0);
    CHECK(std::fabs(solo) < 0.3 && solo200 < -20.0); // a +6 dB bell adds one more x at its centre
    CHECK(std::fabs(off) < 1e-6);
}

TEST(stemcouncil_dynamics) {
    // compressor: a -6 dBFS tone, threshold -20, ratio 4 -> about 14 x 3/4 = 10.5 dB down (knee aside)
    const Buf x = sine(1000.0, -6.0, 1.5);
    auto lvl = [&](const Settings& s) { return toneDb(run(info(), x, s), 1000.0, 48000) + 6.0; };
    const double c4 = lvl({{kCompThr, -20.0}}), c2 = lvl({{kCompThr, -20.0}, {kCompRatio, 2.0}}), mix = lvl({{kCompThr, -20.0}, {kCompMix, 50.0}});
    const double vca10 = lvl({{kCompThr, -10.0}}), con = lvl({{kCompThr, -10.0}, {kCompType, kConsole}});
    INFO("-6 dBFS tone, THRESHOLD -20: ratio 4 %+.2f dB, ratio 2 %+.2f, MIX 50 %+.2f; THRESHOLD -10: COMPRESSOR %+.2f, CONSOLE %+.2f (gentle near the threshold)", c4, c2, mix, vca10, con);
    CHECK(std::fabs(c4 + 10.5) < 1.5);
    CHECK(c2 > c4 + 3.0);
    CHECK(mix > c4 + 3.0 && mix < -1.0);
    CHECK(con > vca10 + 0.5);
    // FAST ATTACK catches the start of a burst
    Buf b = sine(1000.0, -30.0, 1.0);
    for (auto& ch : b.ch)
        for (int i = 24000; i < 26400; ++i) ch[static_cast<std::size_t>(i)] *= 31.6f;
    auto att = [&](bool f, int type) {
        const Buf y = run(info(), b, {{kCompThr, -20.0}, {kFastAttack, f ? 1.0 : 0.0}, {kCompType, type}});
        return peakDb(y, 24000, 24000 + 96);
    };
    INFO("burst start peak (first 2 ms): COMPRESSOR %.2f dBFS, FAST type %.2f, FAST ATTACK %.2f dBFS", att(false, kCompressor), att(false, kFast),
         att(true, kCompressor));
    CHECK(att(true, kCompressor) < att(false, kCompressor) - 2.0);
    CHECK(att(false, kFast) < att(false, kCompressor) - 1.0);
    // gate: a tone that drops to -60 dBFS is closed by RANGE; EXPAND only by (thr - level); HOLD keeps it open
    Buf g = sine(500.0, -12.0, 2.0);
    for (auto& ch : g.ch)
        for (std::size_t i = 48000; i < ch.size(); ++i) ch[i] *= 0.001f;
    auto tail = [&](const Settings& s) {
        const Buf y = run(info(), g, s);
        return rmsDb(y, 72000, 96000) - rmsDb(g, 72000, 96000);
    };
    const double gate = tail({{kGateThr, -40.0}, {kGateRel, 100.0}}), r20 = tail({{kGateThr, -40.0}, {kGateRange, 20.0}, {kGateRel, 100.0}}),
                 exp = tail({{kGateThr, -40.0}, {kGateType, kExpand}, {kGateRel, 100.0}});
    const double head = rmsDb(run(info(), g, {{kGateThr, -40.0}}), 12000, 40000) - rmsDb(g, 12000, 40000);
    auto at = [&](const Settings& s, int from, int to) { return rmsDb(run(info(), g, s), from, to) - rmsDb(g, from, to); };
    const double hold0 = at({{kGateThr, -40.0}, {kGateHold, 0.0}, {kGateRel, 20.0}}, 48000 + 4800, 48000 + 9600);
    const double hold = at({{kGateThr, -40.0}, {kGateHold, 500.0}, {kGateRel, 20.0}}, 48000 + 4800, 48000 + 9600);
    const double rel = at({{kGateThr, -40.0}, {kGateHold, 0.0}, {kGateRel, 2000.0}}, 48000 + 4800, 48000 + 9600);
    INFO("GATE thr -40: loud part %+.2f dB, quiet tail %+.1f dB (RANGE 60), RANGE 20 %+.1f, EXPAND %+.1f; 100-200 ms after: HOLD 0 %+.1f, HOLD 500 %+.1f, "
         "RELEASE 2 s %+.1f",
         head, gate, r20, exp, hold0, hold, rel);
    CHECK(std::fabs(head) < 0.1);
    CHECK(gate < -50.0 && std::fabs(r20 + 20.0) < 1.5 && std::fabs(exp + 32.0) < 2.5); // EXPAND: 1:2 under -40 = 32 dB down
    CHECK(hold > hold0 + 20.0 && rel > hold0 + 10.0);
    // attack: from closed, a slow attack opens later
    Buf o = sine(500.0, -60.0, 1.0);
    for (auto& ch : o.ch)
        for (std::size_t i = 24000; i < ch.size(); ++i) ch[i] *= 1000.0f;
    const double a1 = rmsDb(run(info(), o, {{kGateThr, -40.0}, {kGateAtt, 0.1}}), 24000, 24480) + 0.0;
    const double a100 = rmsDb(run(info(), o, {{kGateThr, -40.0}, {kGateAtt, 100.0}}), 24000, 24480);
    INFO("gate opening, first 10 ms: ATTACK 0.1 ms %.1f dBFS, 100 ms %.1f dBFS", a1, a100);
    CHECK(a1 > a100 + 6.0);
    // DUCK keyed from the side-chain: music dips while the key plays
    const Buf mus = sine(300.0, -18.0, 1.0);
    Buf key = silence(1.0);
    for (auto& ch : key.ch)
        for (int i = 24000; i < 48000; ++i) ch[static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(i * 0.1));
    auto ed = make({{kGateType, kDuck}, {kGateThr, -30.0}, {kGateRange, 12.0}, {kExtSc, 1.0}, {kGateHold, 0.0}});
    const Buf yd = proc(*ed, mus, &key);
    const double before = rmsDb(yd, 4800, 20000) - rmsDb(mus, 4800, 20000), during = rmsDb(yd, 30000, 46000) - rmsDb(mus, 30000, 46000);
    auto el = make({{kGateThr, -30.0}, {kExtSc, 1.0}, {kGateListen, 1.0}});
    const Buf yl = proc(*el, mus, &key);
    INFO("DUCK from EXT SC: before the key %+.2f dB, during %+.2f dB (RANGE 12); GATE LISTEN plays the key: %.1f dB from it", before, during,
         diffDb(key, yl));
    CHECK(std::fabs(before) < 0.1 && std::fabs(during + 12.0) < 1.0);
    CHECK(diffDb(key, yl) < -100.0);
    // SIDECHAIN EQ: the comp key loses its lows, so a loud 60 Hz tone is compressed less
    const Buf lo = sine(60.0, -6.0, 1.5);
    const double k0 = toneDb(run(info(), lo, {{kCompThr, -20.0}}), 60.0, 48000), k1 = toneDb(run(info(), lo, {{kCompThr, -20.0}, {kScEq, 1.0}}), 60.0, 48000);
    const Buf cl = run(info(), lo, {{kCompThr, -20.0}, {kScEq, 1.0}, {kCompListen, 1.0}});
    INFO("60 Hz -6 dBFS through THRESHOLD -20: %.2f dBFS, with SIDECHAIN EQ %.2f dBFS; COMP LISTEN level %.1f dBFS", k0, k1, toneDb(cl, 60.0, 48000));
    CHECK(k1 > k0 + 3.0);
    CHECK(toneDb(cl, 60.0, 48000) < -10.0);
    // stereo modes: loud L / quiet R
    Buf st = sine(1000.0, -6.0, 1.5);
    for (auto& v : st.ch[1]) v *= 0.05f;
    auto lr = [&](int mode) {
        const Buf y = run(info(), st, {{kCompThr, -20.0}, {kStereo, mode}});
        return std::pair{toneDb(y, 1000.0, 48000, -1, 0) - toneDb(st, 1000.0, 48000, -1, 0), toneDb(y, 1000.0, 48000, -1, 1) - toneDb(st, 1000.0, 48000, -1, 1)};
    };
    const auto [sl, sr] = lr(kStereoLinked);
    const auto [dl, dr] = lr(kDual);
    const auto [ml, mr] = lr(kMidSide);
    INFO("loud L, quiet R: STEREO L %+.2f / R %+.2f; DUAL %+.2f / %+.2f; M/S %+.2f / %+.2f", sl, sr, dl, dr, ml, mr);
    CHECK(std::fabs(sl - sr) < 0.2 && sr < -6.0);
    CHECK(dl < -6.0 && std::fabs(dr) < 0.2);
    CHECK(std::fabs(ml - sl) > 0.3 || std::fabs(mr - sr) > 0.3);
}

TEST(stemcouncil_insert) {
    const Buf t = sine(200.0, -6.0, 1.0);
    const double tape = thd(run(info(), t, {{kIns, kInsTape}, {kInsAmount, 60.0}}), 200.0), tube = thd(run(info(), t, {{kIns, kInsTube}, {kInsAmount, 60.0}}), 200.0);
    const double none = thd(run(info(), t, {{kIns, kInsTube}, {kInsAmount, 0.0}}), 200.0);
    const Buf loud = sine(200.0, -1.0, 1.0);
    const double clip = peakDb(run(info(), loud, {{kIns, kInsClip}, {kInsAmount, 100.0}}), 24000);
    const double ex = gainAt(6000.0, {{kIns, kInsExciter}, {kInsAmount, 100.0}}, -12.0), ex200 = gainAt(200.0, {{kIns, kInsExciter}, {kInsAmount, 100.0}}, -12.0);
    const double de = gainAt(7000.0, {{kIns, kInsDeEss}, {kInsAmount, 100.0}}, -6.0), de500 = gainAt(500.0, {{kIns, kInsDeEss}, {kInsAmount, 100.0}}, -6.0);
    Buf hit = sine(800.0, -30.0, 1.0);
    for (auto& ch : hit.ch)
        for (int i = 24000; i < 36000; ++i) ch[static_cast<std::size_t>(i)] *= 20.0f;
    const double tr0 = peakDb(hit, 24000, 24480), tr = peakDb(run(info(), hit, {{kIns, kInsTransient}, {kInsAmount, 100.0}}), 24000, 24480);
    const double trTail = rmsDb(run(info(), hit, {{kIns, kInsTransient}, {kInsAmount, 100.0}}), 32000, 36000) - rmsDb(hit, 32000, 36000);
    const double tone1 = gainAt(10000.0, {{kIns, kInsTape}, {kInsAmount, 60.0}, {kInsTone, -100.0}}), tone2 = gainAt(10000.0, {{kIns, kInsTape}, {kInsAmount, 60.0}, {kInsTone, 100.0}});
    INFO("THD -6 dBFS 200 Hz: TAPE %.1f, TUBE %.1f, AMOUNT 0 %.1f dB; CLIPPER 100 on a -1 dBFS tone: peak %.2f dBFS", tape, tube, none, clip);
    INFO("EXCITER 6 kHz %+.2f / 200 Hz %+.2f; DE-ESSER 7 kHz %+.2f / 500 Hz %+.2f; TRANSIENT hit start %.2f -> %.2f dBFS, sustain %+.2f dB; TAPE TONE 10 kHz %+.2f / %+.2f",
         ex, ex200, de, de500, tr0, tr, trTail, tone1, tone2);
    CHECK(tape > -60.0 && tube > -60.0 && none < -100.0);
    CHECK(clip < -6.0);
    CHECK(ex > 0.3 && std::fabs(ex200) < 0.1);
    CHECK(de < -6.0 && std::fabs(de500) < 0.5);
    CHECK(tr > tr0 + 2.0 && std::fabs(trTail) < 1.0);
    CHECK(tone2 > tone1 + 2.0);
}

TEST(stemcouncil_output_and_monitor) {
    Buf x = sine(1000.0, -12.0, 1.0);
    for (auto& v : x.ch[1]) v *= 0.25f;
    auto lr = [&](const Settings& s) {
        const Buf y = run(info(), x, s);
        return std::pair{toneDb(y, 1000.0, 24000, -1, 0), toneDb(y, 1000.0, 24000, -1, 1)};
    };
    const auto [l0, r0] = lr({});
    const auto [wl, wr] = lr({{kWidth, 0.0}});
    const auto [rl, rr] = lr({{kReverse, 1.0}});
    const auto [pl, pr] = lr({{kPan, 50.0}});
    const auto [ol, orr] = lr({{kOutL, -6.0}, {kOutR, -3.0}});
    const auto [fl, fr] = lr({{kFader, -60.0}});
    const auto [ml, mr] = lr({{kMute, 1.0}});
    const auto [mol, mor] = lr({{kMonitor, 1}});
    const auto [sl, sr] = lr({{kMonSel, kMonS}});
    const auto [Ll, Lr] = lr({{kMonSel, kMonR}});
    const auto [xl, xr] = lr({{kWidth, 100.0}, {kWidthMode, 1}});
    INFO("in L %.2f / R %.2f dBFS; WIDTH 0 %.2f / %.2f; REVERSE %.2f / %.2f; PAN +50 %.2f / %.2f; OUT -6/-3 %.2f / %.2f", l0, r0, wl, wr, rl, rr, pl, pr,
         ol, orr);
    INFO("FADER -INF %.1f; MUTE %.1f; MONO %.2f / %.2f; S %.2f / %.2f; R only %.2f / %.2f; MAX WIDTH %.2f / %.2f", fl, ml, mol, mor, sl, sr, Ll, Lr, xl, xr);
    CHECK(std::fabs(wl - wr) < 0.01);
    CHECK(std::fabs(rl - r0) < 0.01 && std::fabs(rr - l0) < 0.01);
    CHECK(std::fabs(pl - (l0 - 6.02)) < 0.05 && std::fabs(pr - r0) < 0.01);
    CHECK(std::fabs(ol - (l0 - 6.0)) < 0.05 && std::fabs(orr - (r0 - 3.0)) < 0.05);
    CHECK(fl < -200.0 && ml < -200.0);
    CHECK(std::fabs(mol - mor) < 0.01);
    CHECK(std::fabs(sl - sr) < 0.01 && sl < mol);
    CHECK(std::fabs(Ll - r0) < 0.01 && std::fabs(Lr - r0) < 0.01);
    CHECK(xl > l0 + 0.3);
    // PROTECT LOWS: side content under the frequency goes mono
    Buf lows = sine(50.0, -12.0, 1.0);
    for (auto& v : lows.ch[1]) v = -v; // pure side
    const double s50 = toneDb(run(info(), lows, {{kProtect, 1.0}, {kProtectFreq, 200.0}}), 50.0, 24000);
    const Buf hs = [] {
        Buf b = sine(2000.0, -12.0, 1.0);
        for (auto& v : b.ch[1]) v = -v;
        return b;
    }();
    const double s2k = toneDb(run(info(), hs, {{kProtect, 1.0}, {kProtectFreq, 200.0}}), 2000.0, 24000) + 12.0;
    INFO("PROTECT LOWS 200 Hz: 50 Hz side tone %.1f dBFS, 2 kHz side tone %+.2f dB", s50, s2k);
    CHECK(s50 < -30.0 && std::fabs(s2k) < 0.3);
    // the OUTPUT chip takes width / pan / trims out, the fader stays
    const auto [cl, cr] = lr({{kPan, 50.0}, {kOutOn, 0.0}, {kFader, -6.0}});
    CHECK(std::fabs(cl - (l0 - 6.0)) < 0.05 && std::fabs(cr - (r0 - 6.0)) < 0.05);
    std::vector<double> v(kNumParams, 0.0);
    v[kOutLink] = 1.0;
    v[kOutL] = -4.0;
    v[kOutR] = 1.0;
    const auto m = linkedMoves(v, kOutL, -1.0);
    CHECK(m.size() == 1 && m[0].first == kOutR && std::fabs(m[0].second + 2.0) < 1e-9);
}

TEST(stemcouncil_linked_instances) {
    auto& R = Registry::get();
    auto a = make({{kChannel, 0}, {kName, 0}});
    auto b = make({{kChannel, 1}, {kName, 3}});
    const Buf x = sine(1000.0, -18.0, 0.2);
    proc(*a, x);
    proc(*b, x);
    INFO("slots: A %d (channel %d), B %d (channel %d)", a->slot(), R.slots[static_cast<std::size_t>(a->slot())].channel.load(), b->slot(),
         R.slots[static_cast<std::size_t>(b->slot())].channel.load());
    CHECK(a->slot() >= 0 && b->slot() >= 0 && a->slot() != b->slot());
    CHECK(R.slotOfChannel(1) == a->slot() && R.slotOfChannel(2) == b->slot());
    // SOLO on A mutes B (solo in place across instances)
    a->setParam(kSolo, 1.0);
    proc(*a, x);
    const Buf yb = proc(*b, x);
    INFO("A soloed: B's output %.1f dBFS (after a 15 ms fade)", rmsDb(yb, 4800));
    CHECK(rmsDb(yb, 4800) < -80.0);
    a->setParam(kSolo, 0.0);
    proc(*a, x);
    CHECK(rmsDb(proc(*b, x), 4800) > -25.0);
    // a strip-row move of B's fader from A's window reaches B as its own parameter
    R.slots[static_cast<std::size_t>(b->slot())].reqFader.post(-9.0f);
    R.slots[static_cast<std::size_t>(b->slot())].reqMute.post(1.0f);
    proc(*b, x);
    const auto w = drain(*b);
    INFO("B received %zu parameter change(s)", w.size());
    CHECK(w.size() == 2 && w[0].first == kFader && std::fabs(w[0].second + 9.0) < 1e-6 && w[1].first == kMute && w[1].second == 1.0);
    b->setParam(kMute, 0.0);
    // groups: ASSIGN both to group 3, LOCK on A reaches B, CHANNEL LINK makes faders move together
    a->setParam(kGroupSel, 2);
    b->setParam(kGroupSel, 2);
    a->action(1);
    b->action(1);
    drain(*a);
    drain(*b);
    proc(*a, x);
    proc(*b, x);
    CHECK(R.slots[static_cast<std::size_t>(a->slot())].group.load() == 3 && R.slots[static_cast<std::size_t>(b->slot())].group.load() == 3);
    a->setParam(kGroupLock, 1.0);
    proc(*a, x);
    proc(*b, x);
    const auto wl = drain(*b);
    CHECK(wl.size() == 1 && wl[0].first == kGroupLock && wl[0].second == 1.0);
    a->setParam(kChanLink, 1.0);
    b->setParam(kChanLink, 1.0);
    proc(*a, x);
    proc(*b, x);
    const int moved = R.linkedFaderMove(a->slot(), -4.0);
    proc(*b, x);
    const auto wf = drain(*b);
    INFO("LOCKED group: A's fader -4 dB moved %d other channel(s); B's fader now %.1f dB", moved, wf.empty() ? 99.0 : wf[0].second);
    CHECK(moved == 1 && wf.size() == 1 && std::fabs(wf[0].second - (-9.0 - 4.0)) < 1e-4);
    // RENAME changes the group's name on every member
    a->action(3);
    proc(*a, x);
    proc(*b, x);
    const auto wn = drain(*a);
    const auto wn2 = drain(*b);
    CHECK(wn.size() == 1 && wn[0].first == kGroupName && wn2.size() == 1 && wn2[0].second == wn[0].second);
    // TRACK ORDER: B moves up and swaps with A
    b->action(4);
    drain(*b);
    proc(*b, x);
    proc(*a, x);
    drain(*a);
    proc(*a, x);
    INFO("after B moved up: A channel %d, B channel %d", R.slots[static_cast<std::size_t>(a->slot())].channel.load(),
         R.slots[static_cast<std::size_t>(b->slot())].channel.load());
    CHECK(R.slots[static_cast<std::size_t>(b->slot())].channel.load() == 1 && R.slots[static_cast<std::size_t>(a->slot())].channel.load() == 2);
    // CLEAR empties the group
    a->action(2);
    drain(*a);
    proc(*a, x);
    proc(*b, x);
    drain(*b);
    proc(*b, x);
    CHECK(R.slots[static_cast<std::size_t>(a->slot())].group.load() == 0 && R.slots[static_cast<std::size_t>(b->slot())].group.load() == 0);
    // a removed instance frees its slot
    const int sb = b->slot();
    b.reset();
    CHECK(!R.slots[static_cast<std::size_t>(sb)].active());
}

TEST(stemcouncil_presets_on_a_song) {
    const Buf s = song();
    for (const auto& p : presets()) {
        const Buf y = run(info(), s, p.values);
        INFO("preset '%s': peak %.2f dBFS, rms %.1f dB (input %.1f)", p.name.c_str(), peakDb(y), rmsDb(y), rmsDb(s));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
