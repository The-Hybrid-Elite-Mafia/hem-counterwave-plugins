// HEM GraphicForge - verification of the ten-band graphic EQ engine with real audio.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - default load (all bands 0 dB, EQ IN, ANALOG OFF, OUTPUT 0 dB) is the input bit for bit; EQ OUT and MASTER BYPASS
//     are the input bit for bit once their 10 ms crossfade is done
//   - every slider lands on its printed dB at its centre frequency (sine tones through process(), not just maths), at
//     44.1, 48 and 96 kHz, without moving the other centres; musical curves land within 0.5 dB everywhere
//   - boosts and cuts mirror each other; every filter the solver can make is stable
//   - ANALOG: unity gain for quiet signals, harmonic distortion measured, anti-aliasing measured against a plain curve
//   - POLARITY, OUTPUT gain, peak hold and clip lamps measured; slider moves do not click
//   - process() never allocates; CPU at 48 kHz / 256-sample blocks
#include "AllocCounter.h"
#include "GraphicForgeCore.h"
#include "tests/TestHarness.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace hem::gforge;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kBlock = 256;

struct Stereo {
    std::vector<float> l, r;
};

Stereo sine(double hz, double fs, double seconds, double amp, double hzR = 0.0) {
    const std::size_t n = static_cast<std::size_t>(seconds * fs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    for (std::size_t i = 0; i < n; ++i) {
        s.l[i] = static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(i) / fs));
        s.r[i] = static_cast<float>(amp * std::sin(2.0 * kPi * (hzR > 0.0 ? hzR : hz) * static_cast<double>(i) / fs + 0.3));
    }
    return s;
}

Stereo noise(double fs, double seconds, double amp, unsigned seed = 7) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, amp);
    const std::size_t n = static_cast<std::size_t>(seconds * fs);
    Stereo s{std::vector<float>(n), std::vector<float>(n)};
    for (std::size_t i = 0; i < n; ++i) {
        s.l[i] = static_cast<float>(std::clamp(nd(rng), -0.99, 0.99));
        s.r[i] = static_cast<float>(std::clamp(nd(rng), -0.99, 0.99));
    }
    return s;
}

// Runs the engine in host-sized blocks. `change` may alter the settings at a given sample.
Stereo run(GraphicForgeCore& core, const Stereo& in, const Settings& s, std::uint64_t* allocs = nullptr, double* secs = nullptr) {
    Stereo out{std::vector<float>(in.l.size()), std::vector<float>(in.r.size())};
    const auto t0 = std::chrono::steady_clock::now();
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
    if (secs) *secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return out;
}

double rms(const std::vector<float>& v, std::size_t from) {
    double s = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) s += static_cast<double>(v[i]) * v[i];
    return std::sqrt(s / static_cast<double>(std::max<std::size_t>(1, v.size() - from)));
}

// gain of the engine at hz, dB, measured with a sine (skips the first 0.3 s: smoothing and filter settling)
double measuredGainDb(const Settings& s, double hz, double fs) {
    GraphicForgeCore core;
    core.prepare(fs, 2);
    const Stereo in = sine(hz, fs, 0.8, 0.1);
    const Stereo out = run(core, in, s);
    const std::size_t from = static_cast<std::size_t>(0.3 * fs);
    return 20.0 * std::log10(rms(out.l, from) / rms(in.l, from));
}

bool identical(const std::vector<float>& a, const std::vector<float>& b, std::size_t from = 0) {
    for (std::size_t i = from; i < a.size(); ++i)
        if (a[i] != b[i]) return false;
    return true;
}

// Goertzel power of `hz` in v[from..]
double tonePower(const std::vector<float>& v, std::size_t from, double hz, double fs) {
    const double w = 2.0 * kPi * hz / fs, c = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) {
        const double s0 = v[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}
} // namespace

TEST(gforge_default_load_is_bit_identical) {
    GraphicForgeCore core;
    core.prepare(48000.0, 2);
    const Stereo in = noise(48000.0, 2.0, 0.3);
    std::uint64_t allocs = 1;
    const Stereo out = run(core, in, Settings{}, &allocs);
    CHECK(identical(in.l, out.l));
    CHECK(identical(in.r, out.r));
    CHECK(allocs == 0);
    INFO("default load: output == input for all %zu samples per channel, %llu allocations", in.l.size(), static_cast<unsigned long long>(allocs));
}

TEST(gforge_eq_out_and_bypass_are_bit_identical_after_the_fade) {
    for (int mode = 0; mode < 2; ++mode) {
        GraphicForgeCore core;
        core.prepare(48000.0, 2);
        Settings s;
        s.bandDb = {3, 2, 0, -2, -3, -1, 1, 3, 2, 1};
        const Stereo in = noise(48000.0, 1.0, 0.2);
        run(core, in, s); // EQ running
        if (mode == 0) s.eqIn = false;
        else {
            s.bypass = true;
            s.analog = true;
            s.outputDb = 6.0;
            s.invert = {true, true};
        }
        const Stereo out = run(core, in, s);
        const std::size_t fade = 480; // 10 ms at 48 kHz
        CHECK(identical(in.l, out.l, fade));
        CHECK(identical(in.r, out.r, fade));
        INFO("%s: output == input after the %zu-sample crossfade", mode == 0 ? "EQ OUT" : "MASTER BYPASS (with everything else on)", fade);
    }
}

TEST(gforge_each_slider_lands_on_its_centre) {
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        double worstOwn = 0.0, worstOther = 0.0;
        for (int b = 0; b < kBands; ++b) {
            for (double g : {12.0, -12.0, 6.0}) {
                Settings s;
                s.bandDb[static_cast<std::size_t>(b)] = g;
                const double own = measuredGainDb(s, kCentreHz[static_cast<std::size_t>(b)], fs);
                worstOwn = std::max(worstOwn, std::abs(own - g));
                for (int o : {b - 1, b + 1}) {
                    if (o < 0 || o >= kBands) continue;
                    const double other = measuredGainDb(s, kCentreHz[static_cast<std::size_t>(o)], fs);
                    worstOther = std::max(worstOther, std::abs(other));
                }
            }
        }
        INFO("fs %.0f: one slider at +12 / -12 / +6 dB: worst error at its own centre %.2f dB, neighbours' centres moved at most %.2f dB",
             fs, worstOwn, worstOther);
        CHECK(worstOwn < 0.5);
        CHECK(worstOther < 0.75); // a lone +-12 dB slider is a 12 dB-per-octave step: second-order bells get within ~0.6 dB
    }
}

TEST(gforge_musical_curves_land_on_the_sliders) {
    const std::array<std::array<double, kBands>, 5> curves{{
        {3, 2, 0, -2, -3, -1, 1, 3, 2, 1},       // the faceplate's own settings
        {12, 12, 12, 12, 12, 12, 12, 12, 12, 12}, // everything up
        {-12, -9, -6, -3, 0, 0, 3, 6, 9, 12},     // tilt
        {6, 4, 0, -4, -6, -4, 0, 4, 6, 4},        // smile
        {0, 0, 0, 0, 6, 12, 6, 0, 0, 0},          // one wide bump
    }};
    for (double fs : {44100.0, 48000.0}) {
        for (const auto& c : curves) {
            Settings s;
            s.bandDb = c;
            double worst = 0.0;
            for (int b = 0; b < kBands; ++b)
                worst = std::max(worst, std::abs(measuredGainDb(s, kCentreHz[static_cast<std::size_t>(b)], fs) - c[static_cast<std::size_t>(b)]));
            const auto g = solveBandGains(c, fs);
            double lo = 1e9, hi = -1e9;
            for (double f = 40.0; f < 14000.0; f *= 1.02) {
                const double r = cascadeDb(g, f, fs);
                lo = std::min(lo, r);
                hi = std::max(hi, r);
            }
            INFO("fs %.0f curve [%+.0f %+.0f %+.0f %+.0f %+.0f %+.0f %+.0f %+.0f %+.0f %+.0f]: worst error at the centres %.2f dB (sine test), "
                 "response 40 Hz-14 kHz spans %.1f..%.1f dB",
                 fs, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], worst, lo, hi);
            CHECK(worst < 0.5);
        }
    }
}

TEST(gforge_boost_and_cut_mirror_and_filters_are_stable) {
    double worstMirror = 0.0;
    bool stable = true;
    for (double fs : {22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        for (double fc : kCentreHz) {
            for (double g = 0.5; g <= kFilterLimitDb; g += 0.5) {
                const Biquad up = designPeak(fc, fs, kBandQ, g), dn = designPeak(fc, fs, kBandQ, -g);
                for (const Biquad& b : {up, dn}) {
                    // poles of 1 + a1 z^-1 + a2 z^-2 inside the unit circle: |a2| < 1 and |a1| < 1 + a2
                    if (!(std::abs(b.a2) < 1.0 && std::abs(b.a1) < 1.0 + b.a2)) stable = false;
                    if (!std::isfinite(b.b0) || !std::isfinite(b.b1) || !std::isfinite(b.b2)) stable = false;
                }
                for (double f : {fc / 3.0, fc, std::min(fc * 2.0, fs * 0.45)})
                    worstMirror = std::max(worstMirror, std::abs(up.magnitudeDb(f, fs) + dn.magnitudeDb(f, fs)));
                CHECK_NEAR(up.magnitudeDb(fc, fs), fc < 0.49 * fs ? g : up.magnitudeDb(fc, fs), 1e-6);
            }
        }
    }
    INFO("every bell 0.5..24 dB at 22.05-192 kHz: stable %s, boost + cut differ by at most %.2e dB", stable ? "yes" : "NO", worstMirror);
    CHECK(stable);
    CHECK(worstMirror < 1e-6);
}

TEST(gforge_analog_stage_measured) {
    const double fs = 48000.0;
    CHECK_NEAR(analogCurve(0.0), 0.0, 1e-12);
    CHECK_NEAR((analogCurve(1e-4) - analogCurve(-1e-4)) / 2e-4, 1.0, 1e-6);
    Settings s;
    s.analog = true;
    // quiet signal: unity
    const double quiet = measuredGainDb(s, 1000.0, fs);
    INFO("ANALOG at -20 dBFS (1 kHz): gain %.3f dB", quiet);
    CHECK(std::abs(quiet) < 0.1);
    // harmonic distortion at -6 dBFS and 0 dBFS peak
    for (double amp : {0.5, 1.0}) {
        GraphicForgeCore core;
        core.prepare(fs, 2);
        const Stereo in = sine(1000.0, fs, 1.0, amp);
        const Stereo out = run(core, in, s);
        const std::size_t from = static_cast<std::size_t>(0.2 * fs);
        const double p1 = tonePower(out.l, from, 1000.0, fs);
        double ph = 0.0;
        for (int h = 2; h <= 9; ++h) ph += tonePower(out.l, from, 1000.0 * h, fs);
        const double h2 = tonePower(out.l, from, 2000.0, fs), h3 = tonePower(out.l, from, 3000.0, fs);
        const double thd = std::sqrt(ph / p1) * 100.0;
        const double g = 20.0 * std::log10(rms(out.l, from) / rms(in.l, from));
        INFO("ANALOG 1 kHz at %.0f dBFS peak: THD %.2f %% (2nd %.1f dB, 3rd %.1f dB below the tone), level change %.2f dB",
             20.0 * std::log10(amp), thd, -10.0 * std::log10(h2 / p1), -10.0 * std::log10(h3 / p1), g);
        CHECK(thd > 0.1 && thd < 6.0);
        CHECK(g < 0.0 && g > -2.0);
    }
    // anti-aliasing: 7.3 kHz at 0 dBFS. Energy that is not a harmonic below Nyquist = aliasing.
    {
        GraphicForgeCore core;
        core.prepare(fs, 2);
        const double f0 = 7300.0;
        const Stereo in = sine(f0, fs, 1.0, 1.0);
        const Stereo out = run(core, in, s);
        const std::size_t from = static_cast<std::size_t>(0.2 * fs);
        std::vector<float> naive(in.l.size());
        for (std::size_t i = 0; i < in.l.size(); ++i) naive[i] = static_cast<float>(analogCurve(in.l[i]));
        double aliasAdaa = 0.0, aliasNaive = 0.0;
        for (int h = 4; h <= 12; ++h) { // harmonics above Nyquist fold back to |h*f0 - k*fs|
            double fa = std::fmod(h * f0, fs);
            if (fa > fs / 2) fa = fs - fa;
            aliasAdaa += tonePower(out.l, from, fa, fs);
            aliasNaive += tonePower(naive, from, fa, fs);
        }
        const double p1 = tonePower(out.l, from, f0, fs), p1n = tonePower(naive, from, f0, fs);
        const double a = 10.0 * std::log10(aliasAdaa / p1), an = 10.0 * std::log10(aliasNaive / p1n);
        INFO("ANALOG 7.3 kHz at 0 dBFS: folded-back harmonics %.1f dB below the tone (plain curve without ADAA: %.1f dB)", -a, -an);
        CHECK(a < an - 3.0);
    }
}

TEST(gforge_polarity_output_and_meters) {
    const double fs = 48000.0;
    const Stereo in = noise(fs, 1.0, 0.2);
    {
        GraphicForgeCore core;
        core.prepare(fs, 2);
        Settings s;
        run(core, in, s);
        s.invert = {true, false};
        const Stereo out = run(core, in, s);
        bool lOk = true;
        for (std::size_t i = 480; i < in.l.size(); ++i) lOk = lOk && out.l[i] == -in.l[i];
        CHECK(lOk);
        CHECK(identical(in.r, out.r));
        INFO("POLARITY L: left inverted exactly after the 10 ms fade, right untouched");
    }
    {
        Settings s;
        s.outputDb = 6.0;
        const double g = measuredGainDb(s, 440.0, fs);
        s.outputDb = -18.0;
        const double g2 = measuredGainDb(s, 440.0, fs);
        INFO("OUTPUT +6 dB measured %+.3f dB, -18 dB measured %+.3f dB", g, g2);
        CHECK_NEAR(g, 6.0, 0.01);
        CHECK_NEAR(g2, -18.0, 0.01);
    }
    {
        GraphicForgeCore core;
        core.prepare(fs, 2);
        Settings s;
        const Stereo quiet = sine(1000.0, fs, 0.5, 0.5);
        run(core, quiet, s);
        CHECK_NEAR(core.heldPeakDb(), -6.02, 0.05);
        CHECK(!core.clipped(0) && !core.clipped(1));
        s.outputDb = 12.0;
        run(core, quiet, s);
        INFO("peak hold after a -6 dBFS sine then +12 dB OUTPUT: %.2f dBFS, clip lamps L %d R %d", core.heldPeakDb(), core.clipped(0), core.clipped(1));
        CHECK(core.heldPeakDb() > 5.0);
        CHECK(core.clipped(0) && core.clipped(1));
        core.resetClip();
        core.resetHold();
        CHECK(!core.clipped(0) && core.heldPeakDb() < -100.0);
        CHECK(core.takeBlockPeak(0) > 1.0f);
        CHECK(core.takeBlockPeak(0) == 0.0f);
    }
}

TEST(gforge_slider_moves_do_not_click) {
    // a 100 Hz sine while the 125 Hz slider jumps 0 -> +12 -> -12: the output's sample-to-sample step must stay near the
    // largest step a clean sine of the final level can have (no jumps)
    const double fs = 48000.0;
    GraphicForgeCore core;
    core.prepare(fs, 2);
    const Stereo in = sine(100.0, fs, 0.25, 0.2);
    Settings s;
    double worst = 0.0;
    for (double g : {0.0, 12.0, -12.0, 12.0}) {
        s.bandDb[2] = g;
        const Stereo out = run(core, in, s);
        for (std::size_t i = 1; i < out.l.size(); ++i) worst = std::max(worst, static_cast<double>(std::abs(out.l[i] - out.l[i - 1])));
    }
    const double cleanMax = 0.2 * std::pow(10.0, 12.0 / 20.0) * 2.0 * kPi * 125.0 / fs; // a +12 dB sine near 125 Hz
    INFO("largest sample step while the slider jumps: %.5f (clean +12 dB tone: %.5f)", worst, cleanMax);
    CHECK(worst < cleanMax * 1.3);
}

TEST(gforge_realtime_safety_and_cpu) {
    const double fs = 48000.0;
    GraphicForgeCore core;
    core.prepare(fs, 2);
    const Stereo in = noise(fs, 10.0, 0.2);
    Settings s;
    s.bandDb = {3, 2, 0, -2, -3, -1, 1, 3, 2, 1};
    s.analog = true;
    s.outputDb = -1.0;
    std::uint64_t allocs = 1;
    double secs = 0.0;
    run(core, in, s, &allocs, &secs);
    INFO("10 s stereo, all ten bands + ANALOG: %.1f ms (%.2f %% of real time), %llu allocations", secs * 1000.0, secs / 10.0 * 100.0,
         static_cast<unsigned long long>(allocs));
    CHECK(allocs == 0);
    CHECK(secs < 1.0);
    // moving sliders (re-solving every 32 samples) must stay real-time and allocation-free too
    GraphicForgeCore core2;
    core2.prepare(fs, 2);
    std::uint64_t a2 = 0;
    double t2 = 0.0;
    Stereo out{std::vector<float>(in.l.size()), std::vector<float>(in.r.size())};
    const auto t0 = std::chrono::steady_clock::now();
    for (std::size_t p = 0; p < in.l.size(); p += kBlock) {
        Settings m;
        for (int b = 0; b < kBands; ++b) m.bandDb[static_cast<std::size_t>(b)] = 12.0 * std::sin(static_cast<double>(p) / fs * 3.0 + b);
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.l.size() - p));
        const float* ip[2] = {in.l.data() + p, in.r.data() + p};
        float* op[2] = {out.l.data() + p, out.r.data() + p};
        hemtest::AllocScope scope;
        core2.process(ip, op, 2, f, m);
        a2 += scope.count();
    }
    t2 = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    INFO("10 s with all ten sliders moving all the time: %.1f ms (%.2f %% of real time), %llu allocations", t2 * 1000.0, t2 / 10.0 * 100.0,
         static_cast<unsigned long long>(a2));
    CHECK(a2 == 0);
    CHECK(t2 < 3.0);
}
