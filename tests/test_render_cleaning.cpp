// Render's cleaners against music whose clean version is known: 100 % must really clean, and must bring the recording
// closer to the clean music. Before 0.5.3 the Musical DNA guard took the hum and the hiss for part of the music and put
// them back (hum at 60 / 120 / 180 Hz: 0.0 dB, hiss: 0.0 dB), and Space Reclaim could keep less at 100 % than at 66 %.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "core/continuum/Continuum.h"
#include "core/lab/DegradationLab.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <random>
#include <string>
#include <vector>

namespace {
constexpr double kFs = 48000.0;
constexpr std::size_t kN = 48000 * 17 / 2;
int failures = 0;
void check(bool ok, const char* what, double value) {
    std::printf("%s  %s: %.2f\n", ok ? "PASS" : "FAIL", what, value);
    failures += !ok;
}
using Audio = cw::AudioBuffer;

Audio stereo(const std::vector<double>& m) { // right side 37 samples later and 0.2 dB down
    Audio a(2, m.size(), kFs);
    for (std::size_t i = 0; i < m.size(); ++i) {
        a.channel(0)[i] = m[i];
        a.channel(1)[i] = 0.98 * m[(i + m.size() - 37) % m.size()];
    }
    return a;
}
std::vector<double> music() { // four picked notes, twice a second
    std::vector<double> m(kN);
    const double notes[] = {110.0, 146.8, 164.8, 220.0};
    for (std::size_t s = 0, k = 0; s < kN; s += 24000, ++k)
        for (std::size_t i = 0; i < 24000 && s + i < kN; ++i)
            for (int h = 1; h < 9; ++h)
                m[s + i] += 0.12 * std::exp(-static_cast<double>(i) / 9000.0) * std::sin(2.0 * std::numbers::pi * notes[k % 4] * h * static_cast<double>(i) / kFs) / h;
    return m;
}
Audio songInARoom() { // five seconds of the lab's song with a long, wide room on it
    const auto song = cw::lab::makeCleanStereo(cw::lab::Material::Mix, kFs, 10.0, 31);
    constexpr std::size_t first = 96000, n = 240000, tail = 36000;
    std::mt19937 rng(3);
    std::normal_distribution<double> gauss;
    Audio x(2, n, kFs);
    for (int ch = 0; ch < 2; ++ch) {
        std::vector<double> room(tail);
        for (std::size_t k = 0; k < tail; ++k) room[k] = 0.02 * gauss(rng) * std::exp(-static_cast<double>(k) / 9000.0);
        room[0] = 1.0;
        const double* in = song.channel(ch).data() + first;
        double* out = x.channel(ch).data();
        for (std::size_t k = 0; k < tail; ++k)
            for (std::size_t i = k; i < n; ++i) out[i] += room[k] * in[i - k];
    }
    return x;
}
double errorDb(const Audio& a, const Audio& clean) {
    double e = 0.0, c = 0.0;
    for (int ch = 0; ch < 2; ++ch)
        for (std::size_t i = 0; i < a.frames(); ++i) {
            const double d = a.channel(ch)[i] - clean.channel(ch)[i];
            e += d * d;
            c += clean.channel(ch)[i] * clean.channel(ch)[i];
        }
    return 10.0 * std::log10(e / c + 1e-30);
}
double toneDb(const Audio& a, double hz) {
    std::complex<double> s = 0.0;
    for (std::size_t i = 0; i < kN; ++i) {
        const double p = 2.0 * std::numbers::pi * static_cast<double>(i);
        s += a.channel(0)[i] * (0.5 - 0.5 * std::cos(p / static_cast<double>(kN))) * std::polar(1.0, -p * hz / kFs);
    }
    return 20.0 * std::log10(std::abs(s) / static_cast<double>(kN) + 1e-15);
}
double topDb(const Audio& a) { // what is left above the music: a steep high-pass by repeated differences
    double e = 0.0;
    const auto& x = a.channel(0);
    for (std::size_t i = 8; i < kN; ++i) {
        double d[9];
        for (int k = 0; k < 9; ++k) d[k] = x[i - static_cast<std::size_t>(k)];
        for (int p = 0; p < 8; ++p)
            for (int k = 0; k < 8 - p; ++k) d[k] -= d[k + 1];
        e += d[0] * d[0];
    }
    return 10.0 * std::log10(e / static_cast<double>(kN) + 1e-30);
}
Audio clean(const Audio& x, const std::string& slot, double knob) { // the settings the Render plugin sends
    cw::continuum::Settings s;
    s.strength = 1.0;
    s.budget = cw::budget::Level::Normal;
    for (const char* id : {"declip", "declick", "decrackle", "dethump", "hum", "denoise", "dereverb", "defizz", "spectral", "warble", "stereo", "air"})
        if (slot != id) s.skip.insert(id);
    s.slotStrength[slot] = knob;
    s.allowReverbReduction = s.forceReverbReduction = slot == "dereverb";
    auto plan = cw::continuum::analyze(x, s);
    if (!plan) { std::printf("FAIL  analyze: %s\n", plan.error().c_str()); ++failures; return x; }
    (void)cw::continuum::approve(*plan, "all");
    std::size_t wanted = 0;
    for (const auto& a : plan->actions) wanted += a.approved;
    if (!wanted) return x;
    auto r = cw::continuum::execute(x, *plan, s);
    if (!r) { std::printf("FAIL  execute: %s\n", r.error().c_str()); ++failures; return x; }
    for (const auto& st : r->stages)
        if (st.id == slot) std::printf("      %s at %.0f %%: %s\n", slot.c_str(), 100.0 * knob, st.status.c_str());
    check(r->finalVerdict.pass, "Musical DNA kept", r->finalVerdict.worstRatio);
    return std::move(r->restored);
}
} // namespace

int main(int argc, char** argv) {
    const std::string which = argc > 1 ? argv[1] : "hum";
    const auto m = music();
    const Audio original = stereo(m);
    auto dirty = m;
    std::mt19937 rng(8);
    std::normal_distribution<double> gauss;
    if (which == "hum") {
        for (std::size_t i = 0; i < kN; ++i)
            for (int h = 1; h <= 3; ++h) dirty[i] += 0.006 / h * std::sin(2.0 * std::numbers::pi * 60.0 * h * static_cast<double>(i) / kFs);
        const Audio x = stereo(dirty), y = clean(x, "hum", 1.0);
        for (double hz : {60.0, 120.0, 180.0}) check(toneDb(y, hz) - toneDb(x, hz) < -20.0, "hum change, dB (needs under -20)", toneDb(y, hz) - toneDb(x, hz));
        check(errorDb(y, original) < errorDb(x, original) - 10.0, "closer to the clean music, dB (needs under -10)", errorDb(y, original) - errorDb(x, original));
    } else if (which == "denoise") {
        for (double& v : dirty) v += 0.003 * gauss(rng);
        const Audio x = stereo(dirty), y = clean(x, "denoise", 1.0);
        check(topDb(y) - topDb(x) < -8.0, "hiss change, dB (needs under -8)", topDb(y) - topDb(x));
        check(errorDb(y, original) < errorDb(x, original) - 5.0, "closer to the clean music, dB (needs under -5)", errorDb(y, original) - errorDb(x, original));
    } else if (which == "dereverb") {
        const Audio x = songInARoom();
        const double low = errorDb(clean(x, "dereverb", 0.66), x), full = errorDb(clean(x, "dereverb", 1.0), x);
        check(low > -60.0, "Space Reclaim change at 66 %, dB re song (needs over -60)", low);
        check(full > low - 3.0, "Space Reclaim change at 100 % (needs to be within 3 dB of 66 %, or more)", full);
    } else { // no hum and no hiss: nothing to take away
        const double hum = errorDb(clean(original, "hum", 1.0), original), hiss = errorDb(clean(original, "denoise", 1.0), original);
        check(hum < -60.0, "De-Hum leaves clean music alone, change dB", hum);
        check(hiss < -45.0, "De-Noise leaves clean music alone, change dB", hiss);
    }
    std::printf("%s\n", failures ? "FAILED" : "ALL PASSED");
    return failures ? 1 : 0;
}
