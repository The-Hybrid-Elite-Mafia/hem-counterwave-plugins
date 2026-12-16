// HEM DepthMatrix - verification of the delay & reverb engine with real audio.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves (impulses, noise bursts, sines and drum-like hits through process(), measured on the output):
//   - WET / DRY 0 % and MASTER BYPASS give the input bit for bit
//   - echo times land on TIME 1 / TIME 2 / OFFSET / SYNC to the sample; feedback repeats decay by the set amount and
//     stay stable at 100 %; TRIGGER ECHO only repeats hits (AUTO) or what is played while MANUAL is held
//   - SLAPBACK tape speed changes the tone; ENSEMBLE width changes the stereo spread
//   - every reverb's measured decay time follows RT (and RT LOW / RT HIGH in their bands); 30 s / SIZE 2 stays stable
//   - the routing matrix, strip faders, HP / LP, EN, SOLO and MUTE do what they say
//   - the factory default does not clip on a loud mix; process() never allocates; CPU with everything running
#include "AllocCounter.h"
#include "DepthMatrixCore.h"
#include "DepthMatrixParams.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace hem::dmatrix;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;
constexpr double kPi = std::numbers::pi;

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(std::size_t n = 0) : l(n), r(n) {}
};

Stereo run(DepthMatrixCore& core, const Stereo& in, const Settings& s, std::uint64_t* allocs = nullptr) {
    Stereo out(in.l.size());
    std::uint64_t a = 0;
    for (std::size_t p = 0; p < in.l.size(); p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.l.size() - p));
        const float* ip[2] = {in.l.data() + p, in.r.data() + p};
        float* op[2] = {out.l.data() + p, out.r.data() + p};
        hemtest::AllocScope scope;
        core.process(ip, op, 2, f, s);
        a += scope.count();
    }
    if (allocs) *allocs = a;
    return out;
}

// only one source on: everything else EN off, sends off, wet 100 %, no modulation, no feedback
Settings solo(int strip) {
    Settings s;
    for (int k = 0; k < kStrips; ++k) s.strip[static_cast<std::size_t>(k)].enabled = (k == strip);
    for (auto& d : s.delay) {
        d.feedback = 0.0;
        d.modDepth = 0.0;
    }
    for (auto& row : s.send) row.fill(0.0);
    s.trigEnable = false;
    s.wet = 1.0;
    return s;
}

Stereo impulse(double seconds, double amp = 0.5) {
    Stereo s(static_cast<std::size_t>(seconds * kFs));
    s.l[0] = s.r[0] = static_cast<float>(amp);
    return s;
}

Stereo noise(double seconds, double amp, unsigned seed = 5) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, amp);
    Stereo s(static_cast<std::size_t>(seconds * kFs));
    for (std::size_t i = 0; i < s.l.size(); ++i) {
        s.l[i] = static_cast<float>(std::clamp(nd(rng), -0.99, 0.99));
        s.r[i] = static_cast<float>(std::clamp(nd(rng), -0.99, 0.99));
    }
    return s;
}

std::size_t argmaxAbs(const std::vector<float>& v, std::size_t from, std::size_t to) {
    std::size_t best = from;
    for (std::size_t i = from; i < std::min(to, v.size()); ++i)
        if (std::abs(v[i]) > std::abs(v[best])) best = i;
    return best;
}

double energy(const std::vector<float>& v, std::size_t from, std::size_t to) {
    double e = 0.0;
    for (std::size_t i = from; i < std::min(to, v.size()); ++i) e += static_cast<double>(v[i]) * v[i];
    return e;
}

// T30-style decay time from an impulse response: Schroeder backward integration, slope between -5 and -35 dB
double decayTime(const std::vector<double>& ir) {
    std::vector<double> edc(ir.size());
    double acc = 0.0;
    for (std::size_t i = ir.size(); i-- > 0;) {
        acc += ir[i] * ir[i];
        edc[i] = acc;
    }
    const double total = edc[0];
    double t5 = -1.0, t35 = -1.0;
    for (std::size_t i = 0; i < edc.size(); ++i) {
        const double db = 10.0 * std::log10(std::max(edc[i] / total, 1e-30));
        if (t5 < 0.0 && db <= -5.0) t5 = static_cast<double>(i) / kFs;
        if (t35 < 0.0 && db <= -35.0) {
            t35 = static_cast<double>(i) / kFs;
            break;
        }
    }
    if (t5 < 0.0 || t35 < 0.0) return -1.0;
    return (t35 - t5) * 60.0 / 30.0;
}

std::vector<double> bandpass(const std::vector<float>& x, double lo, double hi) {
    Biquad h1, h2, l1, l2;
    h1.highpass(lo, kFs);
    h2.highpass(lo, kFs);
    l1.lowpass(hi, kFs);
    l2.lowpass(hi, kFs);
    std::vector<double> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) y[i] = l2.run(l1.run(h2.run(h1.run(x[i]))));
    return y;
}
} // namespace

TEST(dm_wet0_and_bypass_are_the_input) {
    const Stereo x = noise(1.5, 0.2);
    {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s;
        s.wet = 0.0;
        const Stereo y = run(core, x, s);
        CHECK(y.l == x.l && y.r == x.r);
        INFO("WET / DRY 0 %% with every engine running: output == input, bit for bit (%d engines ran)", core.enginesRunLastBlock());
    }
    {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s;
        run(core, x, s);
        s.bypass = true;
        const Stereo y = run(core, x, s);
        bool same = true;
        for (std::size_t i = 480; i < x.l.size(); ++i) same = same && y.l[i] == x.l[i] && y.r[i] == x.r[i];
        CHECK(same);
        INFO("MASTER BYPASS: output == input after the 10 ms crossfade");
    }
}

TEST(dm_echo_times_land_on_the_sample) {
    struct Case { double t1, t2, off; bool sync; int div1, div2; double bpm; };
    for (const Case& c : {Case{375, 680, 0, false, 0, 0, 120}, Case{120, 1999, 20, false, 0, 0, 120}, Case{0, 0, 0, true, 11, 13, 120},
                          Case{0, 0, 0, true, 8, 10, 92}}) {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s = solo(0);
        s.send[0][4] = 1.0;
        auto& d = s.delay[0];
        d.time1Ms = c.t1;
        d.time2Ms = c.t2;
        d.offsetMs = c.off;
        d.sync = c.sync;
        d.div1 = c.div1;
        d.div2 = c.div2;
        s.tempoBpm = c.bpm;
        const Stereo y = run(core, impulse(2.3), s);
        const double eL = (delayTimeMs(d, 0, c.bpm) - 0.5 * c.off) * kFs / 1000.0, eR = (delayTimeMs(d, 1, c.bpm) + 0.5 * c.off) * kFs / 1000.0;
        const std::size_t pl = argmaxAbs(y.l, 10, y.l.size()), pr = argmaxAbs(y.r, 10, y.r.size());
        if (c.sync)
            INFO("SYNC %s / %s at %.0f BPM: left echo at %.2f ms (expected %.2f), right at %.2f ms (expected %.2f)", kDivisionNames[static_cast<std::size_t>(c.div1)],
                 kDivisionNames[static_cast<std::size_t>(c.div2)], c.bpm, pl * 1000.0 / kFs, eL * 1000.0 / kFs, pr * 1000.0 / kFs, eR * 1000.0 / kFs);
        else
            INFO("TIME 1 %.0f / TIME 2 %.0f ms, OFFSET %+.0f ms: left echo at %.2f ms (expected %.2f), right at %.2f ms (expected %.2f)", c.t1, c.t2, c.off,
                 pl * 1000.0 / kFs, eL * 1000.0 / kFs, pr * 1000.0 / kFs, eR * 1000.0 / kFs);
        CHECK(std::abs(static_cast<double>(pl) - eL) <= 1.5);
        CHECK(std::abs(static_cast<double>(pr) - eR) <= 1.5);
    }
}

TEST(dm_feedback_repeats_and_stability) {
    for (double fb : {0.3, 0.7}) {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s = solo(0);
        s.send[0][4] = 1.0;
        s.delay[0].time1Ms = s.delay[0].time2Ms = 200.0;
        s.delay[0].feedback = fb;
        const Stereo y = run(core, impulse(1.0), s);
        const std::size_t t = static_cast<std::size_t>(0.2 * kFs);
        const double e1 = energy(y.l, t - 200, t + 400), e2 = energy(y.l, 2 * t - 200, 2 * t + 400), e3 = energy(y.l, 3 * t - 200, 3 * t + 400);
        const double r12 = 10.0 * std::log10(e2 / e1), r23 = 10.0 * std::log10(e3 / e2);
        const double expect = 20.0 * std::log10(fb * 0.95);
        INFO("FEEDBACK %.0f %%: 2nd repeat %.1f dB under the 1st, 3rd %.1f dB under the 2nd (loop gain %.1f dB, plus tape tone)", fb * 100.0, -r12, -r23, -expect);
        CHECK(r12 < expect + 0.5 && r12 > expect - 4.0);
    }
    DepthMatrixCore core;
    core.prepare(kFs, 2);
    Settings s = solo(0);
    s.send[0][4] = 1.0;
    s.delay[0].feedback = 1.0;
    s.delay[0].modDepth = 1.0;
    const Stereo y = run(core, noise(20.0, 0.5), s);
    float pk = 0.0f;
    bool finite = true;
    for (float v : y.l) {
        finite = finite && std::isfinite(v);
        pk = std::max(pk, std::abs(v));
    }
    INFO("FEEDBACK 100 %% + full modulation on loud noise for 20 s: peak %.2f, finite %s (the soft saturation holds it)", pk, finite ? "yes" : "NO");
    CHECK(finite && pk < 4.0f);
}

TEST(dm_trigger_echo_auto_and_manual) {
    // a held tone (no transients after its start) versus drum-like hits every 0.5 s
    Stereo tone(static_cast<std::size_t>(3.0 * kFs)), hits(static_cast<std::size_t>(3.0 * kFs));
    for (std::size_t i = 0; i < tone.l.size(); ++i) {
        const double t = static_cast<double>(i) / kFs;
        const double env = std::min(1.0, t / 0.2); // slow fade-in: not a hit
        tone.l[i] = tone.r[i] = static_cast<float>(0.3 * env * std::sin(2.0 * kPi * 220.0 * t));
        const double ph = std::fmod(t, 0.5);
        hits.l[i] = hits.r[i] = static_cast<float>(0.6 * std::exp(-ph * 40.0) * std::sin(2.0 * kPi * 90.0 * ph));
    }
    const auto echoEnergy = [&](const Stereo& in, bool autoMode, bool manual) {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s = solo(1);
        s.send[1][4] = 1.0;
        s.trigEnable = true;
        s.trigAuto = autoMode;
        s.trigManual = manual;
        s.delay[1].time1Ms = s.delay[1].time2Ms = 250.0;
        const Stereo y = run(core, in, s);
        return 10.0 * std::log10(std::max(energy(y.l, static_cast<std::size_t>(1.0 * kFs), y.l.size()) / energy(in.l, static_cast<std::size_t>(1.0 * kFs), in.l.size()), 1e-20));
    };
    const double tAuto = echoEnergy(tone, true, false), hAuto = echoEnergy(hits, true, false);
    const double mOff = echoEnergy(tone, false, false), mOn = echoEnergy(tone, false, true);
    INFO("AUTO: echo level on a held tone %.1f dB, on drum hits %.1f dB (relative to the input)", tAuto, hAuto);
    INFO("MANUAL: tone with the trigger up %.1f dB, held down %.1f dB", mOff, mOn);
    CHECK(tAuto < -40.0);
    CHECK(hAuto > -10.0);
    CHECK(mOff < -100.0);
    CHECK(mOn > -3.0);
}

TEST(dm_slapback_tape_speed_and_ensemble_width) {
    const Stereo x = noise(0.05, 0.3);
    Stereo burst(static_cast<std::size_t>(0.6 * kFs));
    std::copy(x.l.begin(), x.l.end(), burst.l.begin());
    std::copy(x.r.begin(), x.r.end(), burst.r.begin());
    double hiLo[3] = {};
    for (int v = 0; v < 3; ++v) {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s = solo(2);
        s.send[2][4] = 1.0;
        s.vso = v;
        s.delay[2].time1Ms = 130.0;
        const Stereo y = run(core, burst, s);
        const auto hi = bandpass(y.l, 6000.0, 16000.0), lo = bandpass(y.l, 200.0, 2000.0);
        double eh = 0.0, el = 0.0;
        for (std::size_t i = 0; i < hi.size(); ++i) {
            eh += hi[i] * hi[i];
            el += lo[i] * lo[i];
        }
        hiLo[v] = 10.0 * std::log10(eh / el);
    }
    INFO("SLAPBACK highs vs mids of the echo: 7.5 IPS %.1f dB, 15 IPS %.1f dB, 30 IPS %.1f dB", hiLo[0], hiLo[1], hiLo[2]);
    CHECK(hiLo[0] < hiLo[1] - 2.0 && hiLo[1] < hiLo[2] - 2.0);
    double corr[2] = {};
    for (int w = 0; w < 2; ++w) {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s = solo(3);
        s.send[3][4] = 1.0;
        s.delay[3].modDepth = 0.6;
        s.delay[3].modRateHz = 0.8;
        s.ensembleWidth = w == 0 ? 0.0 : 1.0;
        Stereo mono = noise(2.0, 0.2);
        mono.r = mono.l;
        const Stereo y = run(core, mono, s);
        double lr = 0.0, ll = 0.0, rr = 0.0;
        for (std::size_t i = static_cast<std::size_t>(0.5 * kFs); i < y.l.size(); ++i) {
            lr += static_cast<double>(y.l[i]) * y.r[i];
            ll += static_cast<double>(y.l[i]) * y.l[i];
            rr += static_cast<double>(y.r[i]) * y.r[i];
        }
        corr[w] = lr / std::sqrt(ll * rr);
    }
    INFO("ENSEMBLE left/right correlation: NARROW %.2f, WIDE %.2f", corr[0], corr[1]);
    CHECK(corr[0] > 0.99 && corr[1] < 0.7);
}

TEST(dm_reverb_decay_follows_rt) {
    static const char* names[4] = {"PLATE", "ROOM", "HALL", "HUGE"};
    for (int r = 0; r < kReverbs; ++r) {
        for (double rt : {1.0, 3.0}) {
            DepthMatrixCore core;
            core.prepare(kFs, 2);
            Settings s = solo(kDelays + r);
            s.strip[0].enabled = true; // feed through the slapback-free dual echo at 1 ms, nothing to the output
            s.delay[0].time1Ms = s.delay[0].time2Ms = 1.0;
            s.send[0][static_cast<std::size_t>(r)] = 1.0;
            auto& rv = s.reverb[static_cast<std::size_t>(r)];
            rv.rt = rt;
            rv.rtLow = rt;
            rv.rtHigh = rt;
            rv.predelayMs = 0.0;
            const Stereo y = run(core, impulse(rt * 2.5 + 1.0), s);
            const auto mid = bandpass(y.l, 500.0, 2000.0);
            const double t = decayTime(mid);
            INFO("%s RT %.1f s: measured %.2f s (500 Hz-2 kHz band)", names[r], rt, t);
            CHECK(t > rt * 0.8 && t < rt * 1.2);
        }
        // three-band: RT LOW 0.5 s, RT 2 s, RT HIGH 1 s
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        Settings s = solo(kDelays + r);
        s.strip[0].enabled = true;
        s.delay[0].time1Ms = s.delay[0].time2Ms = 1.0;
        s.send[0][static_cast<std::size_t>(r)] = 1.0;
        auto& rv = s.reverb[static_cast<std::size_t>(r)];
        rv.rt = 2.0;
        rv.rtLow = 0.5;
        rv.rtHigh = 1.0;
        rv.predelayMs = 0.0;
        const Stereo y = run(core, impulse(6.0), s);
        const double tl = decayTime(bandpass(y.l, 40.0, 150.0)), tm = decayTime(bandpass(y.l, 700.0, 1500.0)), th = decayTime(bandpass(y.l, 7000.0, 12000.0));
        INFO("%s RT LOW 0.5 / RT 2.0 / RT HIGH 1.0 s: measured low %.2f, mid %.2f, high %.2f s", names[r], tl, tm, th);
        CHECK(tl > 0.35 && tl < 0.75);
        CHECK(tm > 1.6 && tm < 2.4);
        CHECK(th > 0.7 && th < 1.35);
    }
}

TEST(dm_reverb_extremes_stay_stable) {
    DepthMatrixCore core;
    core.prepare(kFs, 2);
    Settings s;
    for (auto& rv : s.reverb) {
        rv.rt = rv.rtLow = rv.rtHigh = kRtMax;
        rv.size = 2.0;
        rv.predelayMs = 500.0;
    }
    for (auto& row : s.send) row.fill(std::pow(10.0, 6.0 / 20.0));
    for (auto& d : s.delay) d.feedback = 1.0;
    const Stereo y = run(core, noise(15.0, 0.3), s);
    float pk = 0.0f;
    bool finite = true;
    for (std::size_t i = 0; i < y.l.size(); ++i) {
        finite = finite && std::isfinite(y.l[i]) && std::isfinite(y.r[i]);
        pk = std::max({pk, std::abs(y.l[i]), std::abs(y.r[i])});
    }
    INFO("every reverb at 20 s / SIZE 200 %% / PREDELAY 500 ms, every send +6 dB, every feedback 100 %%, 15 s of loud noise: finite %s, peak %.1f",
         finite ? "yes" : "NO", pk);
    CHECK(finite);
    CHECK(pk < 200.0f);
}

TEST(dm_matrix_faders_filters_en_solo_mute) {
    const Stereo x = noise(1.0, 0.2);
    const auto level = [&](const Settings& s, int* engines = nullptr, double lo = 0.0, double hi = 0.0) {
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        const Stereo y = run(core, x, s);
        if (engines) *engines = core.enginesRunLastBlock();
        if (lo > 0.0) {
            const auto b = bandpass(y.l, lo, hi);
            double e = 0.0;
            for (std::size_t i = static_cast<std::size_t>(0.5 * kFs); i < b.size(); ++i) e += b[i] * b[i];
            return 10.0 * std::log10(std::max(e, 1e-30));
        }
        return 10.0 * std::log10(std::max(energy(y.l, static_cast<std::size_t>(0.5 * kFs), y.l.size()), 1e-30));
    };
    Settings s = solo(0);
    s.strip[4].enabled = true; // plate on
    s.delay[0].time1Ms = s.delay[0].time2Ms = 50.0;
    const double none = level(s);
    s.send[0][0] = 1.0; // dual echo -> plate
    const double toPlate = level(s);
    s.send[0][0] = 0.0;
    s.send[0][4] = 1.0; // dual echo -> output
    const double toOut = level(s);
    s.strip[0].gain = std::pow(10.0, -12.0 / 20.0);
    const double fader12 = level(s);
    INFO("matrix: no sends %.1f dB, DUAL ECHO -> PLATE %.1f dB, DUAL ECHO -> OUTPUT %.1f dB, strip fader -12 dB -> %.1f dB (change %.2f)", none, toPlate,
         toOut, fader12, fader12 - toOut);
    CHECK(none < -200.0);
    CHECK(toPlate > -40.0);
    CHECK_NEAR(fader12 - toOut, -12.0, 0.05);
    s.strip[0].gain = 1.0;
    const double lowFlat = level(s, nullptr, 60.0, 250.0), highFlat = level(s, nullptr, 5000.0, 12000.0);
    s.strip[0].hpHz = 1000.0;
    const double hp = level(s, nullptr, 60.0, 250.0);
    s.strip[0].hpHz = 20.0;
    s.strip[0].lpHz = 1000.0;
    const double lp = level(s, nullptr, 5000.0, 12000.0);
    INFO("strip HP 1 kHz: 60-250 Hz band %.1f dB lower; LP 1 kHz: 5-12 kHz band %.1f dB lower", lowFlat - hp, highFlat - lp);
    CHECK(lowFlat - hp > 20.0 && highFlat - lp > 20.0);
    s.strip[0].lpHz = 20000.0;
    s.strip[0].mute = true;
    const double muted = level(s);
    s.strip[0].mute = false;
    s.strip[4].solo = true; // plate soloed: dual echo's direct path is silent
    const double soloed = level(s);
    s.strip[4].solo = false;
    int engines = 0;
    s.strip[4].enabled = false;
    level(s, &engines);
    INFO("MUTE: %.1f dB; SOLO on PLATE (nothing sent to it): %.1f dB; PLATE EN off: %d engine(s) running", muted, soloed, engines);
    CHECK(muted < -200.0 && soloed < -200.0);
    CHECK(engines == 1);
}

TEST(dm_default_does_not_clip_and_is_realtime) {
    // a loud mix-like signal (drum hits + noise at about -6 dBFS peak)
    Stereo x(static_cast<std::size_t>(10.0 * kFs));
    std::mt19937 rng(1);
    std::normal_distribution<double> nd(0.0, 0.05);
    for (std::size_t i = 0; i < x.l.size(); ++i) {
        const double t = static_cast<double>(i) / kFs, ph = std::fmod(t, 0.5);
        const double hit = 0.4 * std::exp(-ph * 30.0) * std::sin(2.0 * kPi * 70.0 * ph);
        x.l[i] = static_cast<float>(hit + nd(rng));
        x.r[i] = static_cast<float>(hit + nd(rng));
    }
    DepthMatrixCore core;
    core.prepare(kFs, 2);
    const auto defaults = defaultParams();
    const Settings s = settingsFromNorm(defaults.data(), 120.0); // the factory default (the faceplate as painted)
    std::uint64_t allocs = 1;
    const auto t0 = std::chrono::steady_clock::now();
    const Stereo y = run(core, x, s, &allocs);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    float pkIn = 0.0f, pkOut = 0.0f;
    for (std::size_t i = 0; i < x.l.size(); ++i) {
        pkIn = std::max(pkIn, std::abs(x.l[i]));
        pkOut = std::max({pkOut, std::abs(y.l[i]), std::abs(y.r[i])});
    }
    INFO("factory default on a %.1f dBFS mix: output peak %.1f dBFS; 10 s with all 8 engines: %.0f ms (%.1f %% of real time), %llu allocations",
         20.0 * std::log10(pkIn), 20.0 * std::log10(pkOut), secs * 1000.0, secs * 10.0, static_cast<unsigned long long>(allocs));
    CHECK(pkOut < 1.0f);
    CHECK(allocs == 0);
    CHECK(secs < 5.0);
}

TEST(dm_value_laws_match_the_printed_scales) {
    // fader marks: +12 +6 0 -6 -12 -24 -36 -48 (the mockup printed -24 twice and -28; fixed), bottom = silence
    double worst = 0.0;
    for (std::size_t k = 0; k < kFaderMarksDb.size(); ++k) {
        const double n = faderMarkPos(static_cast<int>(k));
        worst = std::max({worst, std::abs(faderDbFromNorm(n) - kFaderMarksDb[k]), std::abs(normFromFaderDb(kFaderMarksDb[k]) - n)});
    }
    INFO("fader: every printed mark maps both ways within %.2g dB; 0 dB sits at %.3f of the travel; bottom gain %.1f", worst, normFromFaderDb(0.0),
         faderGainFromNorm(0.0));
    CHECK(worst < 1e-9);
    CHECK(faderGainFromNorm(0.0) == 0.0);
    bool monotonic = true;
    for (int i = 1; i <= 1000; ++i) monotonic = monotonic && faderGainFromNorm(i / 1000.0) > faderGainFromNorm((i - 1) / 1000.0);
    CHECK(monotonic);
    // matrix knobs show the painted values
    const auto d = defaultParams();
    double sendErr = 0.0;
    for (int r = 0; r < kDelays; ++r)
        for (int c = 0; c < kSends; ++c)
            sendErr = std::max(sendErr, std::abs(sendDbFromNorm(d[matrixId(r, c)]) - kMatrixDefaultsDb[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)]));
    INFO("routing matrix defaults land on the 20 painted values within %.2g dB; fully left = OFF (gain %.0f)", sendErr, sendGainFromNorm(0.0));
    CHECK(sendErr < 1e-9 && sendGainFromNorm(0.0) == 0.0);
    // factory presets all produce finite, non-clipping settings on loud noise
    Stereo x = noise(4.0, 0.12); // a hot mix
    float pkIn = 0.0f;
    for (std::size_t k = 0; k < x.l.size(); ++k) pkIn = std::max({pkIn, std::abs(x.l[k]), std::abs(x.r[k])});
    for (int i = 0; i < kNumFactory; ++i) {
        std::array<double, kNumParams> p = defaultParams();
        const Snapshot snap = factorySnapshot(i);
        std::copy(snap.begin(), snap.end(), p.begin());
        DepthMatrixCore core;
        core.prepare(kFs, 2);
        const Stereo y = run(core, x, settingsFromNorm(p.data(), 120.0));
        float pk = 0.0f;
        for (std::size_t k = 0; k < y.l.size(); ++k) pk = std::max({pk, std::abs(y.l[k]), std::abs(y.r[k])});
        INFO("preset %-18s output peak %+.1f dBFS (input noise peaks at %+.1f dBFS)", kFactoryNames[static_cast<std::size_t>(i)], 20.0 * std::log10(pk),
             20.0 * std::log10(pkIn));
        CHECK(std::isfinite(pk) && pk < 1.0f);
    }
}
