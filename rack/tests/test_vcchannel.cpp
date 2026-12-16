// HEM VoiceCircuit Vocal Channel - engine tests: defaults / BYPASS = the input, ACTIVE mutes, the gate, compressor +
// GAIN, de-esser THRESHOLD / RANGE, every tone knob at its frequency, saturation level + MIX, AIR, PITCH / FORMANT /
// LINK, KEY / SCALE correction (+ REFERENCE, RANGE), DEPTH, WIDTH, each FX type, presets on a real song.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "RackTestUtil.h"
#include "VcChannelEngine.h"
#include "tests/TestHarness.h"

#include <cmath>

using namespace hem;
using namespace hem::vcch;
using namespace hem::rtest;

namespace {
using Settings = std::vector<std::pair<int, double>>;
const rack::PluginInfo& info() {
    static rack::PluginInfo i = [] {
        rack::PluginInfo p;
        p.params = params();
        p.presets = presets();
        p.makeEngine = [] { return std::make_unique<VcChannelEngine>(); };
        return p;
    }();
    return i;
}
constexpr int L = VcChannelEngine::kLatency;
Buf song() { return loop(readWav(dataPath("real_suno/fyi_drum_hit_118.4-119.6s.wav")), 3.0); }
double gainAt(double f, const Settings& s) { return toneDb(run(info(), sine(f, -24.0, 0.8), s), f, 12000) + 24.0; }
std::unique_ptr<VcChannelEngine> engine(const Settings& s) {
    auto e = std::make_unique<VcChannelEngine>();
    const auto ps = params();
    for (int k = 0; k < kNumParams; ++k) e->setParam(k, ps[static_cast<std::size_t>(k)].def);
    for (const auto& [k, v] : s) e->setParam(k, v);
    e->prepare(48000.0, 512, 2);
    return e;
}
// strongest frequency of the last half of channel 0 (coarse DFT search between lo and hi, 1 Hz steps)
double peakHz(const Buf& b, double lo, double hi) {
    const auto& x = b.ch[0];
    const std::size_t n0 = x.size() / 2;
    double best = lo, bv = -1.0;
    for (double f = lo; f <= hi; f += 1.0) {
        double re = 0.0, im = 0.0;
        for (std::size_t i = n0; i < x.size(); ++i) {
            const double a = 2.0 * 3.141592653589793 * f * static_cast<double>(i) / 48000.0;
            re += x[i] * std::cos(a);
            im += x[i] * std::sin(a);
        }
        if (re * re + im * im > bv) { bv = re * re + im * im; best = f; }
    }
    return best;
}
// a voice-like tone: f0 with 12 falling harmonics
Buf vocal(double f0, double sec) {
    Buf b = silence(sec);
    for (int h = 1; h <= 12; ++h) {
        const Buf s = sine(f0 * h, -12.0 - 3.0 * h, sec);
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < s.ch[0].size(); ++i) b.ch[static_cast<std::size_t>(c)][i] += s.ch[0][i];
    }
    return b;
}
} // namespace

TEST(vcchannel_defaults_bypass_and_active) {
    const Buf s = song();
    const Buf o = run(info(), s, {}), b = run(info(), s, {{kPitch, 5.0}, {kSatDrive, 70.0}, {kFxMix, 60.0}, {kBypass, 1.0}});
    const Buf m = run(info(), s, {{kActive, 0.0}});
    INFO("defaults: largest difference %.1f dB; BYPASS with everything on %.1f dB (after %d samples); ACTIVE off: peak %.1f dBFS",
         diffDb(s, o, L), diffDb(s, b, L), L, peakDb(m));
    CHECK(diffDb(s, o, L) < -120.0);
    CHECK(diffDb(s, b, L) < -200.0);
    CHECK(peakDb(m) < -100.0);
}

TEST(vcchannel_gate_compressor_deesser) {
    // gate: a -50 dBFS hum is shut, a -10 dBFS voice opens it
    const Buf quiet = sine(150.0, -50.0, 1.0), loud = sine(150.0, -10.0, 1.0);
    const Settings g = {{kGateThr, -30.0}};
    INFO("gate -30: quiet tone %.1f dB, loud tone %.2f dB", toneDb(run(info(), quiet, g), 150.0, 24000) + 50.0, toneDb(run(info(), loud, g), 150.0, 24000) + 10.0);
    CHECK(toneDb(run(info(), quiet, g), 150.0, 24000) + 50.0 < -60.0);
    CHECK(std::fabs(toneDb(run(info(), loud, g), 150.0, 24000) + 10.0) < 0.2);
    // compressor: -6 dBFS sine, threshold -26, ratio 4 -> ~15 dB down; GAIN +10 brings 10 back
    auto e = engine({{kCompThr, -26.0}, {kCompRatio, 4.0}});
    const Buf in = sine(1000.0, -6.0, 1.0);
    const double c0 = toneDb(run(info(), in, {{kCompThr, -26.0}, {kCompRatio, 4.0}}, 256, e.get()), 1000.0, 24000) + 6.0;
    const double c1 = toneDb(run(info(), in, {{kCompThr, -26.0}, {kCompRatio, 4.0}, {kCompGain, 10.0}}), 1000.0, 24000) + 6.0;
    INFO("comp -26 / 4:1 on a -6 dBFS sine: %+.2f dB (GR %.1f), with GAIN +10: %+.2f dB", c0, e->grDb(), c1);
    CHECK(c0 < -12.0 && c0 > -17.0);
    CHECK(std::fabs(c1 - c0 - 10.0) < 0.2);
    // de-esser: a loud 8 kHz 's' is pulled down, never more than RANGE; a 1 kHz tone is left alone
    const Buf ess = sine(8000.0, -10.0, 1.0);
    const double d6 = toneDb(run(info(), ess, {{kDsThr, -40.0}, {kDsRange, 6.0}}), 8000.0, 24000) + 10.0;
    const double d12 = toneDb(run(info(), ess, {{kDsThr, -40.0}, {kDsRange, 12.0}}), 8000.0, 24000) + 10.0;
    const double dHi = toneDb(run(info(), ess, {{kDsThr, -5.0}, {kDsRange, 12.0}}), 8000.0, 24000) + 10.0;
    const double low = toneDb(run(info(), sine(1000.0, -10.0, 1.0), {{kDsThr, -40.0}, {kDsRange, 12.0}}), 1000.0, 24000) + 10.0;
    INFO("de-esser on an 8 kHz tone: RANGE 6 %+.2f, RANGE 12 %+.2f, THRESHOLD above it %+.2f; a 1 kHz tone %+.2f", d6, d12, dHi, low);
    CHECK(d6 < -4.5 && d6 > -6.5);
    CHECK(d12 < -8.5 && d12 > -12.5); // the shelf sits at 0.8 x FREQUENCY: 8 kHz is still on its slope
    CHECK(dHi > -0.5);
    CHECK(low > -0.6);
}

TEST(vcchannel_tone_shaper) {
    const double lo = gainAt(60.0, {{kEqLow, 6.0}}), hi = gainAt(14000.0, {{kEqHigh, 6.0}});
    const double body = gainAt(200.0, {{kBody, 6.0}}), pres = gainAt(3500.0, {{kPresence, -6.0}});
    const double mud = gainAt(450.0, {{kClarity, 100.0}}), clear = gainAt(2500.0, {{kClarity, 100.0}});
    INFO("LOW +6 at 60: %+.2f; HIGH +6 at 14k: %+.2f; BODY +6 at 200: %+.2f; PRESENCE -6 at 3.5k: %+.2f; CLARITY 100: 450 %+.2f, 2.5k %+.2f",
         lo, hi, body, pres, mud, clear);
    CHECK(lo > 5.0);
    CHECK(hi > 5.0);
    CHECK(std::fabs(body - 6.0) < 0.4);
    CHECK(std::fabs(pres + 6.0) < 0.4);
    CHECK(mud < -7.5);
    CHECK(clear > 1.5);
}

TEST(vcchannel_saturation_and_air) {
    const Buf in = sine(200.0, -12.0, 1.0);
    const Buf o = run(info(), in, {{kSatDrive, 80.0}});
    const double lvl = toneDb(o, 200.0, 24000) + 12.0, h2 = toneDb(o, 400.0, 24000) - toneDb(o, 200.0, 24000);
    const Buf half = run(info(), in, {{kSatDrive, 80.0}, {kSatMix, 50.0}});
    const double h2half = toneDb(half, 400.0, 24000) - toneDb(o, 400.0, 24000);
    const Buf br = run(info(), in, {{kSatDrive, 80.0}, {kSatTone, 100.0}});
    const double h15 = toneDb(br, 3000.0, 24000) - toneDb(o, 3000.0, 24000);
    INFO("DRIVE 80: level %+.2f dB, 2nd harmonic %.1f dB under; MIX 50 moves it %+.2f dB; TONE +100 lifts the 15th by %+.2f dB", lvl, h2, h2half, h15);
    CHECK(std::fabs(lvl) < 0.6);
    CHECK(h2 > -45.0);
    CHECK(std::fabs(h2half + 6.02) < 0.4);
    CHECK(h15 > 3.0);
    const double a = gainAt(15000.0, {{kAirAmount, 100.0}}), a2 = gainAt(15000.0, {{kAirAmount, 100.0}, {kAirFreq, 6000.0}});
    const double am = gainAt(15000.0, {{kAirAmount, 100.0}, {kAirMix, 50.0}}), mid = gainAt(1000.0, {{kAirAmount, 100.0}});
    INFO("AIR 100 at 15 kHz: %+.2f dB (FREQ 6k %+.2f), MIX 50 %+.2f; 1 kHz %+.2f", a, a2, am, mid);
    CHECK(a > 4.0);
    CHECK(a2 > a);
    CHECK(am < a - 2.0 && am > 1.0);
    CHECK(std::fabs(mid) < 0.5);
}

TEST(vcchannel_pitch_formant_and_correction) {
    const Buf v = vocal(220.0, 2.0);
    const double up = peakHz(run(info(), v, {{kPitch, 12.0}}), 380.0, 500.0);
    const double dn = peakHz(run(info(), v, {{kPitch, -5.0}}), 140.0, 190.0);
    INFO("PITCH +12: 220 -> %.0f Hz (440); PITCH -5: -> %.0f Hz (164.8)", up, dn);
    CHECK(std::fabs(up - 440.0) < 4.0);
    CHECK(std::fabs(dn - 164.8) < 3.0);
    // a note 40 cents sharp of A3 (A4 = 440): MAJOR in C pulls it to A3; REFERENCE 430 moves the target
    const double sharp = 220.0 * std::pow(2.0, 0.4 / 12.0);
    auto e = engine({{kScale, kMajor}});
    const Buf o = run(info(), vocal(sharp, 2.0), {{kScale, kMajor}}, 256, e.get());
    const double got = peakHz(o, 200.0, 240.0);
    INFO("40 c sharp A3 (%.1f Hz) with C MAJOR: tracked %.1f Hz, target note %.0f, correction %.0f c, output %.1f Hz", sharp, e->detectedHz(), e->targetNote(),
         e->correction() * 100.0, got);
    CHECK(std::fabs(e->targetNote() - 57.0) < 0.5);
    CHECK(std::fabs(got - 220.0) < 1.5);
    // C# is not in C major: 277 Hz (C#4) goes to C4 or D4; in A major (C# allowed) it stays
    auto ec = engine({{kScale, kMajor}});
    run(info(), vocal(277.18, 1.5), {{kScale, kMajor}}, 256, ec.get());
    auto ea = engine({{kScale, kMajor}, {kKey, 9.0}});
    run(info(), vocal(277.18, 1.5), {{kScale, kMajor}, {kKey, 9.0}}, 256, ea.get());
    INFO("C#4 in C major -> note %.0f; in A major -> note %.0f", ec->targetNote(), ea->targetNote());
    CHECK(std::fabs(ec->targetNote() - 61.0) > 0.5);
    CHECK(std::fabs(ea->targetNote() - 61.0) < 0.5);
    auto er = engine({{kScale, kChromatic}, {kReference, 0.0}});
    run(info(), vocal(220.0, 1.5), {{kScale, kChromatic}, {kReference, 0.0}}, 256, er.get());
    INFO("REFERENCE 430 Hz: a 220 Hz note is %.0f cents from its target (A3 = 215 Hz there)", er->correction() * 100.0);
    CHECK(std::fabs(er->correction() * 100.0 + 39.8) < 8.0);
    // RANGE HIGH ignores a 100 Hz voice
    auto eh = engine({{kScale, kChromatic}, {kRange, kHighVoice}});
    run(info(), vocal(100.0 * std::pow(2.0, 0.3 / 12.0), 1.5), {{kScale, kChromatic}, {kRange, kHighVoice}}, 256, eh.get());
    INFO("RANGE HIGH VOICE on a 100 Hz voice: correction %.1f c", eh->correction() * 100.0);
    CHECK(std::fabs(eh->correction()) < 0.01);
    // FORMANT moves the spectrum envelope, not the notes; LINK moves it with PITCH
    const Buf f0 = run(info(), v, {{kFormant, 6.0}});
    INFO("FORMANT +6: fundamental still %.0f Hz", peakHz(f0, 200.0, 240.0));
    CHECK(std::fabs(peakHz(f0, 200.0, 240.0) - 220.0) < 2.0);
    const Buf nl = run(info(), v, {{kPitch, 7.0}}), lk = run(info(), v, {{kPitch, 7.0}, {kLink, 1.0}});
    const double hiNl = toneDb(nl, 330.0 * 8, 48000) - toneDb(nl, 330.0, 48000), hiLk = toneDb(lk, 330.0 * 8, 48000) - toneDb(lk, 330.0, 48000);
    INFO("PITCH +7: 8th harmonic vs fundamental %.1f dB; with LINK %.1f dB (formants ride up = brighter)", hiNl, hiLk);
    CHECK(hiLk > hiNl + 2.0);
}

TEST(vcchannel_depth_width_fx) {
    const Buf click = [] {
        Buf b = silence(1.5);
        b.ch[0][4800] = b.ch[1][4800] = 0.5f;
        return b;
    }();
    const Buf d = run(info(), click, {{kDepth, 100.0}});
    const std::size_t at = 4800 + L;
    double tail = 0.0;
    for (std::size_t i = at + 200; i < at + 2400; ++i) tail = std::max(tail, std::fabs(static_cast<double>(d.ch[0][i])));
    INFO("DEPTH 100: reflections after the click up to %.3f", tail);
    CHECK(tail > 0.02);
    Buf st = sine(1000.0, -20.0, 1.0);
    for (auto& x : st.ch[1]) x = -x;
    const double w0 = toneDb(run(info(), st, {{kWidth, 0.0}}), 1000.0, 24000), w2 = toneDb(run(info(), st, {{kWidth, 200.0}}), 1000.0, 24000);
    const Buf mono = sine(1000.0, -20.0, 1.0);
    const Buf mw = run(info(), mono, {{kWidth, 200.0}});
    double side = 0.0;
    for (std::size_t i = 24000; i < mw.ch[0].size(); ++i) side = std::max(side, std::fabs(static_cast<double>(mw.ch[0][i] - mw.ch[1][i])));
    INFO("side tone: WIDTH 0 %.1f dB, WIDTH 200 %.2f dB; a mono voice at WIDTH 200 gets side %.3f", w0, w2, side);
    CHECK(w0 < -100.0);
    CHECK(std::fabs(w2 + 13.98) < 0.1);
    CHECK(side > 0.02);
    // DELAY: TIME 50 % = 200 ms; the echo lands there
    const Buf dl = run(info(), click, {{kFxType, kDelay}, {kFxTime, 50.0}, {kFxRate, 0.0}, {kFxMix, 50.0}});
    const std::size_t echo = at + static_cast<std::size_t>(std::lround(fxTimeValue(kDelay, 50.0) * 48.0));
    INFO("DELAY TIME 50 %% = %.0f ms: echo %.3f, a little before it %.4f", fxTimeValue(kDelay, 50.0), std::fabs(dl.ch[0][echo]) + std::fabs(dl.ch[0][echo + 1]),
         std::fabs(dl.ch[0][echo - 400]));
    CHECK(std::fabs(dl.ch[0][echo]) + std::fabs(dl.ch[0][echo + 1]) > 0.1);
    CHECK(std::fabs(dl.ch[0][echo - 400]) < 1e-4);
    // REVERB: longer TIME = longer tail
    const auto tailRms = [&](double time) {
        const Buf r = run(info(), click, {{kFxType, kReverb}, {kFxTime, time}, {kFxMix, 50.0}});
        double e = 0.0;
        for (std::size_t i = at + 24000; i < at + 33600; ++i) e += r.ch[0][i] * r.ch[0][i];
        return 10.0 * std::log10(e / 9600.0 + 1e-30);
    };
    const double t20 = tailRms(20.0), t80 = tailRms(80.0);
    INFO("REVERB tail 0.5-0.7 s after the click: TIME 20 %% %.1f dB, TIME 80 %% %.1f dB", t20, t80);
    CHECK(t80 > t20 + 15.0);
    // CHORUS: a 1 kHz tone gets moving side-bands
    const Buf ch = run(info(), sine(1000.0, -12.0, 1.0), {{kFxType, kChorus}, {kFxMix, 50.0}, {kFxRate, 80.0}});
    INFO("CHORUS: difference from the dry %.1f dB", diffDb(sine(1000.0, -12.0, 1.0), ch, L));
    CHECK(diffDb(sine(1000.0, -12.0, 1.0), ch, L) > -30.0);
}

TEST(vcchannel_presets_on_a_real_song) {
    const Buf s = song();
    const auto& ps = presets();
    for (std::size_t k = 1; k + 1 < ps.size(); ++k) {
        const Buf o = run(info(), s, ps[k].values);
        INFO("preset %-26s: peak %.2f dBFS (input %.2f), level change %+.2f dB", ps[k].name.c_str(), peakDb(o), peakDb(s), rmsDb(o) - rmsDb(s));
        CHECK(allFinite(o));
        CHECK(peakDb(o) < 0.0);
    }
}
