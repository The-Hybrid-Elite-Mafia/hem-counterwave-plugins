// HEM Sibilance Zero - verification of the streaming engine against the app's shaped sibilance stage.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// Proves:
//   - the real-time FFT matches the kit FFT (cw::fft)
//   - default load (RANGE 0) and BYPASS are the input delayed by the reported latency, bit for bit; LISTEN is silent
//   - the reported latency is the real delay (impulse test)
//   - process() never allocates; CPU at 48 kHz / 256-sample blocks
//   - on the lab voice with injected sibilance it removes burst error like the app stage (CleanStages sibilanceGains,
//     run through cw::clean::runAutoChain with only stage 3 on), and leaves the rest of the voice alone
//   - hi-hats alone are not treated as sibilance
//   - every control changes the output
#include "AllocCounter.h"
#include "RtFft.h"
#include "SibilanceCore.h"
#include "tests/TestHarness.h"

#include "core/lab/DegradationLab.h"
#include "core/lab/SpectralDefects.h"
#include "core/numerics/Fft.h"
#include "engines/clean/AutoChain.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <memory>
#include <vector>

using hem::sib::Settings;
using hem::sib::SibilanceCore;

namespace {
constexpr double kFs = 48000.0;
constexpr int kBlock = 256;

double db(double r) { return 10.0 * std::log10(std::max(r, 1e-30)); }

struct RunResult {
    cw::AudioBuffer out;
    std::uint64_t allocs = 0;
    double seconds = 0.0;
};

// Streams a buffer through the engine in host-sized blocks (float I/O, like a host). The output is shifted back by
// the latency so it lines up with the input; the engine is fed latency extra samples of silence at the end.
RunResult runStream(SibilanceCore& core, const cw::AudioBuffer& in, const Settings& s, bool listen = false, bool bypass = false,
                    bool align = true) {
    const int ch = in.channels();
    const std::size_t D = align ? core.latencySamples() : 0;
    const std::size_t n = in.frames() + D;
    std::vector<std::vector<float>> ib(static_cast<std::size_t>(ch), std::vector<float>(kBlock)),
        ob(static_cast<std::size_t>(ch), std::vector<float>(kBlock));
    std::vector<const float*> ip(static_cast<std::size_t>(ch));
    std::vector<float*> op(static_cast<std::size_t>(ch));
    RunResult r;
    r.out = cw::AudioBuffer(ch, in.frames(), in.sampleRate());
    for (std::size_t p = 0; p < n; p += kBlock) {
        const int f = static_cast<int>(std::min<std::size_t>(kBlock, n - p));
        for (int c = 0; c < ch; ++c) {
            auto& b = ib[static_cast<std::size_t>(c)];
            for (int i = 0; i < f; ++i) {
                const std::size_t t = p + static_cast<std::size_t>(i);
                b[static_cast<std::size_t>(i)] = t < in.frames() ? static_cast<float>(in.channel(c)[t]) : 0.0f;
            }
            ip[static_cast<std::size_t>(c)] = b.data();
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
            for (int i = 0; i < f; ++i) {
                const std::size_t t = p + static_cast<std::size_t>(i);
                if (t >= D && t - D < in.frames()) r.out.channel(c)[t - D] = ob[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
            }
    }
    return r;
}

cw::AudioBuffer toFloat(const cw::AudioBuffer& b) {
    cw::AudioBuffer r = b;
    for (int c = 0; c < r.channels(); ++c)
        for (auto& v : r.channel(c)) v = static_cast<double>(static_cast<float>(v));
    return r;
}

cw::AudioBuffer diff(const cw::AudioBuffer& a, const cw::AudioBuffer& b) {
    cw::AudioBuffer d(a.channels(), a.frames(), a.sampleRate());
    for (int c = 0; c < a.channels(); ++c)
        for (std::size_t i = 0; i < a.frames(); ++i) d.channel(c)[i] = a.channel(c)[i] - b.channel(c)[i];
    return d;
}

// App: only stage 3 (sibilance), master strength 1 (so the largest cut is the preset's 6 dB), automatic back-off
// switched off so what we compare is the stage itself.
cw::AudioBuffer runApp(const cw::AudioBuffer& in, cw::clean::Preset p) {
    auto s = cw::clean::presetSettings(p);
    for (int k = 1; k <= 5; ++k) s.enableStage[k] = (k == 3);
    s.strength = 1.0;
    s.stageScale[1] = 1.0;
    s.vocalBodyLimitDb = 100.0;
    s.transientLimitDb = 100.0;
    cw::AudioBuffer out;
    auto r = cw::clean::runAutoChain(in, s, out);
    CHECK(r.has_value());
    return out;
}

struct Scores {
    double burstRedDb = 0.0;  // sibilance burst error before / after, inside the burst regions (positive = better)
    double outsideDb = 0.0;   // change outside the bursts, re the voice (more negative = less touched)
};
Scores score(const cw::AudioBuffer& voice, const cw::AudioBuffer& sib, const cw::AudioBuffer& dirty, const cw::AudioBuffer& out,
             const std::vector<std::pair<std::size_t, std::size_t>>& regions) {
    double eb = 0.0, ea = 0.0, oc = 0.0, orf = 0.0;
    std::vector<unsigned char> in(dirty.frames(), 0);
    for (auto [s, l] : regions)
        for (std::size_t i = s; i < s + l && i < in.size(); ++i) in[i] = 1;
    for (int c = 0; c < dirty.channels(); ++c)
        for (std::size_t i = 0; i < dirty.frames(); ++i) {
            if (in[i]) {
                eb += sib.channel(c)[i] * sib.channel(c)[i];
                const double r = out.channel(c)[i] - voice.channel(c)[i];
                ea += r * r;
            } else {
                const double d = out.channel(c)[i] - dirty.channel(c)[i];
                oc += d * d;
                orf += voice.channel(c)[i] * voice.channel(c)[i];
            }
        }
    return {db(eb / ea), db(oc / orf)};
}

Settings gentle() {
    Settings s;
    s.rangeDb = 6.0; // app Gentle: largest cut 6 dB, threshold 6 dB, ratio 0.5, shaped, phrase 2.4 / song 0.6 dB
    return s;
}
} // namespace

TEST(rt_fft_matches_kit_fft) {
    for (std::size_t n : {std::size_t{512}, std::size_t{2048}, std::size_t{4096}}) {
        hem::rt::RtFft f;
        f.prepare(n);
        std::vector<std::complex<double>> a(n), b;
        std::uint64_t s = 12345;
        for (auto& v : a) {
            s = s * 6364136223846793005ull + 1442695040888963407ull;
            v = {static_cast<double>(s >> 11) / 9007199254740992.0 - 0.5, 0.0};
        }
        b = a;
        auto ref = a;
        cw::fft::forward(ref);
        f.forward(b.data());
        double err = 0.0;
        for (std::size_t i = 0; i < n; ++i) err = std::max(err, std::abs(b[i] - ref[i]));
        f.inverse(b.data());
        double rt = 0.0;
        for (std::size_t i = 0; i < n; ++i) rt = std::max(rt, std::abs(b[i] - a[i]));
        INFO("N=%zu  max |rt - kit| = %.2e   round trip error %.2e", n, err, rt);
        CHECK(err < 1e-9);
        CHECK(rt < 1e-12);
    }
    const auto w = hem::rt::hannPeriodic(2048);
    const auto wk = cw::fft::hann(2048);
    double e = 0.0;
    for (std::size_t i = 0; i < w.size(); ++i) e = std::max(e, std::abs(w[i] - wk[i]));
    INFO("periodic Hann vs kit hann: max diff %.2e", e);
    CHECK(e < 1e-12);
}

TEST(sib_default_bypass_listen_exact) {
    auto voice = toFloat(cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 6.0, 7));
    auto sib = cw::lab::makeSibilance(voice, -6.0, 21, nullptr);
    auto dirty = voice;
    cw::lab::addInto(dirty, sib);
    dirty = toFloat(dirty);
    SibilanceCore core;
    core.prepare(kFs, 2, 6);
    INFO("FFT %zu, hop %zu, look-ahead %d frames, latency %zu samples (%.1f ms)", core.fftSize(), core.hop(), core.lookahead(),
         core.latencySamples(), 1000.0 * static_cast<double>(core.latencySamples()) / kFs);
    CHECK(core.latencySamples() == 2047u + 6u * 512u);
    Settings flat; // default load: RANGE 0
    auto a = runStream(core, dirty, flat);
    std::size_t bad = 0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < dirty.frames(); ++i) bad += a.out.channel(c)[i] != dirty.channel(c)[i];
    INFO("default load: %zu of %zu samples differ from the delayed input", bad, 2 * dirty.frames());
    CHECK(bad == 0);
    core.reset();
    auto b = runStream(core, dirty, gentle(), false, true);
    bad = 0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < dirty.frames(); ++i) bad += b.out.channel(c)[i] != dirty.channel(c)[i];
    INFO("bypass (with RANGE 6 dB set): %zu samples differ", bad);
    CHECK(bad == 0);
    core.reset();
    auto l = runStream(core, dirty, flat, true);
    double e = 0.0;
    for (int c = 0; c < 2; ++c)
        for (double v : l.out.channel(c)) e += v * v;
    INFO("listen at RANGE 0: energy %.3g", e);
    CHECK(e == 0.0);
}

TEST(sib_latency_is_the_real_delay) {
    for (int L : {1, 3, 6}) {
        SibilanceCore core;
        core.prepare(kFs, 1, L);
        cw::AudioBuffer imp(1, 20000, kFs);
        imp.channel(0)[1000] = 0.5;
        auto r = runStream(core, imp, gentle(), false, false, false);
        std::size_t at = 0;
        double mx = 0.0;
        for (std::size_t i = 0; i < r.out.frames(); ++i)
            if (std::abs(r.out.channel(0)[i]) > mx) { mx = std::abs(r.out.channel(0)[i]); at = i; }
        INFO("look-ahead %d: reported %zu samples, impulse came out %zu samples late", L, core.latencySamples(), at - 1000);
        CHECK(at - 1000 == core.latencySamples());
        CHECK(mx == 0.5);
    }
}

TEST(sib_matches_app_stage_on_lab_voice) {
    auto voice = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 8.0, 2026);
    std::vector<std::pair<std::size_t, std::size_t>> regions;
    auto sib = cw::lab::makeSibilance(voice, -6.0, 21, &regions);
    auto dirty = voice;
    cw::lab::addInto(dirty, sib);
    dirty = toFloat(dirty);
    const auto app = runApp(dirty, cw::clean::Preset::GentleClean);
    const auto sa = score(voice, sib, dirty, app, regions);
    SibilanceCore core;
    core.prepare(kFs, 2, 6);
    auto r = runStream(core, dirty, gentle());
    const auto sp = score(voice, sib, dirty, r.out, regions);
    // How close the two corrections are: removed(app) vs removed(plugin)
    const auto remA = diff(dirty, app), remP = diff(dirty, r.out);
    const double eA = cw::lab::bandEnergy(remA, 20.0, 24000.0), eP = cw::lab::bandEnergy(remP, 20.0, 24000.0);
    const double eD = cw::lab::bandEnergy(diff(remA, remP), 20.0, 24000.0);
    INFO("app  (Gentle, strength 1): burst error reduced %.2f dB, change outside bursts %.1f dB re voice", sa.burstRedDb, sa.outsideDb);
    INFO("live (RANGE 6, look-ahead 64 ms): burst error reduced %.2f dB, change outside bursts %.1f dB re voice", sp.burstRedDb,
         sp.outsideDb);
    INFO("removed signal: app %.1f dB, live %.1f dB, difference between them %.1f dB re the app's removal", db(eA), db(eP),
         db(eD / std::max(eA, 1e-30)));
    INFO("allocations in process(): %llu; frames cut %llu", static_cast<unsigned long long>(r.allocs),
         static_cast<unsigned long long>(core.framesCut()));
    CHECK(r.allocs == 0);
    CHECK(sp.burstRedDb > 0.3);              // same bar as the app's own Gentle test
    CHECK(sp.burstRedDb > sa.burstRedDb - 1.0); // within 1 dB of the app (or better)
    CHECK(sp.outsideDb < -30.0);
    // Deep-like settings (app Deep: threshold 5, ratio 0.35, max 5 dB, burst credit 2 dB). The live port has no burst
    // credit; report it next to the app so the gap is visible.
    const auto appDeep = runApp(dirty, cw::clean::Preset::DeepClean);
    const auto sd = score(voice, sib, dirty, appDeep, regions);
    Settings deep = gentle();
    deep.thresholdDb = 5.0;
    deep.ratio = 0.35;
    deep.rangeDb = 5.0;
    deep.burstCreditDb = 2.0;
    core.reset();
    auto rd = runStream(core, dirty, deep);
    const auto spd = score(voice, sib, dirty, rd.out, regions);
    INFO("app  Deep: burst %.2f dB, outside %.1f dB | live Deep settings (credit 2 dB): burst %.2f dB, outside %.1f dB", sd.burstRedDb,
         sd.outsideDb, spd.burstRedDb, spd.outsideDb);
    CHECK(spd.outsideDb < -30.0);
    CHECK(spd.burstRedDb > sd.burstRedDb - 1.0);
    core.reset();
    Settings off = gentle();
    off.budget = false;
    auto ro = runStream(core, dirty, off);
    const auto so = score(voice, sib, dirty, ro.out, regions);
    INFO("live, AUTO budget off: burst %.2f dB, outside %.1f dB", so.burstRedDb, so.outsideDb);
    CHECK(so.burstRedDb >= sp.burstRedDb - 0.05);
}

TEST(sib_spares_hihats_and_clean_material) {
    for (auto m : {cw::lab::Material::HiHats, cw::lab::Material::PluckedString, cw::lab::Material::HarmonicVoice, cw::lab::Material::Mix}) {
        auto x = toFloat(cw::lab::makeCleanStereo(m, kFs, 8.0, 2026));
        SibilanceCore core;
        core.prepare(kFs, 2, 6);
        Settings s = gentle();
        s.rangeDb = 15.0;
        s.budget = false;
        auto r = runStream(core, x, s);
        const double ch = db(cw::lab::bandEnergy(diff(r.out, x), 20.0, 20000.0) / cw::lab::bandEnergy(x, 20.0, 20000.0));
        const auto app = runApp(x, cw::clean::Preset::DeepClean);
        const double cha = db(cw::lab::bandEnergy(diff(app, x), 20.0, 20000.0) / cw::lab::bandEnergy(x, 20.0, 20000.0));
        INFO("clean %-15s RANGE 15 dB, AUTO off: change %.1f dB re signal (app Deep %.1f dB)", cw::lab::toString(m), ch, cha);
        CHECK(ch < -40.0);
    }
}

TEST(sib_every_control_changes_the_output) {
    auto voice = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 8.0, 2026);
    auto sib = cw::lab::makeSibilance(voice, -6.0, 21, nullptr);
    auto dirty = voice;
    cw::lab::addInto(dirty, sib);
    dirty = toFloat(dirty);
    SibilanceCore core;
    core.prepare(kFs, 2, 6);
    Settings base = gentle();
    base.budget = false; // so the budget does not hide the other controls
    const auto ref = runStream(core, dirty, base).out;
    const double eRef = cw::lab::bandEnergy(diff(dirty, ref), 20.0, 24000.0);
    INFO("base: removed %.1f dB re input", db(eRef / cw::lab::bandEnergy(dirty, 20.0, 24000.0)));
    CHECK(eRef > 0.0);
    struct Case {
        const char* name;
        Settings s;
    };
    std::vector<Case> cases;
    auto add = [&](const char* nm, auto f) {
        Settings s = base;
        f(s);
        cases.push_back({nm, s});
    };
    add("THRESHOLD 6 -> 2 dB", [](Settings& s) { s.thresholdDb = 2.0; });
    add("RANGE 6 -> 12 dB", [](Settings& s) { s.rangeDb = 12.0; });
    add("FREQUENCY 4.5 -> 7 kHz", [](Settings& s) { s.freqLoHz = 7000.0; });
    add("SHAPE narrow -> shelf", [](Settings& s) { s.shape = 1.0; });
    add("SPEED release 0.8 -> 0.95", [](Settings& s) { s.release = 0.95; });
    add("AUTO budget off -> on", [](Settings& s) { s.budget = true; });
    add("AUTO on, BUDGET LIMIT 2.4 -> 0.5 dB", [](Settings& s) { s.budget = true; s.phraseLimitDb = 0.5; s.songLimitDb = 0.125; });
    for (auto& c : cases) {
        core.reset();
        const auto o = runStream(core, dirty, c.s).out;
        const double d = cw::lab::bandEnergy(diff(o, ref), 20.0, 24000.0);
        const double e = cw::lab::bandEnergy(diff(dirty, o), 20.0, 24000.0);
        INFO("%-36s output moved %.1f dB re base removal; removal now %+.2f dB vs base", c.name, db(d / eRef), db(e / eRef));
        CHECK(d > 0.0);
    }
    // VOICE GATE: sibilant bursts over a steady noise floor (no voice: nothing harmonic at 150-1000 Hz) are left alone
    // while the gate is on.
    {
        auto bare = sib;
        std::uint64_t st = 777;
        for (int c = 0; c < 2; ++c)
            for (auto& v : bare.channel(c)) {
                st = st * 6364136223846793005ull + 1442695040888963407ull;
                v += 0.02 * (static_cast<double>(st >> 11) / 9007199254740992.0 - 0.5);
            }
        bare = toFloat(bare);
        core.reset();
        const auto on = runStream(core, bare, base).out;
        Settings g = base;
        g.voiceGate = false;
        core.reset();
        const auto off = runStream(core, bare, g).out;
        const double eOn = cw::lab::bandEnergy(diff(bare, on), 20.0, 24000.0), eOff = cw::lab::bandEnergy(diff(bare, off), 20.0, 24000.0);
        const double eIn = cw::lab::bandEnergy(bare, 20.0, 24000.0);
        INFO("%-36s bursts with no voice: removed %.1f dB (gate on) vs %.1f dB (gate off) re input", "VOICE GATE on -> off", db(eOn / eIn),
             db(eOff / eIn));
        CHECK(eOff > eOn);
    }
    // BURST CREDIT (app Deep: 2 dB) lets the budget go further where the band is full of bursts.
    {
        Settings c = base;
        c.budget = true;
        core.reset();
        const auto o0 = runStream(core, dirty, c).out;
        c.burstCreditDb = 2.0;
        core.reset();
        const auto o2 = runStream(core, dirty, c).out;
        const double e0 = cw::lab::bandEnergy(diff(dirty, o0), 20.0, 24000.0), e2 = cw::lab::bandEnergy(diff(dirty, o2), 20.0, 24000.0);
        INFO("%-36s removal %+.2f dB vs credit 0", "AUTO on, BURST CREDIT 0 -> 2 dB", db(e2 / e0));
        CHECK(e2 > e0);
    }
    // LISTEN: the removed signal only, which must equal input - output exactly (up to float rounding of the sum).
    core.reset();
    const auto li = runStream(core, dirty, base, true).out;
    double err = 0.0, ref2 = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < dirty.frames(); ++i) {
            const double rem = dirty.channel(c)[i] - ref.channel(c)[i];
            err += (li.channel(c)[i] - rem) * (li.channel(c)[i] - rem);
            ref2 += rem * rem;
        }
    INFO("LISTEN = what is removed: mismatch %.1f dB re the removal", db(err / ref2));
    CHECK(db(err / ref2) < -60.0);
}

TEST(sib_cpu_48k_256) {
    auto voice = cw::lab::makeCleanStereo(cw::lab::Material::HarmonicVoice, kFs, 20.0, 99);
    auto sib = cw::lab::makeSibilance(voice, -6.0, 5, nullptr);
    cw::lab::addInto(voice, sib);
    SibilanceCore core;
    core.prepare(kFs, 2, 6);
    auto r = runStream(core, voice, gentle());
    const double pct = 100.0 * r.seconds / (static_cast<double>(voice.frames()) / kFs);
    INFO("stereo, 48 kHz, 256-sample blocks, RANGE 6 dB: %.2f%% of one core (real time), %llu allocations", pct,
         static_cast<unsigned long long>(r.allocs));
    CHECK(r.allocs == 0);
    CHECK(pct < 25.0);
}
