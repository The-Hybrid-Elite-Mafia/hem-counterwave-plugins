// HEM Elite Rack - lookahead gain smoothing for limiters / clippers: sliding minimum (hold) over W samples followed by a
// W-sample moving average. With the audio delayed by W-1, the gain is never above the required gain at any sample
// (each average term already holds the coming peak), and the gain glides down smoothly instead of jumping.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace hem::dsp {

class LookaheadGain {
public:
    void prepare(int maxWindow) {
        cap_ = std::max(2, maxWindow + 2);
        dqV_.assign(static_cast<std::size_t>(cap_), 1.0);
        dqT_.assign(static_cast<std::size_t>(cap_), 0);
        avg_.assign(static_cast<std::size_t>(cap_), 1.0);
        reset();
    }
    void reset() {
        head_ = tail_ = 0;
        t_ = 0;
        std::fill(avg_.begin(), avg_.end(), 1.0);
        sum_ = static_cast<double>(avgLen_);
        ap_ = 0;
    }
    // hold window W (>= 1) and average length B (1..W)
    void setWindow(int W, int B) {
        W = std::clamp(W, 1, cap_ - 2);
        B = std::clamp(B, 1, W);
        W_ = W;
        if (B != avgLen_) {
            avgLen_ = B;
            sum_ = 0;
            for (int i = 0; i < B; ++i) sum_ += avg_[static_cast<std::size_t>((ap_ - 1 - i + cap_ * 2) % cap_)];
        }
    }
    // required gain for the newest sample -> smoothed gain for the sample W-1 pushes ago
    inline double push(double r) {
        // sliding minimum (monotonic deque)
        while (tail_ != head_) {
            const int last = (tail_ - 1 + cap_) % cap_;
            if (dqV_[static_cast<std::size_t>(last)] >= r) tail_ = last;
            else break;
        }
        dqV_[static_cast<std::size_t>(tail_)] = r;
        dqT_[static_cast<std::size_t>(tail_)] = t_;
        tail_ = (tail_ + 1) % cap_;
        while (dqT_[static_cast<std::size_t>(head_)] <= t_ - W_) head_ = (head_ + 1) % cap_;
        const double h = dqV_[static_cast<std::size_t>(head_)];
        ++t_;
        // moving average of the held values
        const double old = avg_[static_cast<std::size_t>((ap_ - avgLen_ + cap_ * 2) % cap_)];
        avg_[static_cast<std::size_t>(ap_)] = h;
        ap_ = (ap_ + 1) % cap_;
        sum_ += h - old;
        if ((t_ & 4095) == 0) { // refresh the running sum (no drift)
            sum_ = 0;
            for (int i = 0; i < avgLen_; ++i) sum_ += avg_[static_cast<std::size_t>((ap_ - 1 - i + cap_ * 2) % cap_)];
        }
        return std::min(1.0, sum_ / avgLen_);
    }
private:
    int cap_ = 2, head_ = 0, tail_ = 0, W_ = 1, avgLen_ = 1, ap_ = 0;
    int64_t t_ = 0;
    double sum_ = 1.0;
    std::vector<double> dqV_, avg_;
    std::vector<int64_t> dqT_;
};

} // namespace hem::dsp
