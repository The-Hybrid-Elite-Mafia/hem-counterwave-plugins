// HEM AirEmber - engine tests: neutral defaults / bypass, excitation adds harmonics above the corner only, each ROUTING
// MODE's corner and character, EFFECT ONLY, noise / hum levels, the clip lamp + reset, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AirEmberEngine.h"
#include "RackTestUtil.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::airember;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<AirEmberEngine>(); };
        return p;
    }();
    return i;
}
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
} // namespace

TEST(airember_defaults_and_bypass) {
    const Buf s = song();
    const Buf o = run(info(), s, {}), b = run(info(), s, {{kAmount, 10.0}, {kNoiseOn, 1.0}, {kNoiseLevel, 10.0}, {kBypass, 1.0}});
    INFO("defaults: difference %.1f dB; MASTER BYPASS with everything up %.1f dB", diffDb(s, o, 0), diffDb(s, b, 0));
    CHECK(diffDb(s, o, 0) < -200.0);
    CHECK(diffDb(s, b, 0) < -200.0);
    const Buf g = run(info(), sine(1000.0, -20.0, 0.5), {{kInput, 6.0}, {kOutput, -3.0}});
    INFO("INPUT +6, OUTPUT -3: %+.2f dB", toneDb(g, 1000.0, 12000) + 20.0);
    CHECK(std::fabs(toneDb(g, 1000.0, 12000) + 20.0 - 3.0) < 0.05);
}

TEST(airember_excitation_and_modes) {
    // a 4 kHz tone (above the TONE PASS corner) grows harmonics; a 200 Hz tone is left alone
    const Buf hi = run(info(), sine(4000.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kTonePass}});
    const Buf lo = run(info(), sine(200.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kTonePass}});
    const Buf hi0 = run(info(), sine(4000.0, -12.0, 0.5), {});
    INFO("TONE PASS 10: 4 kHz %+.2f dB, 2nd (8k) %.1f dB (was %.1f), 3rd (12k) %.1f dB; 200 Hz %+.3f dB", toneDb(hi, 4000.0, 12000) + 12.0,
         toneDb(hi, 8000.0, 12000), toneDb(hi0, 8000.0, 12000), toneDb(hi, 12000.0, 12000), toneDb(lo, 200.0, 12000) + 12.0);
    CHECK(toneDb(hi, 4000.0, 12000) + 12.0 > -0.5 && toneDb(hi, 4000.0, 12000) + 12.0 < 4.0); // some presence lift, never a dip
    CHECK(toneDb(hi, 8000.0, 12000) > -40.0);
    CHECK(toneDb(hi, 12000.0, 12000) > -50.0);
    CHECK(std::fabs(toneDb(lo, 200.0, 12000) + 12.0) < 0.1);
    // BLEND A reaches down to a 2 kHz tone and makes mostly EVEN harmonics; BLEND B leaves 2 kHz alone, ODD ones
    const Buf a2 = run(info(), sine(2000.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kBlendA}});
    const Buf b2 = run(info(), sine(2000.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kBlendB}});
    INFO("2 kHz tone: BLEND A 2nd %.1f, 3rd %.1f dB; BLEND B 2nd %.1f, 3rd %.1f dB", toneDb(a2, 4000.0, 12000), toneDb(a2, 6000.0, 12000),
         toneDb(b2, 4000.0, 12000), toneDb(b2, 6000.0, 12000));
    CHECK(toneDb(a2, 4000.0, 12000) > -40.0);
    CHECK(toneDb(a2, 4000.0, 12000) > toneDb(a2, 6000.0, 12000));
    CHECK(toneDb(b2, 6000.0, 12000) < toneDb(a2, 4000.0, 12000) - 10.0);
    const Buf b6 = run(info(), sine(6000.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kBlendB}});
    INFO("6 kHz in BLEND B: 2nd %.1f dB, 3rd %.1f dB", toneDb(b6, 12000.0, 12000), toneDb(b6, 18000.0, 12000));
    CHECK(toneDb(b6, 18000.0, 12000) > toneDb(b6, 12000.0, 12000) + 20.0);
    // EFFECT ONLY: the 200 Hz dry part is gone, only the excitation is left
    const Buf fx = run(info(), sine(200.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kEffectOnly}});
    INFO("EFFECT ONLY on a 200 Hz tone: %.1f dB", toneDb(fx, 200.0, 12000));
    CHECK(toneDb(fx, 200.0, 12000) < -60.0);
    // AMOUNT scales the excitation
    const Buf h5 = run(info(), sine(4000.0, -12.0, 0.5), {{kAmount, 5.0}, {kRouting, kEffectOnly}});
    const Buf h10 = run(info(), sine(4000.0, -12.0, 0.5), {{kAmount, 10.0}, {kRouting, kEffectOnly}});
    INFO("EFFECT ONLY at 4 kHz: AMOUNT 5 %.2f dB, 10 %.2f dB", toneDb(h5, 4000.0, 12000), toneDb(h10, 4000.0, 12000));
    CHECK(std::fabs(toneDb(h10, 4000.0, 12000) - toneDb(h5, 4000.0, 12000) - 6.02) < 0.2);
}

TEST(airember_noise_hum_clip) {
    const Buf z = silence(1.0);
    const double n10 = rmsDb(run(info(), z, {{kNoiseOn, 1.0}, {kNoiseLevel, 10.0}}), 4800);
    const double n5 = rmsDb(run(info(), z, {{kNoiseOn, 1.0}, {kNoiseLevel, 5.0}}), 4800);
    const double nOff = rmsDb(run(info(), z, {{kNoiseLevel, 10.0}}), 4800);
    const Buf h = run(info(), z, {{kHum, kHum60}, {kNoiseLevel, 10.0}});
    const Buf h50 = run(info(), z, {{kHum, kHum50}, {kNoiseLevel, 10.0}});
    INFO("hiss: LEVEL 10 %.1f dB rms, LEVEL 5 %.1f, NOISE off %.1f; HUM 60: 60 Hz %.1f dB, 180 Hz %.1f; HUM 50: 50 Hz %.1f dB", n10, n5, nOff,
         toneDb(h, 60.0, 4800), toneDb(h, 180.0, 4800), toneDb(h50, 50.0, 4800));
    CHECK(n10 > -46.0 && n10 < -36.0);
    CHECK(std::fabs(n10 - n5 - 20.0) < 1.0);
    CHECK(nOff < -200.0);
    CHECK(std::fabs(toneDb(h, 60.0, 4800) + 46.0) < 0.5);
    CHECK(toneDb(h, 180.0, 4800) < toneDb(h, 60.0, 4800) - 5.0);
    CHECK(std::fabs(toneDb(h50, 50.0, 4800) + 46.0) < 0.5);
    // the clip lamp latches until CLIP RESET
    AirEmberEngine e;
    const auto ps = params();
    for (int k = 0; k < kNumParams; ++k) e.setParam(k, ps[static_cast<std::size_t>(k)].def);
    e.setParam(kOutput, 12.0);
    e.prepare(48000.0, 512, 2);
    run(info(), sine(1000.0, -6.0, 0.2), {{kOutput, 12.0}}, 256, &e);
    const bool lit = e.clipped();
    e.setParam(kOutput, 0.0);
    run(info(), sine(1000.0, -6.0, 0.2), {}, 256, &e);
    const bool still = e.clipped();
    e.action(1);
    run(info(), sine(1000.0, -6.0, 0.2), {}, 256, &e);
    INFO("clip lamp: lit %d, stays lit %d, after reset %d", lit, still, e.clipped());
    CHECK(lit && still && !e.clipped());
}

TEST(airember_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-20s: peak %.2f dBFS (input %.2f), level %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
