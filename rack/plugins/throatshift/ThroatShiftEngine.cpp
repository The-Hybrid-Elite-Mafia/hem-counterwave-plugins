// HEM ThroatShift - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ThroatShiftEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::throat {
using namespace hem::dsp;

namespace {
constexpr int kCtrl = 32; // control block (samples)
// SYNC divisions (beats per cycle), slowest first: 4 bars .. 1/32
constexpr double kSyncBeats[8] = {16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125};
inline double midiOf(double hz) { return 69.0 + 12.0 * std::log2(std::max(hz, 1.0) / 440.0); }
} // namespace

void ThroatShiftEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& g : grain_) g.prepare(kGrain);
    for (auto& f : formant_) f.prepare();
    for (auto& d : dry_) d.prepare(kLatency + 4);
    yinIn_.prepare(fs);
    yinKey_.prepare(fs);
    mix_.setTime(20.0, fs);
    mix_.snap(P(kMix) / 100.0);
    reset();
}

void ThroatShiftEngine::reset() {
    for (auto& g : grain_) g.reset();
    for (auto& f : formant_) f.reset();
    for (auto& d : dry_) d.reset();
    yinIn_.reset();
    yinKey_.reset();
    phase_.fill(0.0);
    smoothOut_.fill(0.0);
    mod_.fill(0.0);
    amEnv_ = ptRaw_ = ptOut_ = flat_ = flatTarget_ = 0.0;
    ratio_ = ratioTarget_ = 1.0;
    ctrlCount_ = 0;
}

void ThroatShiftEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    if (i == kMix) mix_.target = v / 100.0;
}

// M1 / M2 rate: Hz, or with SYNC the knob's position picks a note length of the host tempo
double ThroatShiftEngine::modRateHz(int m) const {
    const int rate = m == 0 ? kM1Rate : kM2Rate;
    const double hz = P(rate);
    if (P(rate + 1) < 0.5) return hz;
    const double norm = std::log(hz / 0.05) / std::log(20.0 / 0.05);
    const int idx = std::clamp(static_cast<int>(std::lround(norm * 7.0)), 0, 7);
    return std::max(bpm_, 20.0) / 60.0 / kSyncBeats[idx];
}

// a modulator's raw value (-1..1) at cycle phase p
double ThroatShiftEngine::modShape(int m, double p) const {
    const int base = m == 0 ? kM1Rate : kM2Rate;
    const bool seq = std::lround(P(m == 0 ? kM1Mode : kM2Mode)) == kSeq;
    const int steps = m == 0 ? 16 : static_cast<int>(std::lround(P(kM2Steps)));
    const double* pts = &v_[static_cast<std::size_t>(m == 0 ? kM1Pts : kM2Pts)];
    return shapeAt(static_cast<int>(std::lround(P(base + 6))), seq, steps, P(base + 2), P(base + 3), pts, p);
}

void ThroatShiftEngine::control(int frames) {
    const double dt = static_cast<double>(frames) / fs_;
    // M1 / M2
    for (int m = 0; m < 2; ++m) {
        const std::size_t mi = static_cast<std::size_t>(m);
        phase_[mi] += modRateHz(m) * dt;
        phase_[mi] -= std::floor(phase_[mi]);
        const int base = m == 0 ? kM1Rate : kM2Rate;
        const double raw = modShape(m, phase_[mi]) * P(base + 5) / 100.0;
        const double tc = P(base + 4) / 100.0 * 0.2; // SMOOTH: up to 200 ms
        smoothOut_[mi] += (raw - smoothOut_[mi]) * (tc <= 0.0 ? 1.0 : 1.0 - std::exp(-dt / tc));
        mod_[mi] = smoothOut_[mi];
    }
    // AM: attack / release on the block's peak, mapped -60..0 dBFS -> 0..1
    {
        const double a = blockAmPeak_;
        const double tc = (a > amEnv_ ? P(kAmAttack) : P(kAmRelease)) * 0.001;
        amEnv_ += (a - amEnv_) * (1.0 - std::exp(-dt / tc));
        const double db = 20.0 * std::log10(std::max(amEnv_, 1e-6));
        mod_[kSrcAM] = std::clamp((db + 60.0) / 60.0, 0.0, 1.0) * P(kAmLevel) / 100.0;
    }
    // PT: the tracked note relative to middle C (+ OFFSET), two octaves = full scale; holds through unvoiced parts
    {
        const hem::voice::Yin& y = P(kPtLive) > 0.5 ? yinIn_ : yinKey_;
        if (y.voiced()) ptRaw_ = std::clamp((midiOf(y.hz()) - 60.0 + P(kPtOffset)) / 24.0, -1.0, 1.0);
        const double tc = P(kPtSmooth) / 100.0 * 0.5;
        ptOut_ += (ptRaw_ - ptOut_) * (tc <= 0.0 ? 1.0 : 1.0 - std::exp(-dt / tc));
        mod_[kSrcPT] = ptOut_ * P(kPtLevel) / 100.0;
    }
    // FLATTEN: pull the tracked note to the target
    if (P(kFlatten) > 0.5 && yinIn_.voiced()) {
        const double m = midiOf(yinIn_.hz());
        const int note = static_cast<int>(std::lround(P(kNote)));
        double target = std::round(m);
        if (note > 0) {
            const int pc = note - 1; // C = 0
            target = std::round((m - pc) / 12.0) * 12.0 + pc;
        }
        flatTarget_ = (target - m) * P(kRange) / 100.0;
    } else {
        flatTarget_ = 0.0;
    }
    flat_ += (flatTarget_ - flat_) * (1.0 - std::exp(-dt / (P(kFlatten) > 0.5 && yinIn_.voiced() ? 0.01 : 0.05)));
    // totals
    double pitch = (P(kFine) > 0.5 ? P(kPitch) / 12.0 : P(kPitch)) + P(kLink) + flat_;
    double form = P(kFormant) + P(kLink);
    for (int s = 0; s < 4; ++s) {
        pitch += P(kPitchM1 + s) / 100.0 * 12.0 * mod_[static_cast<std::size_t>(s)];
        form += P(kFormM1 + s) / 100.0 * 12.0 * mod_[static_cast<std::size_t>(s)];
    }
    pitchNow_ = std::clamp(pitch, -24.0, 24.0);
    formantNow_ = std::clamp(form, -24.0, 24.0);
    ratioTarget_ = std::pow(2.0, pitchNow_ / 12.0);
    // the formant shifter undoes the pitch shift's envelope move, then applies the FORMANT setting
    for (auto& f : formant_) f.setShift(std::clamp(formantNow_ - pitchNow_, -36.0, 36.0));
    // history for the AM / PT screens (~ 30 per second)
    if (++histCount_ >= static_cast<int>(fs_ / kCtrl / 30.0)) {
        histCount_ = 0;
        amHist_[static_cast<std::size_t>(histPos_)] = static_cast<float>(mod_[kSrcAM]);
        ptHist_[static_cast<std::size_t>(histPos_)] = static_cast<float>(mod_[kSrcPT]);
        histPos_ = (histPos_ + 1) % kHistN;
    }
}

void ThroatShiftEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool needYinIn = P(kFlatten) > 0.5 || P(kPtLive) > 0.5;
    const bool needYinKey = P(kPtLive) < 0.5 && side && sideCh > 0;
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : xl;
        const double mono = 0.5 * (xl + xr);
        double key = 0.0;
        if (side && sideCh > 0) key = sideCh > 1 ? 0.5 * (side[0][i] + side[1][i]) : side[0][i];
        if (needYinIn) yinIn_.push(mono);
        if (needYinKey) yinKey_.push(key);
        blockAmPeak_ = std::max(blockAmPeak_, std::fabs(P(kAmLive) > 0.5 ? mono : key));
        inPk_ = std::max(inPk_, std::fabs(mono));
        if (++ctrlCount_ >= kCtrl) {
            ctrlCount_ = 0;
            control(kCtrl);
            blockAmPeak_ = 0.0;
        }
        ratio_ += (ratioTarget_ - ratio_) * 0.002;
        const double mx = mix_.next();
        for (int c = 0; c < nch; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = c == 0 ? xl : xr;
            dry_[ci].push(static_cast<float>(x));
            const double d = dry_[ci].tap(kLatency);
            const double wet = formant_[ci].tick(grain_[ci].tick(x, ratio_));
            const double y = bypass ? d : d + mx * (wet - d);
            out[c][i] = static_cast<float>(y);
            outPk_ = std::max(outPk_, std::fabs(y));
        }
    }
}

void ThroatShiftEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTPitch, static_cast<float>(pitchNow_));
    t.set(kTFormant, static_cast<float>(formantNow_));
    t.set(kTHz, static_cast<float>(yinIn_.voiced() ? yinIn_.hz() : 0.0));
    t.set(kTVoiced, yinIn_.voiced() ? 1.0f : 0.0f);
    t.set(kTFlat, static_cast<float>(flat_));
    for (int s = 0; s < 4; ++s) t.set(kTM1 + s, static_cast<float>(mod_[static_cast<std::size_t>(s)]));
    t.set(kTM1Phase, static_cast<float>(phase_[0]));
    t.set(kTM2Phase, static_cast<float>(phase_[1]));
    t.set(kTInDb, static_cast<float>(linToDb(inPk_)));
    t.set(kTOutDb, static_cast<float>(linToDb(outPk_)));
    inPk_ *= 0.7;
    outPk_ *= 0.7;
    for (int k = 0; k < kHistN; ++k) {
        const std::size_t s = static_cast<std::size_t>((histPos_ + k) % kHistN);
        t.set(kTAmHist + k, amHist_[s]);
        t.set(kTPtHist + k, ptHist_[s]);
    }
}

} // namespace hem::throat
