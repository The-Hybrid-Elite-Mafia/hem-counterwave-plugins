// HEM StackLock - engine tests: untouched defaults / bypass / LVL / MUTE, time alignment (TIME LOCK, TIME ON,
// RESOLUTION, TIME MODE, SKIP REF), pitch alignment (PITCH LOCK, PITCH ON, TRANSPOSE, FINE, FORMANT, harmony interval,
// NATURAL vs VIBRATO), SELECTED REGION (overrides, BYPASS REGION, SPLIT, LINK TO PLAYHEAD), NOISE FILTER, stereo
// modes, linked instances (REF per group, SOLO + EXCLUSIVE, CAPTURE ALL, GLOBAL LINK, track-list requests), punch-in,
// CLEAR CAPTURE / CLEAR CACHE / EXPORT, presets.
// The "singer" is synthetic: a melody of sung notes (harmonic voice with vibrato, syllable envelopes, gaps) that each
// track performs with its own timing drift and tuning, so the truth is known exactly.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "StackLockEngine.h"
#include "RackWav.h"
#include "Yin.h"
#include "tests/TestHarness.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <numbers>
#include <random>
#include <thread>

using namespace hem;
using namespace hem::stacklock;
using namespace hem::rtest;

namespace {
using Set = std::vector<std::pair<int, double>>;
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<StackLockEngine>(); };
        return p;
    }();
    return i;
}
std::unique_ptr<StackLockEngine> make(const Set& s) {
    auto e = std::make_unique<StackLockEngine>();
    rack::applyDefaults(info(), *e);
    e->setParam(kLink, 0.0);   // tests stay independent unless they test LINK
    for (auto [p, v] : s) e->setParam(p, v);
    e->prepare(kFs, kBlock, 2);
    return e;
}
void drain(StackLockEngine& e) {
    int i;
    double v;
    std::vector<std::pair<int, double>> w;
    while (e.outputParam(i, v)) w.emplace_back(i, v);
    for (auto [p, x] : w) e.setParam(p, x);   // the host echoes every output parameter back
}

// ---------------------------------------------------------------- the synthetic singer
struct Note {
    double t, dur, midi;
};
std::vector<Note> melody() {
    std::vector<Note> m;
    std::mt19937 rng(7);
    double t = 0.30;
    const double scale[8] = {57, 59, 60, 62, 64, 62, 60, 59};
    int k = 0;
    while (t < 9.0) {
        const double dur = 0.32 + (rng() % 1000) / 1000.0 * 0.38, gap = 0.10 + (rng() % 1000) / 1000.0 * 0.16;
        m.push_back({t, dur, scale[k++ % 8]});
        t += dur + gap;
    }
    return m;
}
struct Perf {
    std::function<double(double)> delay = [](double) { return 0.0; };   // seconds late against the score
    double cents = 0.0, semis = 0.0;
    double vibHz = 5.5, vibPct = 0.4, level = 0.25;
    double noiseDb = -70.0;
    double pan = 0.0;   // stereo: R level = (1 - pan)
    unsigned seed = 1;
};
Buf sing(const Perf& p, double seconds = 10.0) {
    const auto m = melody();
    Buf b;
    b.fs = kFs;
    const int n = static_cast<int>(seconds * kFs);
    b.ch.assign(2, std::vector<float>(static_cast<std::size_t>(n), 0.0f));
    std::mt19937 rng(p.seed);
    double ph = 0.0;
    const double nAmp = std::pow(10.0, p.noiseDb / 20.0);
    for (int i = 0; i < n; ++i) {
        const double t = i / kFs, u = t - p.delay(t);
        double env = 0.0, midi = 60.0;
        for (const auto& q : m) {
            if (u < q.t - 0.05 || u > q.t + q.dur + 0.1) continue;
            const double a = std::clamp((u - q.t) / 0.02, 0.0, 1.0), r = std::clamp((q.t + q.dur - u) / 0.04 + 1.0, 0.0, 1.0);
            if (a * r > env) { env = a * r; midi = q.midi; }
        }
        const double f = 440.0 * std::pow(2.0, (midi - 69.0 + p.semis + p.cents / 100.0) / 12.0) *
                         (1.0 + p.vibPct / 100.0 * std::sin(2.0 * std::numbers::pi * p.vibHz * u));
        ph += 2.0 * std::numbers::pi * f / kFs;
        double v = 0.0;
        for (int h = 1; h <= 10; ++h) v += std::sin(h * ph) / h * (h == 3 ? 1.6 : 1.0);
        const double nz = (static_cast<double>(rng()) / 4294967295.0 * 2.0 - 1.0) * nAmp;
        const double x = p.level * env * v * 0.55 + nz;
        b.ch[0][static_cast<std::size_t>(i)] = static_cast<float>(x);
        b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(x * (1.0 - p.pan));
    }
    return b;
}

// ---------------------------------------------------------------- a little host: transport + blocks
bool waitIdle(const std::vector<StackLockEngine*>& es, double timeout = 60.0) {
    const auto t0 = std::chrono::steady_clock::now();
    int calm = 0;
    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < timeout) {
        bool all = true;
        for (auto* e : es) all = all && e->idle();
        calm = all ? calm + 1 : 0;
        if (calm >= 4) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    return false;
}
// play every track's input from song position `start` while the transport runs; returns the outputs
std::vector<Buf> play(const std::vector<StackLockEngine*>& es, const std::vector<const Buf*>& ins, int64_t start = 0, bool stopAfter = true) {
    std::vector<Buf> outs;
    for (const Buf* b : ins) outs.push_back(*b);
    const int n = ins[0]->frames();
    for (int i = 0; i < n; i += kBlock) {
        const int f = std::min(kBlock, n - i);
        for (std::size_t k = 0; k < es.size(); ++k) {
            const Buf& x = *ins[k];
            Buf& y = outs[k];
            const float* in[2] = {x.ch[0].data() + i, x.ch[1].data() + i};
            float* out[2] = {y.ch[0].data() + i, y.ch[1].data() + i};
            es[k]->setHostTransport(static_cast<double>(start + i), true);
            es[k]->process(in, out, 2, f, nullptr, 0);
            drain(*es[k]);
        }
        // a host plays in real time; this one runs ~200x faster, so give the worker a moment now and then
        if ((i / kBlock) % 64 == 63) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (stopAfter) {
        std::vector<float> z(kBlock, 0.0f), o(kBlock, 0.0f), o2(kBlock, 0.0f);
        for (auto* e : es) {
            const float* in[2] = {z.data(), z.data()};
            float* out[2] = {o.data(), o2.data()};
            e->setHostTransport(static_cast<double>(start + n), false);
            e->process(in, out, 2, kBlock, nullptr, 0);
            drain(*e);
        }
    }
    return outs;
}
// capture pass then a playback pass; returns the playback outputs
std::vector<Buf> captureAndPlay(const std::vector<StackLockEngine*>& es, const std::vector<const Buf*>& ins) {
    for (auto* e : es) e->setParam(kCap, 1.0);
    play(es, ins);
    for (auto* e : es) e->setParam(kCap, 0.0);
    waitIdle(es);
    for (auto* e : es) CHECK(e->missedSamples() == 0);
    return play(es, ins);
}

// syllable onsets (s): the -24 dB (re peak) crossings of a 5 ms RMS envelope, with 80 ms re-arm
std::vector<double> onsets(const Buf& b, int ch = 0) {
    const int hop = 240;
    std::vector<double> e;
    for (int i = 0; i + hop <= b.frames(); i += hop) {
        double s = 0.0;
        for (int j = 0; j < hop; ++j) s += b.ch[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i + j)] * b.ch[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i + j)];
        e.push_back(10.0 * std::log10(s / hop + 1e-20));
    }
    const double pk = *std::max_element(e.begin(), e.end()), thr = pk - 24.0;
    std::vector<double> on;
    double last = -1.0;
    for (std::size_t k = 1; k < e.size(); ++k)
        if (e[k] >= thr && e[k - 1] < thr) {
            // sub-frame position by interpolation
            const double f = (thr - e[k - 1]) / (e[k] - e[k - 1]);
            const double t = (static_cast<double>(k) - 1.0 + f) * hop / kFs;
            if (t - last > 0.08) on.push_back(t);
            last = t;
        }
    return on;
}
// mean / max distance (ms) from each reference onset to the nearest onset of y
std::pair<double, double> onsetErr(const Buf& ref, const Buf& y, double from = 0.5) {
    const auto a = onsets(ref), b = onsets(y);
    double s = 0.0, mx = 0.0;
    int n = 0;
    for (double t : a) {
        if (t < from) continue;
        double best = 1e9;
        for (double u : b) best = std::min(best, std::fabs(u - t));
        if (best > 0.25) continue;
        s += best;
        mx = std::max(mx, best);
        ++n;
    }
    return {n ? s / n * 1000.0 : 1e9, mx * 1000.0};
}
// pitch curve (cents re 440) every Yin hop, 0 = unvoiced
std::vector<double> pitchCurve(const Buf& b, int ch = 0) {
    voice::Yin y;
    y.prepare(kFs);
    std::vector<double> c;
    for (int i = 0; i < b.frames(); ++i)
        if (y.push(b.ch[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i)])) c.push_back(y.voiced() ? 1200.0 * std::log2(y.hz() / 440.0) : 0.0);
    return c;
}
// median and rms of (y - ref) cents over frames voiced in both (and in steady notes: neighbours voiced too)
std::pair<double, double> centsDiff(const Buf& ref, const Buf& y, double from = 0.5) {
    const auto a = pitchCurve(ref), b = pitchCurve(y);
    std::vector<double> d;
    const std::size_t k0 = static_cast<std::size_t>(from * kFs / 256.0);
    for (std::size_t k = std::max<std::size_t>(k0, 3); k + 3 < std::min(a.size(), b.size()); ++k) {
        bool ok = true;
        for (int j = -3; j <= 3; ++j) ok = ok && a[k + j] != 0.0 && b[k + j] != 0.0;
        if (ok && std::fabs(b[k] - a[k]) < 900.0) d.push_back(b[k] - a[k]);
    }
    if (d.empty()) return {1e9, 1e9};
    double mu = 0.0, s = 0.0;
    for (double v : d) mu += v;
    mu /= static_cast<double>(d.size());
    for (double v : d) s += (v - mu) * (v - mu);
    std::nth_element(d.begin(), d.begin() + static_cast<long>(d.size() / 2), d.end());
    return {d[d.size() / 2], std::sqrt(s / static_cast<double>(d.size()))};
}
Perf late(double cents = 0.0) {
    Perf p;
    p.delay = [](double t) { return 0.020 + 0.040 * t / 10.0 + 0.012 * std::sin(2.0 * std::numbers::pi * t / 1.7); };
    p.cents = cents;
    p.seed = 3;
    return p;
}
Set timeOnly() { return {{kPitchOn, 0.0}, {kTimeLock, 100.0}, {kNoise, kNoiseOff}}; }
Set pitchOnly() { return {{kTimeOn, 0.0}, {kPitchLock, 100.0}, {kNoise, kNoiseOff}}; }
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(stacklock_defaults_bypass_level_mute) {
    const Buf s = song();
    const Buf d = run(info(), s, {{kLink, 0.0}});
    const Buf b = run(info(), s, {{kLink, 0.0}, {kLvl, -12.0}, {kBypass, 1.0}});
    const Buf l = run(info(), s, {{kLink, 0.0}, {kLvl, -6.0}});
    const Buf m = run(info(), s, {{kLink, 0.0}, {kMute, 1.0}});
    INFO("defaults vs input %.1f dB, BYPASS %.1f dB; LVL -6: %.2f dB; MUTE: %.1f dBFS", diffDb(s, d), diffDb(s, b), rmsDb(l) - rmsDb(s), peakDb(m, 4800));
    CHECK(diffDb(s, d) < -200.0);
    CHECK(diffDb(s, b) < -200.0);
    CHECK(std::fabs(rmsDb(l) - rmsDb(s) + 6.0) < 0.05);
    CHECK(peakDb(m, 4800) < -120.0);
}

TEST(stacklock_align_time) {
    const Buf ref = sing({}), dub = sing(late());
    const auto before = onsetErr(ref, dub);
    auto R = make({{kRef, 1.0}});
    auto full = make(timeOnly());
    auto half = make([] { auto s = timeOnly(); s.push_back({kTimeLock, 50.0}); return s; }());
    auto off = make([] { auto s = timeOnly(); s.push_back({kTimeOn, 0.0}); return s; }());
    auto out = captureAndPlay({R.get(), full.get(), half.get(), off.get()}, {&ref, &dub, &dub, &dub});
    const auto ef = onsetErr(ref, out[1]), eh = onsetErr(ref, out[2]), eo = onsetErr(ref, out[3]);
    INFO("onset error vs reference: input %.1f ms (max %.1f); TIME LOCK 100 %.1f ms (max %.1f); LOCK 50 %.1f; TIME off %.1f",
         before.first, before.second, ef.first, ef.second, eh.first, eo.first);
    INFO("reference passes untouched: %.1f dB; render move %.1f ms", diffDb(ref, out[0]), full->render() ? full->render()->info.meanShiftMs : -1.0);
    CHECK(before.first > 30.0);
    CHECK(ef.first < 6.0 && ef.second < 15.0);
    CHECK(eh.first > ef.first + 8.0 && eh.first < before.first - 8.0);
    CHECK(std::fabs(eo.first - before.first) < 3.0);
    CHECK(diffDb(ref, out[0]) < -200.0);
    // the aligned take keeps its level and stays clean
    CHECK(std::fabs(rmsDb(out[1]) - rmsDb(dub)) < 1.0);
    CHECK(allFinite(out[1]));
}

TEST(stacklock_resolution_and_time_mode) {
    const Buf ref = sing({});
    Perf jit = late();
    // fast timing wobble: TIME MODE A (tight) follows it, B (loose) smooths it out
    jit.delay = [](double t) { return 0.035 + 0.025 * std::sin(2.0 * std::numbers::pi * t / 0.9); };
    const Buf dub = sing(jit);
    auto R = make({{kRef, 1.0}});
    auto lo = make([] { auto s = timeOnly(); s.push_back({kResolution, kResLow}); return s; }());
    auto hi = make([] { auto s = timeOnly(); s.push_back({kResolution, kResHigh}); return s; }());
    auto loose = make([] { auto s = timeOnly(); s.push_back({kTimeMode, kTimeB}); return s; }());
    auto out = captureAndPlay({R.get(), lo.get(), hi.get(), loose.get()}, {&ref, &dub, &dub, &dub});
    const auto b = onsetErr(ref, dub), el = onsetErr(ref, out[1]), eh = onsetErr(ref, out[2]), eb = onsetErr(ref, out[3]);
    INFO("onset error: input %.1f; RESOLUTION LOW %.1f, HIGH %.1f (TIME MODE A); TIME MODE B %.1f ms", b.first, el.first, eh.first, eb.first);
    CHECK(el.first < 8.0 && eh.first < 5.0);
    CHECK(eh.first <= el.first + 0.5);
    CHECK(eb.first > eh.first + 1.0 && eb.first < b.first);
}

TEST(stacklock_align_pitch) {
    const Buf ref = sing({}), dub = sing([] { Perf p; p.cents = 35.0; p.seed = 4; return p; }());
    auto R = make({{kRef, 1.0}});
    auto lock = make(pitchOnly());
    auto off = make([] { auto s = pitchOnly(); s.push_back({kPitchOn, 0.0}); return s; }());
    auto tr = make([] { auto s = pitchOnly(); s.push_back({kTranspose, 2.0}); return s; }());
    auto fine = make([] { auto s = pitchOnly(); s.push_back({kFine, -50.0}); return s; }());
    auto out = captureAndPlay({R.get(), lock.get(), off.get(), tr.get(), fine.get()}, {&ref, &dub, &dub, &dub, &dub});
    const double c0 = centsDiff(ref, dub).first, c1 = centsDiff(ref, out[1]).first, c2 = centsDiff(ref, out[2]).first;
    const double c3 = centsDiff(ref, out[3]).first, c4 = centsDiff(ref, out[4]).first;
    INFO("pitch vs reference (median cents): input %+.1f; PITCH LOCK 100 %+.1f; PITCH off %+.1f; TRANSPOSE +2 %+.1f; FINE -50 %+.1f", c0, c1, c2, c3, c4);
    CHECK(std::fabs(c0 - 35.0) < 4.0);
    CHECK(std::fabs(c1) < 6.0);
    CHECK(std::fabs(c2 - 35.0) < 4.0);
    CHECK(std::fabs(c3 - 200.0) < 8.0);
    CHECK(std::fabs(c4 + 50.0) < 8.0);
    // timing is untouched with TIME off
    INFO("PITCH LOCK only: onset change vs the take %.1f ms", onsetErr(dub, out[1]).first);
    CHECK(onsetErr(dub, out[1]).first < 3.0);
    CHECK(std::fabs(rmsDb(out[1]) - rmsDb(dub)) < 1.5);
}

TEST(stacklock_harmony_formant_and_vibrato_modes) {
    Perf rp;
    rp.vibHz = 6.0;
    rp.vibPct = 0.8;
    const Buf ref = sing(rp);
    Perf hp;
    hp.semis = 4.0;   // a major third above, 25 cents flat, its own slow vibrato
    hp.cents = -25.0;
    hp.vibHz = 3.7;
    hp.vibPct = 0.5;
    hp.seed = 5;
    const Buf har = sing(hp);
    auto R = make({{kRef, 1.0}});
    auto nat = make(pitchOnly());
    auto vib = make([] { auto s = pitchOnly(); s.push_back({kPitchMode, kVibrato}); return s; }());
    auto fm = make([] { auto s = pitchOnly(); s.push_back({kFormant, 5.0}); return s; }());
    auto out = captureAndPlay({R.get(), nat.get(), vib.get(), fm.get()}, {&ref, &har, &har, &har});
    const auto a = centsDiff(ref, har), n = centsDiff(ref, out[1]), v = centsDiff(ref, out[2]);
    INFO("harmony vs reference: input median %+.0f cents (spread %.1f); NATURAL %+.0f (spread %.1f); VIBRATO %+.0f (spread %.1f); interval found %d st",
         a.first, a.second, n.first, n.second, v.first, v.second, nat->render() ? nat->render()->info.interval : -99);
    CHECK(nat->render() && nat->render()->info.interval == 4);
    CHECK(std::fabs(n.first - 400.0) < 8.0 && std::fabs(v.first - 400.0) < 8.0);
    // VIBRATO copies the reference's wobble, so it sits closer to the reference curve than NATURAL (own wobble kept)
    CHECK(v.second < n.second - 3.0 && v.second < 5.0);
    // FORMANT moves the voice colour, not the pitch: same pitch, brighter spectrum (3rd harmonic region up)
    const double fp = centsDiff(ref, out[3]).first;
    const double hiN = toneDb(out[1], 2000.0) , hiF = toneDb(out[3], 2000.0);
    INFO("FORMANT +5: pitch %+.0f cents; spectrum differs from NATURAL by %.1f dB", fp, diffDb(out[1], out[3]));
    (void)hiN;
    (void)hiF;
    CHECK(std::fabs(fp - 400.0) < 10.0);
    CHECK(diffDb(out[1], out[3]) > -20.0);
}

TEST(stacklock_region_split_bypass_link_playhead) {
    const Buf ref = sing({}), dub = sing(late(35.0));
    Set base = {{kTimeLock, 100.0}, {kPitchLock, 100.0}, {kNoise, kNoiseOff}};
    auto R = make({{kRef, 1.0}});
    auto byp = make([&] { auto s = base; s.push_back({kRegA, 3.0}); s.push_back({kRegB, 6.0}); s.push_back({kRegBypass, 1.0}); return s; }());
    auto trn = make([&] { auto s = base; s.push_back({kRegA, 3.0}); s.push_back({kRegB, 6.0}); s.push_back({kRegTranspose, 3.0}); s.push_back({kRegPitch, 100.0}); return s; }());
    auto rt = make([&] { auto s = base; s.push_back({kRegA, 3.0}); s.push_back({kRegB, 6.0}); s.push_back({kRegTime, 0.0}); s.push_back({kRegPitch, 0.0}); return s; }());
    auto out = captureAndPlay({R.get(), byp.get(), trn.get(), rt.get()}, {&ref, &dub, &dub, &dub});
    const auto slice = [](const Buf& b, double a, double e) {
        Buf r;
        r.fs = b.fs;
        for (const auto& c : b.ch) r.ch.emplace_back(c.begin() + static_cast<long>(a * kFs), c.begin() + static_cast<long>(e * kFs));
        return r;
    };
    // BYPASS REGION: inside = the take as sung, outside = aligned
    const double inByp = diffDb(slice(dub, 3.3, 5.7), slice(out[1], 3.3, 5.7));
    const auto outAl = onsetErr(slice(ref, 6.5, 9.5), slice(out[1], 6.5, 9.5), 0.0);
    // region TRANSPOSE +3 only inside
    const double tIn = centsDiff(slice(ref, 3.3, 5.7), slice(out[2], 3.3, 5.7), 0.0).first, tOut = centsDiff(slice(ref, 6.5, 9.5), slice(out[2], 6.5, 9.5), 0.0).first;
    // region TIME 0 / PITCH 0 = this part untouched in time and pitch, the rest locked
    const auto rIn = onsetErr(slice(ref, 3.3, 5.7), slice(out[3], 3.3, 5.7), 0.0), rOut = onsetErr(slice(ref, 6.5, 9.5), slice(out[3], 6.5, 9.5), 0.0);
    const double pIn = centsDiff(slice(ref, 3.3, 5.7), slice(out[3], 3.3, 5.7), 0.0).first;
    INFO("BYPASS REGION: inside vs take %.1f dB, outside onset error %.1f ms; region TRANSPOSE +3: inside %+.0f, outside %+.0f cents", inByp, outAl.first, tIn, tOut);
    INFO("region TIME 0 / PITCH 0: inside onset error %.1f ms, pitch %+.0f cents; outside onset error %.1f ms", rIn.first, pIn, rOut.first);
    CHECK(inByp < -60.0);
    CHECK(outAl.first < 5.0);
    CHECK(std::fabs(tIn - 300.0) < 10.0 && std::fabs(tOut) < 8.0);
    CHECK(rIn.first > 25.0 && std::fabs(pIn - 35.0) < 8.0 && rOut.first < 5.0);

    // a plain buffer for single blocks
    const Buf x = sing({}, 0.2);
    std::vector<float> o(kBlock), o2(kBlock);
    const float* in[2] = {x.ch[0].data(), x.ch[1].data()};
    float* out2[2] = {o.data(), o2.data()};

    // LINK TO PLAYHEAD: the region follows the phrase under the playhead (reference phrases)
    auto R2 = make({{kRef, 1.0}, {kRefGroup, 2.0}});
    auto L = make({{kRefGroup, 2.0}, {kRegLinkPlay, 1.0}});
    captureAndPlay({R2.get(), L.get()}, {&ref, &dub});
    // park the playhead in the middle of the 5th note of the melody and let the worker pick it
    const auto m = [] {
        std::vector<double> t;
        std::mt19937 rng(7);
        double tt = 0.30;
        while (tt < 9.0) {
            const double dur = 0.32 + (rng() % 1000) / 1000.0 * 0.38, gap = 0.10 + (rng() % 1000) / 1000.0 * 0.16;
            t.push_back(tt);
            t.push_back(tt + dur);
            tt += dur + gap;
        }
        return t;
    }();
    const double mid = 0.5 * (m[8] + m[9]);
    // start from "no region" so whatever phrase holds the playhead shows up as a change
    L->setParam(kRegA, 0.0);
    L->setParam(kRegB, 0.0);
    {
        const auto rc = Registry::get().slots[static_cast<std::size_t>(R2->slot())].capture.load();
        std::string ph;
        char t[48];
        for (std::size_t q = 0; rc && q + 1 < rc->markers.size(); q += 2) {
            std::snprintf(t, sizeof t, " %.2f-%.2f", rc->markers[q], rc->markers[q + 1]);
            ph += t;
        }
        INFO("reference phrases:%s", ph.c_str());
    }
    for (int k = 0; k < 600; ++k) {
        L->setHostTransport(mid * kFs, false);
        L->process(in, out2, 2, kBlock, nullptr, 0);
        int pi;
        double pv;
        double a = -1.0, b = -1.0;
        while (L->outputParam(pi, pv)) {
            L->setParam(pi, pv);
            if (pi == kRegA) a = pv;
            if (pi == kRegB) b = pv;
        }
        if (a >= 0.0) {
            // the phrase starts on a note start and ends on a note end (+ its 40 ms release), around the playhead
            double ds = 1e9, de = 1e9;
            for (std::size_t q = 0; q + 1 < m.size(); q += 2) {
                ds = std::min(ds, std::fabs(a - m[q]));
                de = std::min(de, std::fabs(b - (m[q + 1] + 0.04)));
            }
            INFO("LINK TO PLAYHEAD at %.2f s: region %.3f - %.3f s (nearest note start %.0f ms away, note end %.0f ms)", mid, a, b, ds * 1000.0, de * 1000.0);
            CHECK(a <= mid && mid < b);
            CHECK(ds < 0.03 && de < 0.03);
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        CHECK(k < 599);   // up to 6 s on a slow 32-bit test machine
    }
}

TEST(stacklock_split_marks_region) {
    auto e = make({});
    const Buf x = sing({}, 0.1);
    std::vector<float> o(kBlock), o2(kBlock);
    const float* in[2] = {x.ch[0].data(), x.ch[1].data()};
    float* out[2] = {o.data(), o2.data()};
    double a = -1, b = -1;
    const auto grab = [&] {
        int pi;
        double pv;
        while (e->outputParam(pi, pv)) {
            e->setParam(pi, pv);
            if (pi == kRegA) a = pv;
            if (pi == kRegB) b = pv;
        }
    };
    e->setHostTransport(4.5 * kFs, false);
    e->process(in, out, 2, kBlock, nullptr, 0);
    e->action(kActSplit);
    grab();
    e->setHostTransport(2.0 * kFs, false);
    e->process(in, out, 2, kBlock, nullptr, 0);
    e->action(kActSplit);
    grab();
    INFO("SPLIT at 4.5 s then 2.0 s: region %.2f - %.2f s", a, b);
    CHECK(std::fabs(a - 2.0) < 0.01 && std::fabs(b - 4.5) < 0.01);
}

TEST(stacklock_skip_ref_noise_filter_stereo) {
    // the reference sings only the first half; the take sings everything, late
    Perf hp = late();
    const Buf full = sing({});
    Buf ref = full;
    for (auto& c : ref.ch)
        for (std::size_t i = static_cast<std::size_t>(5.0 * kFs); i < c.size(); ++i) c[i] = 0.0f;
    hp.noiseDb = -50.0;
    const Buf dub = sing(hp);
    auto R = make({{kRef, 1.0}});
    auto plain = make(timeOnly());
    auto skip = make([] { auto s = timeOnly(); s.push_back({kSkipRef, 1.0}); return s; }());
    auto nAuto = make([] { auto s = timeOnly(); s.back() = {kNoise, kNoiseAuto}; return s; }());
    auto nOn = make([] { auto s = timeOnly(); s.back() = {kNoise, kNoiseOn}; return s; }());
    auto out = captureAndPlay({R.get(), plain.get(), skip.get(), nAuto.get(), nOn.get()}, {&ref, &dub, &dub, &dub, &dub});
    // SKIP REF: where the reference is silent (after 5 s) the take is left as sung
    const auto onAfter = [&](const Buf& y) {
        Buf a, b;
        for (int c = 0; c < 2; ++c) {
            a.ch.emplace_back(dub.ch[static_cast<std::size_t>(c)].begin() + static_cast<long>(5.6 * kFs), dub.ch[static_cast<std::size_t>(c)].end());
            b.ch.emplace_back(y.ch[static_cast<std::size_t>(c)].begin() + static_cast<long>(5.6 * kFs), y.ch[static_cast<std::size_t>(c)].end());
        }
        return onsetErr(a, b, 0.0).first;
    };
    const double sk = onAfter(out[2]), pl = onAfter(out[1]);
    // NOISE FILTER: the hiss in the gaps between words goes down, the words stay
    const auto gapDb = [&](const Buf& y) {
        // median level of the middle of every long gap of the reference (the aligned take is quiet there too)
        std::vector<double> lv;
        const auto on = onsets(full);
        const auto mel = melody();
        for (std::size_t k = 0; k + 1 < mel.size(); ++k) {
            const double g0 = mel[k].t + mel[k].dur + 0.06, g1 = mel[k + 1].t - 0.03;
            if (g1 - g0 < 0.06 || mel[k + 1].t > 4.9) continue;
            double s2 = 0.0;
            int n = 0;
            for (int i = static_cast<int>(g0 * kFs); i < static_cast<int>(g1 * kFs); ++i) { s2 += y.ch[0][static_cast<std::size_t>(i)] * y.ch[0][static_cast<std::size_t>(i)]; ++n; }
            lv.push_back(10.0 * std::log10(s2 / n + 1e-20));
        }
        (void)on;
        std::nth_element(lv.begin(), lv.begin() + static_cast<long>(lv.size() / 2), lv.end());
        return lv[lv.size() / 2];
    };
    const double g0 = gapDb(out[1]), ga = gapDb(out[3]), go = gapDb(out[4]);
    INFO("after the reference stops: onset change vs the take %.1f ms with SKIP REF, %.1f without", sk, pl);
    INFO("NOISE FILTER gap level: OFF %.1f, AUTO %.1f, ON %.1f dB; word level OFF %.1f, AUTO %.1f dB", g0, ga, go, rmsDb(out[1]), rmsDb(out[3]));
    CHECK(sk < 1.0);
    CHECK(ga < g0 - 6.0 && go < ga - 6.0);
    CHECK(std::fabs(rmsDb(out[3]) - rmsDb(out[1])) < 1.0);

    // stereo: SUM plays a mono take, DUAL keeps L / R apart, MID-SIDE keeps the side (warped in time only)
    Perf sp = late();
    sp.pan = 0.5;
    const Buf st = sing(sp);
    const Buf sref = sing({});
    auto R2 = make({{kRef, 1.0}, {kRefGroup, 3.0}});
    auto sum = make([] { auto s = timeOnly(); s.push_back({kRefGroup, 3.0}); return s; }());
    auto dual = make([] { auto s = timeOnly(); s.push_back({kRefGroup, 3.0}); s.push_back({kStereo, kDual}); return s; }());
    auto msd = make([] { auto s = timeOnly(); s.push_back({kRefGroup, 3.0}); s.push_back({kStereo, kMidSide}); return s; }());
    auto so = captureAndPlay({R2.get(), sum.get(), dual.get(), msd.get()}, {&sref, &st, &st, &st});
    const auto lr = [](const Buf& y) { return rmsDb(Buf{y.fs, {y.ch[0]}}) - rmsDb(Buf{y.fs, {y.ch[1]}}); };
    INFO("L - R level: take %.2f dB, SUM %.2f, DUAL %.2f, MID-SIDE %.2f; onset error DUAL %.1f, MID-SIDE %.1f ms", lr(st), lr(so[1]), lr(so[2]), lr(so[3]),
         onsetErr(sref, so[2]).first, onsetErr(sref, so[3]).first);
    CHECK(std::fabs(lr(so[1])) < 0.01);
    CHECK(std::fabs(lr(so[2]) - lr(st)) < 0.3 && std::fabs(lr(so[3]) - lr(st)) < 0.5);
    CHECK(onsetErr(sref, so[2]).first < 5.0 && onsetErr(sref, so[3]).first < 5.0);
}

TEST(stacklock_linked_tracks) {
    auto& R = Registry::get();
    auto a = make({{kRef, 1.0}, {kName, 0.0}});
    auto b = make({{kName, 1.0}});
    auto c = make({{kName, 2.0}});
    const Buf x = sing({}, 0.3);
    std::vector<StackLockEngine*> es = {a.get(), b.get(), c.get()};
    const auto tick = [&] { play(es, {&x, &x, &x}, 0, false); };
    tick();
    CHECK(R.refOf(0) == a->slot());
    // REF is one per group: B claims it, A lets go
    b->setParam(kRef, 1.0);
    tick();
    tick();
    INFO("after B pressed REF: group A reference slot %d (A %d, B %d), A REF %d", R.refOf(0), a->slot(), b->slot(), R.slots[static_cast<std::size_t>(a->slot())].ref.load());
    CHECK(R.refOf(0) == b->slot() && R.slots[static_cast<std::size_t>(a->slot())].ref.load() == 0);
    // another group can have its own
    c->setParam(kRefGroup, 1.0);
    c->setParam(kRef, 1.0);
    tick();
    CHECK(R.countRefs() == 2 && R.slots[static_cast<std::size_t>(b->slot())].ref.load() == 1);
    // SOLO: solo-in-place mutes the others; EXCLUSIVE keeps only the newest
    a->setParam(kSolo, 1.0);
    const Buf tone = sine(300.0, -12.0, 0.3);
    auto o = play(es, {&tone, &tone, &tone}, 0, false);
    INFO("A soloed: A %.1f dBFS, B %.1f dBFS", peakDb(o[0], 4800), peakDb(o[1], 4800));
    CHECK(peakDb(o[0], 4800) > -30.0 && peakDb(o[1], 4800) < -80.0);
    for (auto* e : es) e->setParam(kSoloMode, kSoloExclusive);
    b->setParam(kSolo, 1.0);
    tick();
    tick();
    CHECK(R.slots[static_cast<std::size_t>(a->slot())].solo.load() == 0 && R.slots[static_cast<std::size_t>(b->slot())].solo.load() == 1);
    b->setParam(kSolo, 0.0);
    tick();
    // the track list moves other tracks through requests
    R.slots[static_cast<std::size_t>(c->slot())].reqLvl.post(-9.0f);
    R.slots[static_cast<std::size_t>(c->slot())].reqMute.post(1.0f);
    tick();
    INFO("C after list edits: LVL %.1f, MUTE %d", R.slots[static_cast<std::size_t>(c->slot())].lvl.load(), R.slots[static_cast<std::size_t>(c->slot())].mute.load());
    CHECK(std::fabs(R.slots[static_cast<std::size_t>(c->slot())].lvl.load() + 9.0f) < 1e-4f && R.slots[static_cast<std::size_t>(c->slot())].mute.load() == 1);
    // CAPTURE ALL arms every track
    a->action(kActCaptureAll);
    tick();
    CHECK(R.slots[static_cast<std::size_t>(a->slot())].cap.load() && R.slots[static_cast<std::size_t>(b->slot())].cap.load() &&
          R.slots[static_cast<std::size_t>(c->slot())].cap.load());
    for (auto* e : es) e->setParam(kCap, 0.0);
    tick();
    // GLOBAL LINK: a TIME LOCK change on one linked track reaches the others; unlinked tracks keep theirs
    for (auto* e : es) e->setParam(kLink, 1.0);
    tick();
    a->setParam(kTimeLock, 42.0);
    tick();
    tick();
    c->setParam(kLink, 0.0);
    a->setParam(kPitchLock, 33.0);
    tick();
    tick();
    const double bt = R.linkVal[1].load();
    INFO("linked TIME LOCK value %.0f; PITCH LOCK shared %.0f", bt, R.linkVal[3].load());
    INFO("B: TIME LOCK %.0f, PITCH LOCK %.0f; C (unlinked before the PITCH change): TIME LOCK %.0f, PITCH LOCK %.0f", b->param(kTimeLock),
         b->param(kPitchLock), c->param(kTimeLock), c->param(kPitchLock));
    CHECK(std::fabs(bt - 42.0) < 1e-9);
    CHECK(b->param(kTimeLock) == 42.0 && b->param(kPitchLock) == 33.0 && c->param(kTimeLock) == 42.0 && c->param(kPitchLock) == 65.0);
    // read B's and C's values back through what they pushed to the host
    int pi;
    double pv;
    // a fresh linked track adopts the shared settings instead of resetting them
    auto d = make({});
    d->setParam(kLink, 1.0);
    es.push_back(d.get());
    double seenTime = -1.0;
    {
        const float* in[2] = {x.ch[0].data(), x.ch[1].data()};
        std::vector<float> o1(kBlock), o2(kBlock);
        float* out[2] = {o1.data(), o2.data()};
        d->process(in, out, 2, kBlock, nullptr, 0);
        while (d->outputParam(pi, pv))
            if (pi == kTimeLock) seenTime = pv;
    }
    INFO("new linked track took TIME LOCK %.0f", seenTime);
    CHECK(std::fabs(seenTime - 42.0) < 1e-9);
    const int sd = d->slot();
    d.reset();
    CHECK(!R.slots[static_cast<std::size_t>(sd)].active());
}

TEST(stacklock_punch_in_clear_cache_export) {
    const Buf ref = sing({}), dub = sing(late());
    auto R = make({{kRef, 1.0}, {kRefGroup, 1.0}});
    auto D = make([] { auto s = timeOnly(); s.push_back({kRefGroup, 1.0}); return s; }());
    auto out = captureAndPlay({R.get(), D.get()}, {&ref, &dub});
    const double e1 = onsetErr(ref, out[1]).first;
    // punch-in: the singer redoes 6-8 s 30 ms later; capture only that part
    Perf p2 = late();
    p2.delay = [](double t) { return 0.020 + 0.040 * t / 10.0 + 0.012 * std::sin(2.0 * std::numbers::pi * t / 1.7) + (t > 6.0 && t < 8.0 ? 0.030 : 0.0); };
    const Buf redo = sing(p2);
    Buf part;
    for (const auto& c : redo.ch) part.ch.emplace_back(c.begin() + static_cast<long>(6.0 * kFs), c.begin() + static_cast<long>(8.0 * kFs));
    Buf refPart;
    for (const auto& c : ref.ch) refPart.ch.emplace_back(c.begin() + static_cast<long>(6.0 * kFs), c.begin() + static_cast<long>(8.0 * kFs));
    D->setParam(kCap, 1.0);
    play({R.get(), D.get()}, {&refPart, &part}, static_cast<int64_t>(6.0 * kFs));
    D->setParam(kCap, 0.0);
    play({R.get(), D.get()}, {&refPart, &part}, static_cast<int64_t>(6.0 * kFs));
    waitIdle({R.get(), D.get()});
    const auto cap = Registry::get().slots[static_cast<std::size_t>(D->slot())].capture.load();
    // the capture now holds the new take in 6-8 s and the old one elsewhere
    Buf capB;
    capB.ch.assign(2, cap->a[0]);
    Buf redoMono;
    redoMono.ch.assign(2, std::vector<float>(cap->a[0].size()));
    for (std::size_t i = 0; i < redoMono.ch[0].size(); ++i)
        redoMono.ch[0][i] = redoMono.ch[1][i] = (i >= static_cast<std::size_t>(6.0 * kFs) && i < static_cast<std::size_t>(8.0 * kFs)) ? 0.5f * (redo.ch[0][i] + redo.ch[1][i])
                                                                                                                                      : 0.5f * (dub.ch[0][i] + dub.ch[1][i]);
    INFO("punch-in capture vs (old take + new 6-8 s): %.1f dB; first alignment %.1f ms", diffDb(redoMono, capB), e1);
    CHECK(diffDb(redoMono, capB) < -100.0);
    auto out2 = play({R.get(), D.get()}, {&ref, &redo});
    const double e2 = onsetErr(ref, out2[1]).first;
    INFO("after punch-in: onset error %.1f ms", e2);
    CHECK(e2 < 5.0);
    // CLEAR CACHE: same result worked out again
    const auto r1 = D->render();
    D->action(kActClearCache);
    play({R.get(), D.get()}, {&ref, &redo}, 0, true);
    waitIdle({R.get(), D.get()});
    const auto r2 = D->render();
    CHECK(r1 && r2 && r1.get() != r2.get());
    if (r1 && r2) {
        Buf a, b;
        a.ch.assign(1, r1->a[0]);
        b.ch.assign(1, r2->a[0]);
        CHECK(diffDb(a, b) < -100.0);
    }
    // EXPORT writes the aligned take as a WAV
    const auto tmp = std::filesystem::temp_directory_path() / "hem_stacklock_test_home";
    std::filesystem::create_directories(tmp);
#ifdef _WIN32
    _putenv_s("USERPROFILE", tmp.string().c_str());
#else
    setenv("HOME", tmp.string().c_str(), 1);
#endif
    D->action(kActExport);
    waitIdle({D.get()});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const std::string path = D->lastExport();
    rack::WavAudio w;
    std::string err;
    const bool ok = !path.empty() && rack::readWavFile(path, w, err);
    INFO("EXPORT: %s (%zu frames)", path.c_str(), w.frames());
    CHECK(ok && w.frames() == static_cast<std::size_t>(r2 ? r2->len : 0));
    // CLEAR CAPTURE: back to the live input
    D->action(kActClearCapture);
    play({R.get(), D.get()}, {&ref, &redo}, 0, true);
    waitIdle({R.get(), D.get()});
    auto out3 = play({R.get(), D.get()}, {&ref, &redo});
    INFO("after CLEAR CAPTURE: output vs live input %.1f dB, state %d", diffDb(redo, out3[1]), D->captureState());
    CHECK(diffDb(redo, out3[1]) < -200.0 && D->captureState() == kCapNone && !D->render());
    std::filesystem::remove_all(tmp);
}

TEST(stacklock_presets_on_a_song) {
    const Buf s = song();
    for (const auto& p : presets()) {
        Set v = p.values;
        v.push_back({kLink, 0.0});
        const Buf y = run(info(), s, v);
        INFO("preset '%s': peak %.2f dBFS", p.name.c_str(), peakDb(y));
        CHECK(allFinite(y));
        CHECK(peakDb(y) < 0.0);
    }
}
