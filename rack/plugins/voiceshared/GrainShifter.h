// HEM Elite Rack - time-domain pitch shifter shared by Vocal Doubler and ThroatShift. Written from scratch.
// Two read taps sweep through a delay line at (1 - ratio) samples per sample, half a window apart, each faded by a
// sin^2 window so the two always sum to one; a restarting tap is placed where the waveform lines up with the other
// one (WSOLA-style search), so tones do not beat at the grain rate. At ratio 1 the taps stand still and the output
// is the input delayed by exactly W / 2 samples (no colouring at all). Shifting this way moves the formants with the pitch: the formant
// shifter (FormantShifter.h) puts them back where the voice wants them.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace hem::voice {

class GrainShifter {
public:
    static constexpr int kSearch = 480, kCorr = 192; // offset search range / correlation length (samples)
    // window in samples (the grain length); allocates
    void prepare(int window) {
        W_ = std::max(64, window);
        int n = 1;
        while (n < W_ + kSearch + kCorr + 16) n <<= 1;
        buf_.assign(static_cast<std::size_t>(n), 0.0f);
        mask_ = n - 1;
        reset();
    }
    void reset() {
        std::fill(buf_.begin(), buf_.end(), 0.0f);
        w_ = 0;
        phase_ = 0.5;
        off_[0] = off_[1] = 0.0;
    }
    int latency() const { return W_ / 2; }
    // ratio = 2^(semitones / 12)
    inline double tick(double x, double ratio) {
        buf_[static_cast<std::size_t>(w_)] = static_cast<float>(x);
        const double before = phase_;
        phase_ += (1.0 - ratio) / W_;
        // a tap whose window just closed (gain 0) restarts at the other end of the grain; WSOLA-style, its new read
        // point is moved (0 .. kSearch samples) to where the waveform best matches what the other tap is playing, so
        // the two overlap in phase instead of beating against each other
        if (phase_ >= 1.0 || phase_ < 0.0) {
            phase_ -= std::floor(phase_);
            off_[0] = bestOffset(phase_ * W_, (phase_ < 0.5 ? phase_ + 0.5 : phase_ - 0.5) * W_ + off_[1]);
        } else if ((before < 0.5) != (phase_ < 0.5)) {
            const double p2 = phase_ < 0.5 ? phase_ + 0.5 : phase_ - 0.5;
            off_[1] = bestOffset(p2 * W_, phase_ * W_ + off_[0]);
        }
        const double p2 = phase_ < 0.5 ? phase_ + 0.5 : phase_ - 0.5;
        const double g1 = std::sin(std::numbers::pi * phase_), g2 = std::sin(std::numbers::pi * p2);
        const double y = g1 * g1 * read(phase_ * W_ + off_[0]) + g2 * g2 * read(p2 * W_ + off_[1]);
        w_ = (w_ + 1) & mask_;
        return y;
    }

private:
    inline double at(int k) const { return buf_[static_cast<std::size_t>((w_ - k) & mask_)]; }
    // fractional delay (0 = the sample just written), cubic Hermite
    inline double read(double d) const {
        d = std::max(d, 1.0);
        const int i = static_cast<int>(d);
        const double f = d - i;
        const double xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
        const double c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    // offset 0 .. kSearch (step 2) whose kCorr samples just behind read point `base + off` best match those behind
    // `other` (normalised cross-correlation)
    double bestOffset(double base, double other) const {
        const int o = static_cast<int>(other), b0 = static_cast<int>(base);
        double best = 0.0, bv = -2.0;
        for (int off = 0; off <= kSearch; off += 2) {
            double xy = 0.0, yy = 1e-12;
            for (int j = 0; j < kCorr; j += 2) {
                const double a = at(o + j), b = at(b0 + off + j);
                xy += a * b;
                yy += b * b;
            }
            const double v = xy / std::sqrt(yy);
            if (v > bv) { bv = v; best = off; }
        }
        return best;
    }
    std::vector<float> buf_;
    int mask_ = 0, w_ = 0, W_ = 1024;
    double phase_ = 0.5;
    double off_[2] = {0.0, 0.0};
};

} // namespace hem::voice
