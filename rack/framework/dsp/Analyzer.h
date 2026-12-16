// HEM Elite Rack - spectrum analyser for faceplates: 4096-point Hann FFT every 1024 samples, mapped to log-spaced
// display points (20 Hz - 20 kHz). Runs on the audio thread with no allocation; results go to Telemetry.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RtFft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace hem::dsp {

class Analyzer {
public:
    static constexpr int kN = 4096, kHop = 1024, kPoints = 160;
    void prepare(double fs) {
        fs_ = fs;
        fft_.prepare(kN);
        win_ = hem::rt::hannPeriodic(kN);
        ring_.assign(kN, 0.0f);
        buf_.assign(kN, {});
        db_.assign(kPoints, -120.0f);
        bin0_.assign(kPoints, 0);
        bin1_.assign(kPoints, 0);
        for (int i = 0; i < kPoints; ++i) {
            const double f0 = freqOf(i - 0.5), f1 = freqOf(i + 0.5);
            bin0_[static_cast<std::size_t>(i)] = std::clamp(static_cast<int>(std::floor(f0 / fs * kN)), 1, kN / 2);
            bin1_[static_cast<std::size_t>(i)] = std::clamp(static_cast<int>(std::ceil(f1 / fs * kN)), bin0_[static_cast<std::size_t>(i)], kN / 2);
        }
        pos_ = 0;
        count_ = 0;
    }
    static double freqOf(double point) { return 20.0 * std::pow(1000.0, point / (kPoints - 1)); }
    // release: how fast the display falls (0 = instant real-time view, 1 = slow average)
    void setSmoothing(double s) { smooth_ = std::clamp(s, 0.0, 0.98); }
    inline void push(float x) {
        ring_[static_cast<std::size_t>(pos_)] = x;
        pos_ = (pos_ + 1) & (kN - 1);
        if (++count_ >= kHop) { count_ = 0; run(); }
    }
    float db(int i) const { return db_[static_cast<std::size_t>(i)]; }
private:
    void run() {
        for (int i = 0; i < kN; ++i) buf_[static_cast<std::size_t>(i)] = {ring_[static_cast<std::size_t>((pos_ + i) & (kN - 1))] * win_[static_cast<std::size_t>(i)], 0.0};
        fft_.forward(buf_.data());
        const double norm = 2.0 / (kN * 0.5); // Hann coherent gain 0.5: a full-scale sine reads 0 dBFS
        for (int i = 0; i < kPoints; ++i) {
            double p = 0.0;
            for (int k = bin0_[static_cast<std::size_t>(i)]; k <= bin1_[static_cast<std::size_t>(i)]; ++k) p = std::max(p, std::norm(buf_[static_cast<std::size_t>(k)]));
            const float d = static_cast<float>(10.0 * std::log10(p * norm * norm + 1e-14));
            float& o = db_[static_cast<std::size_t>(i)];
            o = d > o ? d : static_cast<float>(o * smooth_ + d * (1.0 - smooth_));
        }
    }
    double fs_ = 48000.0, smooth_ = 0.6;
    hem::rt::RtFft fft_;
    std::vector<double> win_;
    std::vector<float> ring_, db_;
    std::vector<std::complex<double>> buf_;
    std::vector<int> bin0_, bin1_;
    int pos_ = 0, count_ = 0;
};

} // namespace hem::dsp
