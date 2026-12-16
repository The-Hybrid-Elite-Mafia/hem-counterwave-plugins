// HEM Elite Rack - uniformly partitioned overlap-save FIR convolution (fixed latency = block), with a click-free
// switch to a new impulse response (one block crossfade). Real-time safe after prepare().
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RtFft.h"

#include <algorithm>
#include <complex>
#include <vector>

namespace hem::dsp {

class Convolver {
public:
    using cd = std::complex<double>;
    void prepare(int block, int maxTaps) {
        B_ = block;
        N_ = 2 * block;
        P_ = std::max(1, (maxTaps + block - 1) / block);
        fft_.prepare(static_cast<std::size_t>(N_));
        for (auto& s : H_) s.assign(static_cast<std::size_t>(P_ * N_), cd{});
        fdl_.assign(static_cast<std::size_t>(P_ * N_), cd{});
        inBuf_.assign(static_cast<std::size_t>(N_), 0.0);
        acc_.assign(static_cast<std::size_t>(N_), cd{});
        acc2_.assign(static_cast<std::size_t>(N_), cd{});
        outBuf_.assign(static_cast<std::size_t>(B_), 0.0);
        tmp_.assign(static_cast<std::size_t>(N_), cd{});
        reset();
    }
    void reset() {
        std::fill(fdl_.begin(), fdl_.end(), cd{});
        std::fill(inBuf_.begin(), inBuf_.end(), 0.0);
        std::fill(outBuf_.begin(), outBuf_.end(), 0.0);
        fill_ = 0;
        head_ = 0;
    }
    int latency() const { return B_; }
    int maxTaps() const { return P_ * B_; }
    // load a new IR (len <= maxTaps) into the inactive slot; the next block crossfades to it
    void setIR(const double* h, int len) {
        const int slot = 1 - active_;
        auto& H = H_[static_cast<std::size_t>(slot)];
        for (int p = 0; p < P_; ++p) {
            for (int i = 0; i < N_; ++i) {
                const int k = p * B_ + i;
                tmp_[static_cast<std::size_t>(i)] = (i < B_ && k < len) ? cd(h[k], 0.0) : cd{};
            }
            fft_.forward(tmp_.data());
            std::copy(tmp_.begin(), tmp_.end(), H.begin() + static_cast<std::ptrdiff_t>(p) * N_);
        }
        pending_ = true;
        if (!primed_) { active_ = slot; pending_ = false; primed_ = true; }
    }
    inline double tick(double x) {
        inBuf_[static_cast<std::size_t>(B_ + fill_)] = x;
        const double y = outBuf_[static_cast<std::size_t>(fill_)];
        if (++fill_ == B_) { block(); fill_ = 0; }
        return y;
    }
private:
    void block() {
        // spectrum of the last 2B input samples into the frequency-domain delay line
        head_ = (head_ + P_ - 1) % P_;
        cd* X = fdl_.data() + static_cast<std::ptrdiff_t>(head_) * N_;
        for (int i = 0; i < N_; ++i) X[i] = cd(inBuf_[static_cast<std::size_t>(i)], 0.0);
        fft_.forward(X);
        std::copy(inBuf_.begin() + B_, inBuf_.end(), inBuf_.begin());
        mac(H_[static_cast<std::size_t>(active_)], acc_);
        if (pending_) {
            mac(H_[static_cast<std::size_t>(1 - active_)], acc2_);
            for (int i = 0; i < B_; ++i) {
                const double t = (i + 0.5) / B_;
                outBuf_[static_cast<std::size_t>(i)] = acc_[static_cast<std::size_t>(B_ + i)].real() * (1.0 - t) + acc2_[static_cast<std::size_t>(B_ + i)].real() * t;
            }
            active_ = 1 - active_;
            pending_ = false;
        } else {
            for (int i = 0; i < B_; ++i) outBuf_[static_cast<std::size_t>(i)] = acc_[static_cast<std::size_t>(B_ + i)].real();
        }
    }
    void mac(const std::vector<cd>& H, std::vector<cd>& acc) {
        std::fill(acc.begin(), acc.end(), cd{});
        for (int p = 0; p < P_; ++p) {
            const cd* X = fdl_.data() + static_cast<std::ptrdiff_t>((head_ + p) % P_) * N_;
            const cd* h = H.data() + static_cast<std::ptrdiff_t>(p) * N_;
            for (int i = 0; i < N_; ++i) acc[static_cast<std::size_t>(i)] += X[i] * h[i];
        }
        fft_.inverse(acc.data());
    }
    hem::rt::RtFft fft_;
    int B_ = 0, N_ = 0, P_ = 0, fill_ = 0, head_ = 0, active_ = 0;
    bool pending_ = false, primed_ = false;
    std::vector<cd> H_[2], fdl_, acc_, acc2_, tmp_;
    std::vector<double> inBuf_, outBuf_;
};

} // namespace hem::dsp
