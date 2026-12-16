// HEM BandCouncil - engine tests: neutral defaults (flat magnitude, bypass exact), the crossover adds back flat, each
// band compresses only its own range by 4:1 up to RANGE, GAIN, ATTACK / RELEASE, BYPASS / SOLO / LISTEN, DETECTOR
// FULL vs BAND, the FREE bells (static gain + dynamic cut), external side-chain, MASTER (threshold, range, knee,
// behavior, auto release), OUTPUT + clip lamps, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandCouncilEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::bandc;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.sidechain = true;
        p.makeEngine = [] { return std::make_unique<BandCouncilEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
std::unique_ptr<BandCouncilEngine> engine(const Settings& s) {
    auto e = std::make_unique<BandCouncilEngine>();
    const auto ps = params();
    for (int k = 0; k < kNumParams; ++k) e->setParam(k, ps[static_cast<std::size_t>(k)].def);
    for (const auto& [k, v] : s) e->setParam(k, v);
    e->prepare(48000.0, 512, 2);
    return e;
}
double gainAt(double f, const Settings& s, double db = -30.0) { return toneDb(run(info(), sine(f, db, 1.0), s), f, 24000) - db; }
Buf runSide(BandCouncilEngine& e, const Buf& in, const Buf& side) {
    Buf o = silence(static_cast<double>(in.frames()) / 48000.0);
    for (int p = 0; p < in.frames(); p += 256) {
        const int n = std::min(256, in.frames() - p);
        const float* ip[2] = {in.ch[0].data() + p, in.ch[1].data() + p};
        const float* sp[2] = {side.ch[0].data() + p, side.ch[1].data() + p};
        float* op[2] = {o.ch[0].data() + p, o.ch[1].data() + p};
        e.process(ip, op, 2, n, sp, 2);
    }
    return o;
}
} // namespace

TEST(bandcouncil_neutral_and_flat) {
    double worst = 0.0;
    for (double f : {30.0, 100.0, 200.0, 350.0, 500.0, 1000.0, 2000.0, 5000.0, 12000.0, 18000.0}) worst = std::max(worst, std::fabs(gainAt(f, {})));
    INFO("defaults: worst magnitude change 30 Hz - 18 kHz %.3f dB (the 4-way split adds back flat)", worst);
    CHECK(worst < 0.05);
    const Buf s = song();
    const Buf b = run(info(), s, {{bandParam(1, kThr), -40.0}, {kMThr, -30.0}, {kBypass, 1.0}});
    INFO("MASTER BYPASS: difference %.1f dB", diffDb(s, b, 0));
    CHECK(diffDb(s, b, 0) < -200.0);
    const double q = gainAt(500.0, {{kXQ, 2.0}});
    INFO("XOVER Q 2 at the 500 Hz crossover: %+.2f dB (Q opens an overlap)", q);
    CHECK(std::fabs(q) > 1.0);
}

TEST(bandcouncil_bands_compress_their_own_range) {
    // crossovers moved apart (100 / 800 / 6000 Hz) so each test tone sits in the middle of its band
    // BAND 3 (100-800 Hz) at threshold -40: a -10 dB 300 Hz tone is 30 dB over -> 22.5 dB, capped at RANGE 12
    const Settings X = {{kLowX, 100.0}, {kMidX, 800.0}, {kHighX, 6000.0}};
    const auto with = [&](Settings s) { s.insert(s.end(), X.begin(), X.end()); return s; };
    const Settings s3 = with({{bandParam(2, kThr), -40.0}});
    const double in3 = gainAt(300.0, s3, -10.0), out3 = gainAt(5000.0, s3, -10.0);
    INFO("BAND 3 thr -40 range 12: 300 Hz %+.2f dB, 5 kHz %+.2f dB", in3, out3);
    CHECK(std::fabs(in3 + 12.0) < 1.0);
    CHECK(std::fabs(out3) < 0.2);
    const double r6 = gainAt(300.0, with({{bandParam(2, kThr), -40.0}, {bandParam(2, kRange), 6.0}}), -10.0);
    const double ratio = gainAt(300.0, with({{bandParam(2, kThr), -18.0}, {bandParam(2, kRange), 24.0}}), -10.0);
    INFO("RANGE 6: %+.2f dB; thr -18 (8 dB over, 4:1 -> -6 dB): %+.2f dB", r6, ratio);
    CHECK(std::fabs(r6 + 6.0) < 0.5);
    CHECK(std::fabs(ratio + 6.0) < 1.2 /* peak detector ripples ~1 dB on a 300 Hz sine */);
    const double g = gainAt(2200.0, with({{bandParam(3, kGain), 6.0}}));
    const double byp = gainAt(300.0, with({{bandParam(2, kThr), -40.0}, {bandParam(2, kGain), 6.0}, {bandParam(2, kBandBypass), 1.0}}), -10.0);
    INFO("BAND 4 GAIN +6 at 2.2 kHz: %+.2f dB; BAND 3 BYPASS: %+.2f dB", g, byp);
    CHECK(std::fabs(g - 6.0) < 0.3);
    CHECK(std::fabs(byp) < 0.1);
    // DETECTOR FULL RANGE: a loud 60 Hz tone makes BAND 4 (2 kHz area) duck a quiet 3 kHz tone; BAND ONLY ignores it
    Buf mix = sine(60.0, -6.0, 1.0);
    const Buf t = sine(2200.0, -40.0, 1.0);
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < t.ch[0].size(); ++i) mix.ch[static_cast<std::size_t>(c)][i] += t.ch[0][i];
    const double full = toneDb(run(info(), mix, with({{bandParam(3, kThr), -30.0}, {bandParam(3, kDetector), kFullRange}})), 2200.0, 24000) + 40.0;
    const double own = toneDb(run(info(), mix, with({{bandParam(3, kThr), -30.0}, {bandParam(3, kDetector), kBandOnly}})), 2200.0, 24000) + 40.0;
    INFO("2.2 kHz under a loud 60 Hz: DETECTOR FULL %+.2f dB, BAND ONLY %+.2f dB", full, own);
    CHECK(full < -8.0);
    CHECK(std::fabs(own) < 0.3);
    // SOLO / LISTEN
    const double soloIn = gainAt(2200.0, with({{bandParam(3, kSolo), 1.0}})), soloOut = gainAt(100.0, with({{bandParam(3, kSolo), 1.0}}));
    INFO("BAND 4 SOLO: 2.2 kHz %+.2f dB, 100 Hz %+.1f dB", soloIn, soloOut);
    CHECK(std::fabs(soloIn) < 0.5);
    CHECK(soloOut < -40.0);
    const double lis = gainAt(100.0, with({{bandParam(3, kListen), 1.0}, {bandParam(3, kDetector), kFullRange}}));
    const double lisB = gainAt(100.0, with({{bandParam(3, kListen), 1.0}}));
    INFO("BAND 4 LISTEN at 100 Hz: FULL RANGE detector %+.2f dB, BAND ONLY %+.1f dB", lis, lisB);
    CHECK(std::fabs(lis) < 0.3);
    CHECK(lisB < -40.0);
}

TEST(bandcouncil_attack_release) {
    // a 300 Hz burst: fast attack catches it in 10 ms, slow attack (300 ms) has barely started
    const auto grAfter = [&](double attack, double ms) {
        auto e = engine({{bandParam(2, kThr), -40.0}, {bandParam(2, kAttack), attack}});
        run(info(), sine(300.0, -10.0, ms / 1000.0), {{bandParam(2, kThr), -40.0}, {bandParam(2, kAttack), attack}}, 64, e.get());
        return e->grDb(2);
    };
    const double fast = grAfter(1.0, 20.0), slow = grAfter(300.0, 20.0);
    INFO("GR after 20 ms: ATTACK 1 ms %.1f dB, 300 ms %.1f dB", fast, slow);
    CHECK(fast > 10.0);
    CHECK(slow < 2.0);
    const auto grRel = [&](double release) {
        const Settings s = {{bandParam(2, kThr), -40.0}, {bandParam(2, kRelease), release}};
        auto e = engine(s);
        run(info(), sine(300.0, -10.0, 0.5), s, 64, e.get());
        run(info(), silence(0.1), s, 64, e.get());
        return e->grDb(2);
    };
    INFO("GR 100 ms after the tone stops: RELEASE 20 ms %.2f, 1000 ms %.2f", grRel(20.0), grRel(1000.0));
    CHECK(grRel(20.0) < 0.5);
    CHECK(grRel(1000.0) > 8.0);
}

TEST(bandcouncil_free_bands) {
    const double st = gainAt(48.0, {{bandParam(0, kGain), 6.0}}, -40.0);
    const double dyn = gainAt(48.0, {{bandParam(0, kGain), 6.0}, {bandParam(0, kThr), -40.0}}, -10.0);
    const double f6 = gainAt(9000.0, {{bandParam(5, kFreq), 9000.0}, {bandParam(5, kGain), -6.0}, {bandParam(5, kQ), 2.0}});
    const double f6off = gainAt(3000.0, {{bandParam(5, kFreq), 9000.0}, {bandParam(5, kGain), -6.0}, {bandParam(5, kQ), 2.0}});
    INFO("FREE 1 GAIN +6 at 48 Hz: quiet %+.2f dB, loud over threshold -40 %+.2f dB (6 - 12 = -6); FREE 6 -6 at 9 kHz %+.2f, at 3 kHz %+.2f",
         st, dyn, f6, f6off);
    CHECK(std::fabs(st - 6.0) < 0.3);
    CHECK(std::fabs(dyn + 6.0) < 0.8);
    CHECK(std::fabs(f6 + 6.0) < 0.3);
    CHECK(std::fabs(f6off) < 0.5);
}

TEST(bandcouncil_external_sidechain) {
    // BAND 2 on EXT: a loud kick-like 60 Hz on the side-chain ducks the track's 60 Hz bass, INT does not (bass is quiet)
    const Buf bass = sine(60.0, -30.0, 1.0), kick = sine(60.0, -6.0, 1.0);
    auto ex = engine({{bandParam(1, kThr), -20.0}, {bandParam(1, kSc), kScExt}});
    const double e = toneDb(runSide(*ex, bass, kick), 60.0, 24000) + 30.0;
    auto in = engine({{bandParam(1, kThr), -20.0}});
    const double n = toneDb(runSide(*in, bass, kick), 60.0, 24000) + 30.0;
    auto f1 = engine({{bandParam(0, kThr), -20.0}, {bandParam(0, kSc), kScExt}, {bandParam(0, kFreq), 60.0}});
    const double fe = toneDb(runSide(*f1, bass, kick), 60.0, 24000) + 30.0;
    INFO("bass under an external kick: BAND 2 EXT %+.2f dB, INT %+.2f dB; FREE 1 EXT %+.2f dB", e, n, fe);
    CHECK(e < -8.0);
    CHECK(std::fabs(n) < 0.2);
    CHECK(fe < -6.0);
}

TEST(bandcouncil_master_output) {
    const double m = gainAt(1000.0, {{kMThr, -30.0}}, -10.0);
    const double mr = gainAt(1000.0, {{kMThr, -30.0}, {kMRange, 4.0}}, -10.0);
    const double mg = gainAt(1000.0, {{kMGain, 3.0}, {kOutput, -1.0}});
    INFO("MASTER thr -30 on a -10 dB tone: %+.2f dB (20 over, capped at 12); RANGE 4 %+.2f; GAIN +3 OUTPUT -1: %+.2f", m, mr, mg);
    CHECK(std::fabs(m + 12.0) < 0.6);
    CHECK(std::fabs(mr + 4.0) < 0.4);
    CHECK(std::fabs(mg - 2.0) < 0.05);
    // KNEE: just under the threshold SOFT (10 dB) already works a little, HARD not at all
    const double soft = gainAt(1000.0, {{kMThr, -13.0}, {kMRange, 24.0}}, -12.0), hard = gainAt(1000.0, {{kMThr, -13.0}, {kMRange, 24.0}, {kMKnee, kHardKnee}}, -12.0);
    INFO("SMOOTH reads a -12 dB peak sine at -15 dB RMS, 2 dB under threshold: SOFT %+.2f, HARD %+.2f dB", soft, hard);
    CHECK(std::fabs(soft - hard) > 0.2);
    // BEHAVIOR FAST (peak) reacts to a sine's peak, SMOOTH (RMS) reads 3 dB lower
    const double fast = gainAt(1000.0, {{kMThr, -30.0}, {kMRange, 24.0}, {kMBehavior, kFast}}, -10.0);
    const double smooth = gainAt(1000.0, {{kMThr, -30.0}, {kMRange, 24.0}}, -10.0);
    INFO("BEHAVIOR FAST %+.2f dB, SMOOTH %+.2f dB", fast, smooth);
    CHECK(fast < smooth - 1.0);
    // RELEASE MODE AUTO: after a short push it lets go faster than MANUAL; after a long one, slower
    const auto after = [&](int mode, double pushSec) {
        const Settings s = {{kMThr, -30.0}, {kMRelease, 300.0}, {kMRelMode, static_cast<double>(mode)}};
        auto e = engine(s);
        run(info(), sine(1000.0, -10.0, pushSec), s, 64, e.get());
        run(info(), silence(0.15), s, 64, e.get());
        return e->masterGr();
    };
    INFO("GR 150 ms after a 0.1 s push: AUTO %.2f, MANUAL %.2f; after a 3 s push: AUTO %.2f, MANUAL %.2f", after(kAutoRel, 0.1), after(kManualRel, 0.1),
         after(kAutoRel, 3.0), after(kManualRel, 3.0));
    CHECK(after(kAutoRel, 0.1) < after(kManualRel, 0.1));
    CHECK(after(kAutoRel, 3.0) > after(kManualRel, 3.0));
    // clip lamps latch until reset
    auto e = engine({{kOutput, 12.0}});
    run(info(), sine(1000.0, -6.0, 0.2), {{kOutput, 12.0}}, 256, e.get());
    hem::rack::Telemetry t;
    e->publish(t);
    const bool lit = t.get(kTClipL) > 0.5f;
    e->action(1);
    e->setParam(kOutput, 0.0);
    run(info(), sine(1000.0, -6.0, 0.2), {}, 256, e.get());
    e->publish(t);
    INFO("clip lamp: %d, after reset %d", lit, t.get(kTClipL) > 0.5f);
    CHECK(lit && t.get(kTClipL) < 0.5f);
}

TEST(bandcouncil_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-22s: peak %.2f dBFS (input %.2f), level %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
