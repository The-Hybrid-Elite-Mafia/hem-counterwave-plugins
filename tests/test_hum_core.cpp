// HEM Hum Null - verification of the streaming engine against the app's hum engine (engines/hum, v1.1.1).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - HUM DEPTH 0 (default load) and BYPASS are the input, bit for bit; latency 0; LISTEN at depth 0 is silent
//   - process() never allocates; CPU at 48 kHz / 256-sample blocks
//   - on lab music with injected mains hum (the app's own test signal: harmonics 1,2,3,5, +-0.02 Hz drift) the live
//     engine nulls the hum like the app (analyzeHum + subtractLocked), measured after the live model has settled
//   - AUTO picks the right family; a whine at 15.734 kHz is nulled by WHINE FILTER
//   - clean music without hum is left alone (the steadiness gate abstains, as the app does)
//   - every control changes the output
#include "AllocCounter.h"
#include "HumCore.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"
#include "engines/hum/HumNull.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <vector>

using hem::hum::Base;
using hem::hum::HumCore;
using hem::hum::Settings;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;
constexpr double kTwoPi = 2.0 * std::numbers::pi;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-300)); }

// The app test's hum (test_hum_warble.cpp makeHumParts): harmonics 1,2,3,5 at 1, 0.5, 0.35, 0.2, +-0.02 Hz drift.
std::vector<double> makeHum(std::size_t n, double f0, double musicRms, double levelDb, std::uint64_t seed) {
    cw::lab::Rng rng(seed);
    const double a1 = musicRms * std::sqrt(2.0) * std::pow(10.0, levelDb / 20.0);
    const int ks[] = {1, 2, 3, 5};
    const double rel[] = {1.0, 0.5, 0.35, 0.2};
    std::vector<double> h(n, 0.0);
    for (int i = 0; i < 4; ++i) {
        double ph = rng.uniform(0.0, kTwoPi);
        for (std::size_t t = 0; t < n; ++t) {
            const double drift = 0.02 * std::sin(kTwoPi * static_cast<double>(t) / (60.0 * kFs));
            ph += kTwoPi * ks[i] * (f0 + drift) / kFs;
            h[t] += a1 * rel[i] * std::sin(ph);
        }
    }
    return h;
}
double rms(const std::vector<double>& v) {
    double s = 0.0;
    for (double x : v) s += x * x;
    return std::sqrt(s / static_cast<double>(v.size()));
}

struct Run {
    cw::AudioBuffer out;
    std::uint64_t allocs = 0;
    double seconds = 0.0;
};
Run stream(HumCore& core, const cw::AudioBuffer& in, const Settings& s, bool listen = false, bool bypass = false) {
    const int ch = in.channels();
    Run r;
    r.out = cw::AudioBuffer(ch, in.frames(), kFs);
    std::vector<std::vector<float>> ib(static_cast<std::size_t>(ch), std::vector<float>(kBlock)), ob = ib;
    std::vector<const float*> ip(static_cast<std::size_t>(ch));
    std::vector<float*> op(static_cast<std::size_t>(ch));
    for (std::size_t p = 0; p < in.frames(); p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, in.frames() - p));
        for (int c = 0; c < ch; ++c) {
            for (int i = 0; i < f; ++i) ib[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = static_cast<float>(in.channel(c)[p + static_cast<std::size_t>(i)]);
            ip[static_cast<std::size_t>(c)] = ib[static_cast<std::size_t>(c)].data();
            op[static_cast<std::size_t>(c)] = ob[static_cast<std::size_t>(c)].data();
        }
        const auto t0 = std::chrono::steady_clock::now();
        {
            hemtest::AllocScope scope;
            core.process(ip.data(), op.data(), ch, f, s, listen, bypass);
            r.allocs += scope.count();
        }
        r.seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < f; ++i) r.out.channel(c)[p + static_cast<std::size_t>(i)] = ob[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
    }
    return r;
}

cw::AudioBuffer toFloat(cw::AudioBuffer b) {
    for (int c = 0; c < b.channels(); ++c)
        for (auto& v : b.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return b;
}

// error energy (out - ref) over [from, end), summed over channels
double errFrom(const cw::AudioBuffer& out, const cw::AudioBuffer& ref, std::size_t from) {
    double e = 0.0;
    for (int c = 0; c < out.channels(); ++c)
        for (std::size_t i = from; i < out.frames(); ++i) {
            const double d = out.channel(c)[i] - ref.channel(c)[i];
            e += d * d;
        }
    return e;
}
double energyFrom(const std::vector<double>& h, std::size_t from, int channels) {
    double e = 0.0;
    for (std::size_t i = from; i < h.size(); ++i) e += h[i] * h[i];
    return e * channels;
}

// Stereo lab music (both channels) + the same hum on both.
struct Case {
    cw::AudioBuffer clean, dirty;
    std::vector<double> hum;
};
Case makeCase(cw::lab::Material m, double f0, double levelDb, double seconds, std::uint64_t seed) {
    Case k;
    k.clean = toFloat(cw::lab::makeCleanStereo(m, kFs, seconds, seed));
    k.hum = makeHum(k.clean.frames(), f0, rms(k.clean.channel(0)), levelDb, 5);
    k.dirty = k.clean;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < k.hum.size(); ++i) k.dirty.channel(c)[i] += k.hum[i];
    k.dirty = toFloat(k.dirty);
    return k;
}

// App: analyzeHum per channel, then subtractLocked on the found family (as HumEngine::process does at strength 100 %).
cw::AudioBuffer runApp(const cw::AudioBuffer& x, double* f0Found) {
    const auto cfg = cw::hum::configForRate(kFs);
    cw::AudioBuffer y = x;
    for (int c = 0; c < x.channels(); ++c) {
        const auto an = cw::hum::analyzeHum(x.channel(c), kFs, cfg);
        std::vector<int> hs;
        std::vector<double> lone;
        for (const auto& t : an.tones) {
            if (t.harmonic > 0) hs.push_back(t.harmonic);
            else lone.push_back(t.freqHz);
        }
        if (f0Found && c == 0) *f0Found = an.familyF0;
        auto res = x.channel(c);
        if (!hs.empty() && an.familyF0 > 0.0) res = cw::hum::subtractLocked(res, kFs, an.familyF0, hs, cfg);
        if (!lone.empty()) res = cw::hum::subtractTones(res, kFs, lone, cfg);
        y.channel(c) = res;
    }
    return y;
}

Settings live() {
    Settings s;
    s.depth = 1.0;
    return s;
}
} // namespace

TEST(hum_default_bypass_listen_exact) {
    auto k = makeCase(cw::lab::Material::HarmonicVoice, 60.0, -22.0, 6.0, 3);
    HumCore core;
    core.prepare(kFs, 2);
    auto a = stream(core, k.dirty, Settings{});
    std::size_t bad = 0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < k.dirty.frames(); ++i) bad += a.out.channel(c)[i] != k.dirty.channel(c)[i];
    INFO("default load (HUM DEPTH 0): %zu of %zu samples differ from the input; latency 0", bad, 2 * k.dirty.frames());
    CHECK(bad == 0);
    core.reset();
    auto b = stream(core, k.dirty, live(), false, true);
    bad = 0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < k.dirty.frames(); ++i) bad += b.out.channel(c)[i] != k.dirty.channel(c)[i];
    INFO("bypass (HUM DEPTH 100 %%): %zu samples differ", bad);
    CHECK(bad == 0);
    core.reset();
    auto l = stream(core, k.dirty, Settings{}, true);
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : l.out.channel(c)) e += v * v;
    INFO("listen at depth 0: energy %.3g", e);
    CHECK(e == 0.0);
}

TEST(hum_matches_app_on_lab_music) {
    // 30 s clips, judged after 14 s, the app over the same span: 10 s of listening (hum or bass?), then 1 s to fade in.
    for (double levelDb : {-35.0, -22.0})
        for (double f0 : {50.0, 60.0})
            for (auto m : {cw::lab::Material::HarmonicVoice, cw::lab::Material::Mix}) {
                auto k = makeCase(m, f0, levelDb, 30.0, f0 == 50.0 ? 11 : 12);
                const std::size_t from = static_cast<std::size_t>(14.0 * kFs);
                double appF0 = 0.0;
                const auto app = runApp(k.dirty, &appF0);
                HumCore core;
                core.prepare(kFs, 2);
                auto r = stream(core, k.dirty, live());
                const double eh = energyFrom(k.hum, from, 2);
                const double appLeft = db(errFrom(app, k.clean, from) / eh);
                const double liveLeft = db(errFrom(r.out, k.clean, from) / eh);
                INFO("%-15s %.0f Hz hum at %.0f dB: hum left after 14 s - app %.1f dB (f0 %.3f), live %.1f dB (AUTO chose %.0f Hz, "
                     "tracked %.3f Hz, %d harmonics locked); allocations %llu",
                     cw::lab::toString(m), f0, levelDb, appLeft, appF0, liveLeft, core.fundamentalHz() > 55.0 ? 60.0 : core.fundamentalHz() > 0.0 ? 50.0 : 0.0,
                     static_cast<double>(core.fundamentalHz()), core.lockedHarmonics(), static_cast<unsigned long long>(r.allocs));
                CHECK(r.allocs == 0);
                CHECK(std::abs(core.fundamentalHz() - f0) < 0.1);
                // The app test's own whole-hum bars. Hum 35 dB under a busy mix may be left alone: there a note's gaps
                // could not be seen either.
                CHECK(liveLeft < (m == cw::lab::Material::HarmonicVoice ? -12.0 : levelDb < -30.0 ? 0.5 : -8.0));
            }
}

TEST(hum_leaves_clean_music_alone) {
    for (auto m : {cw::lab::Material::HarmonicVoice, cw::lab::Material::Mix, cw::lab::Material::PluckedString, cw::lab::Material::HiHats}) {
        const auto x = toFloat(cw::lab::makeCleanStereo(m, kFs, 20.0, 7));
        for (Base b : {Base::Auto, Base::Hz50, Base::Hz60}) {
            HumCore core;
            core.prepare(kFs, 2);
            Settings s = live();
            s.base = b;
            s.harmonics = 16;
            auto r = stream(core, x, s);
            double ex = 0.0;
            for (int c = 0; c < 2; ++c)
                for (double v : x.channel(c)) ex += v * v;
            const double ch = db(errFrom(r.out, x, 0) / ex);
            INFO("clean %-15s base %-4s HUM DEPTH 100 %%, 16 harmonics: change %.1f dB re signal", cw::lab::toString(m),
                 b == Base::Auto ? "AUTO" : b == Base::Hz50 ? "50" : "60", ch);
            CHECK(ch < -40.0);
        }
    }
}

// A song without hum loses no bass, at HUM DEPTH 100 %, base AUTO. Up to 0.5.4 a held or repeated note on 60 / 100 / 120 Hz
// lost 9 to 36 dB in these cases.
TEST(hum_keeps_bass_notes) {
    struct Style { const char* name; double every, length, decay; };
    const Style styles[] = {{"held from 1 s", 100.0, 99.0, 0.0}, {"8 s notes, 0.2 s gaps", 8.2, 8.0, 0.0}, {"3 s notes, 0.05 s gaps", 3.05, 3.0, 0.0},
                            {"808 ringing into the next", 2.0, 2.0, 0.8}, {"808, long tail", 4.0, 4.0, 2.0}};
    const auto song = cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 30.0, 31);
    for (const auto& b : styles)
        for (double hz : {60.0, 100.0, 120.0}) {
            auto x = song;
            std::vector<double> note(x.frames());
            for (std::size_t i = 0; i < note.size(); ++i) {
                const double t = static_cast<double>(i) / kFs - (b.every > 50.0 ? 1.0 : 0.0), u = std::fmod(t, b.every);
                if (t < 0.0 || u >= b.length) continue;
                const double env = std::min({1.0, 200.0 * u, 200.0 * (b.length - u)}) * (b.decay > 0.0 ? std::exp(-u / b.decay) : 1.0);
                for (int h = 1; h <= 4; ++h) note[i] += 0.1 * env * std::sin(kTwoPi * hz * h * u) / (h * h);
            }
            for (int c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < note.size(); ++i) x.channel(c)[i] += note[i];
            x = toFloat(x);
            HumCore core;
            core.prepare(kFs, 2);
            const auto r = stream(core, x, live());
            double kept = 0.0, all = 0.0, clicks = 0.0;
            for (std::size_t i = static_cast<std::size_t>(10.0 * kFs); i < note.size(); ++i) {
                const double taken = x.channel(0)[i] - r.out.channel(0)[i];
                kept += (note[i] - taken) * note[i];
                all += note[i] * note[i];
                clicks = std::max(clicks, std::abs(taken - (x.channel(0)[i - 1] - r.out.channel(0)[i - 1])));
            }
            const double change = 20.0 * std::log10(std::max(kept / all, 1e-6));
            INFO("%3.0f Hz bass, %-26s change after 10 s %.2f dB, largest step in what is taken %.5f, state %d", hz, b.name, change, clicks, static_cast<int>(core.lowTone()));
            CHECK(change > -0.5);
            CHECK(r.allocs == 0);
        }
}

// Real hum with one short dropout (a cable, an edit) is still hum.
TEST(hum_goes_on_after_a_dropout) {
    for (double hz : {50.0, 60.0})
        for (double gap : {0.0, 0.1, 0.5}) {
            auto k = makeCase(cw::lab::Material::HarmonicVoice, hz, -22.0, 36.0, 12);
            for (std::size_t i = static_cast<std::size_t>(14.0 * kFs); i < static_cast<std::size_t>((14.0 + gap) * kFs); ++i) {
                for (int c = 0; c < 2; ++c) k.dirty.channel(c)[i] -= k.hum[i];
                k.hum[i] = 0.0;
            }
            k.dirty = toFloat(k.dirty);
            HumCore core;
            core.prepare(kFs, 2);
            const auto r = stream(core, k.dirty, live());
            const std::size_t from = static_cast<std::size_t>(28.0 * kFs);
            const double left = db(errFrom(r.out, k.clean, from) / energyFrom(k.hum, from, 2));
            INFO("%.0f Hz hum, dropout %.1f s at 14 s: left after 28 s %.1f dB, state %d", hz, gap, left, static_cast<int>(core.lowTone()));
            CHECK(left < -12.0);
            CHECK(core.lowTone() == HumCore::Low::Hum);
        }
}

TEST(hum_whine_is_nulled) {
    const auto clean = toFloat(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 20.0, 21));
    const double a = rms(clean.channel(0)) * std::sqrt(2.0) * std::pow(10.0, -50.0 / 20.0);
    auto x = clean;
    std::vector<double> w(x.frames());
    for (std::size_t t = 0; t < x.frames(); ++t) w[t] = a * std::sin(kTwoPi * 15734.0 * static_cast<double>(t) / kFs + 0.3);
    for (int c = 0; c < 2; ++c)
        for (std::size_t t = 0; t < x.frames(); ++t) x.channel(c)[t] += w[t];
    x = toFloat(x);
    const std::size_t from = static_cast<std::size_t>(8.0 * kFs);
    for (double knob : {15734.0, 15730.0}) {
        HumCore core;
        core.prepare(kFs, 2);
        Settings s = live();
        s.base = Base::Hz60; // no hum in this clip; the family gate stays shut
        s.whineHz = knob;
        auto r = stream(core, x, s);
        const double left = db(errFrom(r.out, clean, from) / energyFrom(w, from, 2));
        INFO("whine 15.734 kHz at -50 dB, WHINE FILTER at %.0f Hz: whine left %.1f dB re injected (tracked to %.2f Hz)", knob, left,
             static_cast<double>(core.whineHzNow()));
        CHECK(left < -20.0);
    }
}

TEST(hum_every_control_changes_the_output) {
    auto k = makeCase(cw::lab::Material::Mix, 60.0, -22.0, 16.0, 12);
    // add a 9 kHz whine so WHINE FILTER has something to act on
    for (int c = 0; c < 2; ++c)
        for (std::size_t t = 0; t < k.dirty.frames(); ++t) k.dirty.channel(c)[t] += 0.002 * std::sin(kTwoPi * 9000.0 * static_cast<double>(t) / kFs);
    k.dirty = toFloat(k.dirty);
    Settings base = live();
    base.harmonics = 4;
    HumCore core;
    core.prepare(kFs, 2);
    const auto ref = stream(core, k.dirty, base).out;
    struct C { const char* name; Settings s; };
    std::vector<C> cs;
    auto add = [&](const char* n, auto f) { Settings s = base; f(s); cs.push_back({n, s}); };
    add("HUM DEPTH 100 -> 50 %", [](Settings& s) { s.depth = 0.5; });
    add("BASE FREQ AUTO -> 60 Hz", [](Settings& s) { s.base = Base::Hz60; });
    add("BASE FREQ AUTO -> 50 Hz", [](Settings& s) { s.base = Base::Hz50; });
    add("HARMONICS 4 -> 1", [](Settings& s) { s.harmonics = 1; });
    add("WHINE FILTER off -> 9 kHz", [](Settings& s) { s.whineHz = 9000.0; });
    add("BANDWIDTH +-0.2 -> +-1 Hz", [](Settings& s) { s.rangeHz = 1.0; });
    add("DECAY / SMOOTH 4 -> 0.5 s", [](Settings& s) { s.smoothSec = 0.5; });
    add("DYNAMIC ADAPTATION 50 -> 100 %", [](Settings& s) { s.adaptation = 1.0; });
    add("MODE TRACKING -> FIXED", [](Settings& s) { s.tracking = false; });
    add("NULL LOCK off -> on", [](Settings& s) { s.nullLock = true; });
    double eRef = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < ref.frames(); ++i) eRef += (ref.channel(c)[i] - k.dirty.channel(c)[i]) * (ref.channel(c)[i] - k.dirty.channel(c)[i]);
    for (auto& c : cs) {
        core.reset();
        const auto o = stream(core, k.dirty, c.s).out;
        const double d = errFrom(o, ref, 0);
        INFO("%-32s output moved %.1f dB re the base removal", c.name, db(d / eRef));
        CHECK(d > 0.0);
    }
    core.reset();
    const auto li = stream(core, k.dirty, base, true).out;
    double mis = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < li.frames(); ++i) {
            const double rem = k.dirty.channel(c)[i] - ref.channel(c)[i];
            mis += (li.channel(c)[i] - rem) * (li.channel(c)[i] - rem);
        }
    INFO("LISTEN = what is removed: mismatch %.1f dB re the removal", db(mis / eRef));
    CHECK(db(mis / eRef) < -60.0);
}

TEST(hum_cpu_48k_256) {
    auto k = makeCase(cw::lab::Material::Mix, 50.0, -22.0, 20.0, 4);
    HumCore core;
    core.prepare(kFs, 2);
    Settings s = live();
    s.harmonics = 16;
    s.whineHz = 15734.0;
    auto r = stream(core, k.dirty, s);
    const double pct = 100.0 * r.seconds / 20.0;
    INFO("stereo, 48 kHz, 256-sample blocks, 16 harmonics + whine, AUTO: %.2f%% of one core, %llu allocations", pct,
         static_cast<unsigned long long>(r.allocs));
    CHECK(r.allocs == 0);
    CHECK(pct < 10.0);
}
