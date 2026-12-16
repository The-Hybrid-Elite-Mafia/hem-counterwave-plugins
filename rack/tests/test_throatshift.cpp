// HEM ThroatShift - engine tests: the YIN tracker, defaults = the dry signal, PITCH keeps the throat, FORMANT keeps the
// notes, LINK moves both, FINE, FLATTEN to the nearest note and to a chosen note, the M1 / M2 modulators (LFO, SEQ steps,
// tempo SYNC, DRAWN points), AM and PT following the input and the side-chain key, BYPASS, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "ThroatShiftEngine.h"
#include "Yin.h"
#include "tests/TestHarness.h"

#include <cmath>
#include <numbers>
#include <set>

using namespace hem;
using namespace hem::throat;
using namespace hem::rtest;

namespace {
constexpr double kPi = std::numbers::pi;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<ThroatShiftEngine>(); };
        return p;
    }();
    return i;
}
constexpr int kLat = ThroatShiftEngine::kLatency;
double zcHz(const Buf& b, int from) {
    int first = -1, last = -1, n = 0;
    for (int i = from + 1; i < b.frames(); ++i)
        if (b.ch[0][static_cast<std::size_t>(i - 1)] < 0.0f && b.ch[0][static_cast<std::size_t>(i)] >= 0.0f) {
            if (first < 0) first = i;
            else ++n;
            last = i;
        }
    return n > 0 ? 48000.0 * n / (last - first) : 0.0;
}
// buzzy vowel: pulse train at f0 through resonances at 700 / 1200 Hz
Buf vowel(double f0, double seconds) {
    Buf b = silence(seconds);
    double y1 = 0, y2 = 0, z1 = 0, z2 = 0, ph = 0;
    const auto reson = [](double f, double bw, double& a1, double& a2) {
        const double r = std::exp(-kPi * bw / 48000.0);
        a1 = 2.0 * r * std::cos(2.0 * kPi * f / 48000.0);
        a2 = -r * r;
    };
    double a1, a2, c1, c2;
    reson(700.0, 90.0, a1, a2);
    reson(1200.0, 110.0, c1, c2);
    for (int i = 0; i < b.frames(); ++i) {
        ph += f0 / 48000.0;
        double pulse = 0.0;
        if (ph >= 1.0) { ph -= 1.0; pulse = 1.0; }
        const double f1 = pulse + a1 * y1 + a2 * y2;
        y2 = y1;
        y1 = f1;
        const double f2 = f1 + c1 * z1 + c2 * z2;
        z2 = z1;
        z1 = f2;
        b.ch[0][static_cast<std::size_t>(i)] = b.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(f2 * 0.004);
    }
    return b;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }

// drive an engine by hand (side-chain key, tempo) and record a modulator after every 32-sample block
struct Drive {
    ThroatShiftEngine e;
    explicit Drive(const std::vector<std::pair<int, double>>& s, double bpm = 120.0) {
        const auto ps = params();
        for (int k = 0; k < kNumParams; ++k) e.setParam(k, ps[static_cast<std::size_t>(k)].def);
        for (const auto& [k, v] : s) e.setParam(k, v);
        e.setHostTempo(bpm);
        e.prepare(48000.0, 512, 2);
    }
    // returns the chosen source's value per 32-sample block
    std::vector<double> go(const Buf& in, const Buf* key, int source, Buf* out = nullptr) {
        std::vector<double> v;
        Buf o = in;
        for (int i = 0; i + 32 <= in.frames(); i += 32) {
            const float* ip[2] = {in.ch[0].data() + i, in.ch[1].data() + i};
            float* op[2] = {o.ch[0].data() + i, o.ch[1].data() + i};
            const float* kp[2] = {nullptr, nullptr};
            if (key) { kp[0] = key->ch[0].data() + i; kp[1] = key->ch[1].data() + i; }
            e.process(ip, op, 2, 32, key ? kp : nullptr, key ? 2 : 0);
            v.push_back(source < 0 ? e.pitchNow() : e.modValue(source));
        }
        if (out) *out = o;
        return v;
    }
};
int upCrossings(const std::vector<double>& v, std::size_t from) {
    int n = 0;
    for (std::size_t i = from + 1; i < v.size(); ++i)
        if (v[i - 1] < 0.0 && v[i] >= 0.0) ++n;
    return n;
}
} // namespace

TEST(voice_yin_tracks_pitch_and_rejects_noise) {
    for (double f : {82.0, 150.0, 220.0, 440.0, 880.0}) {
        hem::voice::Yin y;
        y.prepare(48000.0);
        int voiced = 0, n = 0;
        double hz = 0.0;
        for (int i = 0; i < 48000; ++i)
            if (y.push(0.3 * std::sin(2 * kPi * f * i / 48000.0)) && i > 4800) {
                ++n;
                if (y.voiced()) { ++voiced; hz = y.hz(); }
            }
        INFO("sine %.0f Hz: tracked %.1f Hz, voiced %d of %d estimates", f, hz, voiced, n);
        CHECK(voiced > n * 9 / 10);
        CHECK(std::fabs(hz - f) < f * 0.01);
    }
    const Buf v = vowel(150.0, 1.0);
    hem::voice::Yin y;
    y.prepare(48000.0);
    double hz = 0.0;
    for (int i = 0; i < v.frames(); ++i)
        if (y.push(v.ch[0][static_cast<std::size_t>(i)]) && y.voiced()) hz = y.hz();
    const Buf nz = noise(-20.0, 1.0);
    hem::voice::Yin yn;
    yn.prepare(48000.0);
    int nv = 0, nn = 0;
    for (int i = 0; i < nz.frames(); ++i)
        if (yn.push(nz.ch[0][static_cast<std::size_t>(i)])) { ++nn; nv += yn.voiced() ? 1 : 0; }
    INFO("buzzy vowel at 150 Hz: tracked %.1f Hz; white noise voiced %d of %d estimates", hz, nv, nn);
    CHECK(std::fabs(hz - 150.0) < 1.5);
    CHECK(nv < nn / 10);
}

TEST(throatshift_defaults_are_the_dry_signal) {
    const Buf s = song();
    const Buf o = run(info(), s, {});
    INFO("defaults on a real drum clip: largest difference %.1f dB after %d samples of latency", diffDb(s, o, kLat), kLat);
    CHECK(diffDb(s, o, kLat) < -100.0);
    const Buf b = run(info(), s, {{kPitch, 7.0}, {kFormant, -5.0}, {kBypass, 1.0}});
    INFO("BYPASS with PITCH +7 / FORMANT -5: largest difference %.1f dB", diffDb(s, b, kLat));
    CHECK(diffDb(s, b, kLat) < -200.0);
}

TEST(throatshift_pitch_moves_notes_and_keeps_the_throat) {
    const Buf in = sine(440.0, -20.0, 1.0);
    for (double st : {-12.0, -5.0, 5.0, 12.0}) {
        const Buf o = run(info(), in, {{kPitch, st}});
        const double f = zcHz(o, 12000), want = 440.0 * std::pow(2.0, st / 12.0);
        INFO("PITCH %+.0f: 440 Hz -> %.1f Hz (want %.1f)", st, f, want);
        CHECK(std::fabs(f - want) < want * 0.01);
    }
    const Buf fine = run(info(), in, {{kPitch, 12.0}, {kFine, 1.0}});
    INFO("FINE on, PITCH +12 = +1 semitone: %.1f Hz (want 466.2)", zcHz(fine, 12000));
    CHECK(std::fabs(zcHz(fine, 12000) - 466.16) < 3.0);
    // the throat: a 150 Hz vowel shifted +5 st keeps its resonance near 700 Hz. Harmonics of 200 Hz: 600 / 800
    // straddle 700 and stay strong next to 1000 (which sits between the resonances)
    const Buf v = vowel(150.0, 1.5);
    const Buf up = run(info(), v, {{kPitch, 5.0}});
    const double f0 = 150.0 * std::pow(2.0, 5.0 / 12.0);
    const double h4 = toneDb(up, 4.0 * f0, 24000), h7 = toneDb(up, 7.0 * f0, 24000);
    const Buf naive = run(info(), v, {{kLink, 5.0}}); // LINK moves the throat too
    const double n4 = toneDb(naive, 4.0 * f0, 24000), n7 = toneDb(naive, 7.0 * f0, 24000);
    INFO("vowel +5 st (f0 %.0f): PITCH keeps throat -> h4 %.1f h7 %.1f dB (h7-h4 %+.1f); LINK moves it -> h4 %.1f h7 %.1f (%+.1f)",
         f0, h4, h7, h7 - h4, n4, n7, n7 - n4);
    CHECK((n7 - n4) > (h7 - h4) + 3.0);
    CHECK(std::fabs(zcHz(up, 24000) - f0) < 20.0 || toneDb(up, f0, 24000) > toneDb(up, 150.0, 24000) + 10.0);
}

TEST(throatshift_formant_moves_the_throat_not_the_notes) {
    const Buf v = vowel(150.0, 1.5);
    const Buf o = run(info(), v, {{kFormant, 4.0}});
    const double before = toneDb(v, 900.0, 24000) - toneDb(v, 600.0, 24000), after = toneDb(o, 900.0, 24000) - toneDb(o, 600.0, 24000);
    INFO("FORMANT +4: 900 vs 600 Hz harmonic %+.1f -> %+.1f dB; 150 Hz %.1f dB, 225 Hz (no harmonic) %.1f dB", before, after,
         toneDb(o, 150.0, 24000), toneDb(o, 225.0, 24000));
    CHECK(after > before + 4.0);
    CHECK(toneDb(o, 225.0, 24000) < toneDb(o, 150.0, 24000) - 20.0);
}

TEST(throatshift_flatten_pulls_to_the_note) {
    const Buf in = sine(452.0, -20.0, 1.5); // about +47 cents over A4
    const Buf a = run(info(), in, {{kFlatten, 1.0}});
    const Buf half = run(info(), in, {{kFlatten, 1.0}, {kRange, 50.0}});
    const Buf cs = run(info(), in, {{kFlatten, 1.0}, {kNote, 2.0}}); // C#: the nearest C# is C#5 = 554 Hz
    INFO("452 Hz: FLATTEN NEAREST -> %.1f Hz (440), RANGE 50 %% -> %.1f Hz (~446), NOTE C# -> %.1f Hz (554.4)", zcHz(a, 36000), zcHz(half, 36000),
         zcHz(cs, 36000));
    CHECK(std::fabs(zcHz(a, 36000) - 440.0) < 2.0);
    CHECK(std::fabs(zcHz(half, 36000) - 445.9) < 2.0);
    CHECK(std::fabs(zcHz(cs, 36000) - 554.37) < 4.0);
}

TEST(throatshift_lfo_seq_sync_and_drawn_shapes) {
    const Buf in = sine(220.0, -20.0, 4.0);
    // M1 LFO sine 2 Hz: 2 cycles per second, full swing
    Drive lfo({{kM1Rate, 2.0}});
    const auto v = lfo.go(in, nullptr, kSrcM1);
    const double hi = *std::max_element(v.begin(), v.end()), lo = *std::min_element(v.begin(), v.end());
    const int cyc = upCrossings(v, 0);
    // SYNC at 120 BPM with the knob at 1 Hz (middle of the dial) = 1 beat = 2 Hz; at 60 BPM = 1 Hz
    Drive s120({{kM1Rate, 1.0}, {kM1Sync, 1.0}}, 120.0), s60({{kM1Rate, 1.0}, {kM1Sync, 1.0}}, 60.0);
    const int c120 = upCrossings(s120.go(in, nullptr, kSrcM1), 0), c60 = upCrossings(s60.go(in, nullptr, kSrcM1), 0);
    // M2 SEQ 4 steps, saw up: four distinct held values
    Drive seq({{kM2Mode, kSeq}, {kM2Steps, 4.0}, {kM2Shape, kSawUp}, {kM2Rate, 1.0}});
    std::set<long> held;
    for (double x : seq.go(in, nullptr, kSrcM2)) held.insert(std::lround(x * 1000.0));
    // LEVEL 50 halves it; DRAWN with every point +1 = steady +1, routed 50 % to pitch = +6 st
    Drive lvl({{kM1Rate, 2.0}, {kM1Level, 50.0}});
    const auto lv = lvl.go(in, nullptr, kSrcM1);
    std::vector<std::pair<int, double>> drawn = {{kM1Shape, kDrawn}, {kPitchM1, 50.0}};
    for (int k = 0; k < kPoints; ++k) drawn.push_back({kM1Pts + k, 1.0});
    Drive dr(drawn);
    Buf dout;
    const auto dp = dr.go(in, nullptr, -1, &dout);
    INFO("LFO 2 Hz: %d cycles in 4 s, swing %.2f .. %.2f; SYNC 1 beat: %d cycles at 120 BPM, %d at 60; SEQ 4 steps: %zu values; "
         "LEVEL 50: peak %.2f; DRAWN all +1 at 50 %%: pitch %+.2f st, tone %.1f Hz",
         cyc, lo, hi, c120, c60, held.size(), *std::max_element(lv.begin(), lv.end()), dp.back(), zcHz(dout, 96000));
    CHECK(cyc >= 7 && cyc <= 8);
    CHECK(hi > 0.99 && lo < -0.99);
    CHECK(c120 >= 7 && c120 <= 8);
    CHECK(c60 >= 3 && c60 <= 4);
    CHECK(held.size() == 4);
    CHECK(std::fabs(*std::max_element(lv.begin(), lv.end()) - 0.5) < 0.01);
    CHECK(std::fabs(dp.back() - 6.0) < 0.01);
    CHECK(std::fabs(zcHz(dout, 96000) - 220.0 * std::pow(2.0, 0.5)) < 4.0);
}

TEST(throatshift_key_drives_am_and_pt) {
    // the track is quiet and at 220 Hz; the side-chain key is loud and at 880 Hz
    const Buf in = sine(220.0, -50.0, 1.0), key = sine(880.0, -6.0, 1.0);
    Drive liveAm({}), keyAm({{kAmLive, 0.0}});
    const double aLive = liveAm.go(in, &key, kSrcAM).back(), aKey = keyAm.go(in, &key, kSrcAM).back();
    Drive livePt({}), keyPt({{kPtLive, 0.0}}), offPt({{kPtLive, 0.0}, {kPtOffset, -12.0}});
    const double pLive = livePt.go(in, &key, kSrcPT).back(), pKey = keyPt.go(in, &key, kSrcPT).back(), pOff = offPt.go(in, &key, kSrcPT).back();
    INFO("AM: live input (-50 dBFS) %.2f, side-chain (-6 dBFS) %.2f; PT: live (A3) %.3f (want -0.125), key (A5) %.3f (0.875), "
         "key + OFFSET -12 %.3f (0.375)", aLive, aKey, pLive, pKey, pOff);
    CHECK(aKey > aLive + 0.5);
    CHECK(std::fabs(pLive + 0.125) < 0.01);
    CHECK(std::fabs(pKey - 0.875) < 0.01);
    CHECK(std::fabs(pOff - 0.375) < 0.01);
    // AM ATTACK: a slow attack is still low 20 ms into a loud burst
    Buf burst = silence(0.5);
    for (int i = 4800; i < burst.frames(); ++i) burst.ch[0][static_cast<std::size_t>(i)] = burst.ch[1][static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(0.05 * i));
    Drive fast({{kAmAttack, 1.0}}), slow({{kAmAttack, 200.0}});
    const auto fv = fast.go(burst, nullptr, kSrcAM), sv = slow.go(burst, nullptr, kSrcAM);
    const std::size_t at = (4800 + 960) / 32;
    INFO("20 ms into a burst: AM with ATTACK 1 ms %.2f, ATTACK 200 ms %.2f", fv[at], sv[at]);
    CHECK(fv[at] > sv[at] + 0.05);
}

TEST(throatshift_mix_blends_dry_and_wet) {
    const Buf in = sine(440.0, -20.0, 1.0);
    // LINK +12 (an octave up with the throat moving along) so a plain sine keeps its level through the wet path
    const Buf o = run(info(), in, {{kLink, 12.0}, {kMix, 50.0}});
    const double dry = toneDb(o, 440.0, 24000), wet = toneDb(o, 880.0, 24000);
    INFO("LINK +12, MIX 50 %%: 440 Hz %.1f dB, 880 Hz %.1f dB (both about -26)", dry, wet);
    CHECK(std::fabs(dry - (-26.0)) < 1.0);
    CHECK(std::fabs(wet - (-26.0)) < 2.0);
}

TEST(throatshift_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-22s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
