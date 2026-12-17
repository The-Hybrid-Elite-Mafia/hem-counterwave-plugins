// HEM SilkContour - two passive-style tone sections in series, written from scratch for the rack.
// BROADBAND (program-EQ style):
//   LOW BOOST: resonant low shelf at LOW FREQ (Q 1.2, up to +13.5 dB). LOW ATTEN: a very gentle low shelf cut centred a
//   little lower (0.7 x LOW FREQ, Q 0.35, up to -17.5 dB) whose slope reaches far up. Because the two curves differ,
//   boost + atten together give the famous result: a bump in the deep lows (about +5 dB at 0.6 x LOW FREQ with both
//   on 10) and a dip just above the corner (about -6 dB at 1.6 x LOW FREQ): tight lows, no mud.
//   HIGH BOOST: bell at HIGH FREQ (up to +18 dB), BANDWIDTH SHARP / MEDIUM / WIDE = Q 2 / 1 / 0.5.
//   HIGH ATTEN: high shelf cut at ATTEN FREQ 5 / 10 / 20 kHz (up to -16 dB, Q 0.6).
// MIDRANGE (mid-EQ style): LOW-MID BOOST bell (Q 0.9, +10 dB), MID DIP bell (Q 1.0, -10 dB), HIGH-MID BOOST bell
//   (Q 1.1, +10 dB) at the switched frequencies.
// Each section: EQ IN / OUT, NOISE FILTER (OFF / 50 / 60 Hz: notches at the hum and its 2nd + 3rd harmonics, Q 12),
//   OUTPUT TRIM +-18 dB, VU (output, 0 VU = -18 dBFS), CLIP lamp (> 0 dBFS) + RESET, section BYPASS (exact).
// All curves are analog prototypes mapped with the matched transform (no cramping near 16 kHz); gains glide (20 ms,
// coefficients refreshed every 16 samples while moving). A knob at 0 = that filter is out of the path. Zero latency.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackEngine.h"
#include "SilkContourParams.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>

namespace hem::silkcontour {

enum : int { kTVuBb = 0, kTVuMr, kTClipBb, kTClipMr };
enum Band : int { kBLowBoost = 0, kBLowAtten, kBHighBoost, kBHighAtten, kBLm, kBDip, kBHm, kNumBands };

class SilkContourEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    // analog curve of one section (0 = broadband, 1 = midrange) at f, for the tests: the settled target response
    double sectionDb(int section, double f) const;

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    hem::dsp::Proto protoOf(int band, double db) const;
    double freqOf(int band) const;
    void design(int band, double db);
    void noise(int section);
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    std::array<hem::dsp::Smooth, kNumBands> g_{};
    std::array<double, kNumBands> shown_{};
    std::array<std::array<hem::dsp::Biquad, 2>, kNumBands> f_{};
    std::array<std::array<std::array<hem::dsp::Biquad, 2>, 3>, 2> hum_{}; // [section][harmonic][ch]
    std::array<int, 2> humOn_{};
    std::array<hem::dsp::Smooth, 2> trim_{};
    bool redesign_ = true;
    unsigned tick_ = 0u;
    double vu_[2] = {0, 0}, vuC_ = 0.001;
    bool clip_[2] = {false, false};
};

} // namespace hem::silkcontour
