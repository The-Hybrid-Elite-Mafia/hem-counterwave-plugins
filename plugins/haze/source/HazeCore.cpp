// HEM Haze Clean - streaming port of CounterWave stage 2 (shimmer & haze suppression).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HazeCore.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::haze {

namespace {
constexpr double kEps = 1e-12;       // app kEps
constexpr double kOlaNorm = 1.5;     // sum of squared periodic Hann windows at hop N/4
constexpr int kAhead = 8;            // raw gains are decided 8 frames behind the newest (HPSS and shimmer look-ahead)

std::size_t fftSizeFor(double fs) { // same rule as the app (AutoChain.cpp)
    std::size_t n = 512;
    while (static_cast<double>(n) < 2048.0 * fs / 48000.0 * 0.75) n <<= 1;
    return n;
}
double ramp(double f, double a, double b) { // app raised-cosine ramp
    if (f <= a) return 0.0;
    if (f >= b) return 1.0;
    return 0.5 - 0.5 * std::cos(std::numbers::pi * (f - a) / (b - a));
}
double dbToLin(double db) { return std::pow(10.0, db / 20.0); }
double medianOf(double* v, std::size_t n) {
    double* mid = v + n / 2;
    std::nth_element(v, mid, v + n);
    return *mid;
}
double percentileOf(double* v, std::size_t n, double p) { // app percentile()
    const std::size_t i = std::min(n - 1, static_cast<std::size_t>(p * static_cast<double>(n - 1)));
    std::nth_element(v, v + i, v + n);
    return v[i];
}
} // namespace

std::size_t HazeCore::bin(double hz) const noexcept {
    return std::min(bins_ - 1, static_cast<std::size_t>(std::lround(hz * static_cast<double>(n_) / fs_)));
}

void HazeCore::prepare(double sampleRate, int channels) {
    fs_ = sampleRate;
    ch_ = std::clamp(channels, 1, 8);
    n_ = fftSizeFor(fs_);
    hop_ = n_ / 4;
    bins_ = n_ / 2 + 1;
    latency_ = n_ - 1 + static_cast<std::size_t>(kLookahead) * hop_;
    ringLen_ = latency_ + 1;
    const double hopSec = static_cast<double>(hop_) / fs_;
    half_ = std::max<std::size_t>(8, static_cast<std::size_t>(std::lround(1.0 / hopSec)));
    boxHalf_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(0.075 / hopSec)));
    tail_ = std::max<std::size_t>(2, static_cast<std::size_t>(std::lround(0.15 / hopSec)));
    step_ = std::max<std::size_t>(1, half_ / 2);
    k0_ = bin(1600.0); // lowest bin HF FOCUS can reach (4 kHz / 2.5)
    fft_.prepare(n_);
    win_ = rt::hannPeriodic(n_);
    inRing_.assign(static_cast<std::size_t>(ch_), std::vector<float>(n_, 0.0f));
    dryRing_.assign(static_cast<std::size_t>(ch_), std::vector<float>(ringLen_, 0.0f));
    corrRing_.assign(static_cast<std::size_t>(ch_), std::vector<double>(ringLen_, 0.0));
    spec_.assign(static_cast<std::size_t>(kLookahead + 1) * static_cast<std::size_t>(ch_) * bins_, {});
    mag_.assign(kHist * bins_, 0.0f);
    sm_.assign(kHist * bins_, 0.0f);
    ldb_.assign(kHist * bins_, 0.0f);
    wide_.assign(kHist, -400.0);
    crack_.assign(kHist, -400.0);
    g_.assign(5 * bins_, 1.0f);
    shim_.assign(5 * bins_, 0.0f);
    stPrev_.assign(bins_, 0.0);
    stNext_.assign(bins_, 0.0);
    stAt_.assign(bins_, 0);
    scratch_.assign(2 * half_ + 8, 0.0);
    nb_.assign(32, 0.0);
    gain_.assign(bins_, 1.0);
    buf_.assign(n_, {});
    floorDb_.assign(bins_, -120.0f);
    band_.assign(bins_, -1);
    nb_bands_ = 0;
    for (int k = 0;; ++k) {
        const double c = 25.0 * std::pow(2.0, k / 3.0);
        if (c > 16500.0 || c * std::pow(2.0, 1.0 / 6.0) > 0.5 * fs_) break;
        if (c < 2000.0) continue;
        const double lo = c * std::pow(2.0, -1.0 / 6.0), hi = c * std::pow(2.0, 1.0 / 6.0);
        for (std::size_t i = 0; i < bins_; ++i) {
            const double hz = static_cast<double>(i) * fs_ / static_cast<double>(n_);
            if (hz >= lo && hz < hi) band_[i] = static_cast<int>(nb_bands_);
        }
        ++nb_bands_;
    }
    phraseFrames_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(4.0 / hopSec)));
    bx_.assign(phraseFrames_ * nb_bands_, 0.0);
    bl_.assign(phraseFrames_ * nb_bands_, 0.0);
    phX_.assign(nb_bands_, 0.0);
    phL_.assign(nb_bands_, 0.0);
    fx_.assign(nb_bands_, 0.0);
    fl_.assign(nb_bands_, 0.0);
    scale_.assign(nb_bands_, 1.0);
    shimE_.assign(half_, 0.0);
    hfE_.assign(half_, 0.0);
    dispBin0_.assign(kDisplayBands, 0);
    dispBin1_.assign(kDisplayBands, 0);
    for (int i = 0; i < kDisplayBands; ++i) {
        const double f0 = 1000.0 * std::pow(20.0, static_cast<double>(i) / kDisplayBands);
        const double f1 = 1000.0 * std::pow(20.0, static_cast<double>(i + 1) / kDisplayBands);
        const auto b0 = static_cast<int>(std::lround(f0 * static_cast<double>(n_) / fs_));
        const auto b1 = static_cast<int>(std::lround(f1 * static_cast<double>(n_) / fs_));
        dispBin0_[static_cast<std::size_t>(i)] = std::clamp(b0, 0, static_cast<int>(bins_) - 1);
        dispBin1_[static_cast<std::size_t>(i)] = std::clamp(std::max(b1, b0 + 1), 1, static_cast<int>(bins_));
    }
    reset();
}

void HazeCore::reset() noexcept {
    for (auto& r : inRing_) std::fill(r.begin(), r.end(), 0.0f);
    for (auto& r : dryRing_) std::fill(r.begin(), r.end(), 0.0f);
    for (auto& r : corrRing_) std::fill(r.begin(), r.end(), 0.0);
    std::fill(spec_.begin(), spec_.end(), std::complex<double>{});
    std::fill(mag_.begin(), mag_.end(), 0.0f);
    std::fill(sm_.begin(), sm_.end(), 0.0f);
    std::fill(ldb_.begin(), ldb_.end(), 0.0f);
    std::fill(wide_.begin(), wide_.end(), -400.0);
    std::fill(crack_.begin(), crack_.end(), -400.0);
    std::fill(g_.begin(), g_.end(), 1.0f);
    std::fill(shim_.begin(), shim_.end(), 0.0f);
    std::fill(stPrev_.begin(), stPrev_.end(), 0.0);
    std::fill(stNext_.begin(), stNext_.end(), 0.0);
    std::fill(stAt_.begin(), stAt_.end(), 0);
    std::fill(floorDb_.begin(), floorDb_.end(), -120.0f);
    std::fill(bx_.begin(), bx_.end(), 0.0);
    std::fill(bl_.begin(), bl_.end(), 0.0);
    std::fill(phX_.begin(), phX_.end(), 0.0);
    std::fill(phL_.begin(), phL_.end(), 0.0);
    std::fill(scale_.begin(), scale_.end(), 1.0);
    std::fill(shimE_.begin(), shimE_.end(), 0.0);
    std::fill(hfE_.begin(), hfE_.end(), 0.0);
    shimSum_ = hfSum_ = 0.0;
    shimPos_ = 0;
    bIdx_ = 0;
    t_ = 0;
    framesSeen_ = 0;
    peakHold_ = -120.0f;
    inPeakDb_.store(-120.0f);
    redDb_.store(0.0f);
    budgetUsed_.store(0.0f);
    shimmer_.store(0.0f);
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
    dispIn_.fill(-120.0f);
    dispOut_.fill(-120.0f);
    dispFloor_.fill(-120.0f);
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
}

// ------------------------------------------------------------------------------------------------ newest frame
void HazeCore::analyzeFrame() noexcept {
    const std::uint64_t g = framesSeen_;
    const std::size_t sslot = static_cast<std::size_t>(g % static_cast<std::uint64_t>(kLookahead + 1));
    float* m = &M(g, 0);
    std::fill(m, m + bins_, 0.0f);
    const std::size_t start = static_cast<std::size_t>((t_ + 1) % n_);
    for (int c = 0; c < ch_; ++c) {
        const auto& ring = inRing_[static_cast<std::size_t>(c)];
        for (std::size_t i = 0; i < n_; ++i) buf_[i] = {static_cast<double>(ring[(start + i) % n_]) * win_[i], 0.0};
        fft_.forward(buf_.data());
        std::complex<double>* X = &spec_[(sslot * static_cast<std::size_t>(ch_) + static_cast<std::size_t>(c)) * bins_];
        for (std::size_t k = 0; k < bins_; ++k) {
            X[k] = buf_[k];
            m[k] += static_cast<float>(std::abs(buf_[k]) / static_cast<double>(ch_));
        }
    }
    // attack detector levels (app attackOnsets)
    {
        const std::size_t w0 = bin(150.0), w1 = bin(4000.0), c0 = bin(1000.0), c1 = bin(3500.0);
        double ew = 0.0, ec = 0.0;
        for (std::size_t k = w0; k < w1; ++k) {
            const double m2 = static_cast<double>(m[k]) * m[k];
            ew += m2;
            if (k >= c0 && k < c1) ec += m2;
        }
        wide_[static_cast<std::size_t>(g % kHist)] = 10.0 * std::log10(ew + kEps);
        crack_[static_cast<std::size_t>(g % kHist)] = 10.0 * std::log10(ec + kEps);
    }
    // 150 ms box-smoothed power, centred on frame g - boxHalf (all its frames are known now)
    if (g >= boxHalf_) {
        const std::uint64_t f = g - boxHalf_;
        const std::uint64_t lo = f >= boxHalf_ ? f - boxHalf_ : 0;
        float* s = &sm_[static_cast<std::size_t>(f % kHist) * bins_];
        const double cnt = static_cast<double>(g - lo + 1);
        for (std::size_t k = k0_; k < bins_; ++k) {
            double acc = 0.0;
            for (std::uint64_t i = lo; i <= g; ++i) {
                const double v = M(i, k);
                acc += v * v;
            }
            s[k] = static_cast<float>(acc / cnt);
        }
    }
    // light-smoothed level (dB) of frame g - 1
    if (g >= 1) {
        const std::uint64_t f = g - 1;
        float* l = &ldb_[static_cast<std::size_t>(f % kHist) * bins_];
        for (std::size_t k = k0_; k < bins_; ++k) {
            const double a = M(f >= 1 ? f - 1 : f, k), b = M(f, k), c = M(g, k);
            l[k] = static_cast<float>(10.0 * std::log10((a * a + 2.0 * b * b + c * c) * 0.25 + kEps));
        }
    }
}

// ------------------------------------------------------------------------------------------------ raw gains (frame u)
void HazeCore::rawGains(const Settings& s) noexcept {
    const std::uint64_t g = framesSeen_;
    const std::uint64_t u = g - kAhead;
    float* gr = &g_[static_cast<std::size_t>(u % 5) * bins_];
    float* sh = &shim_[static_cast<std::size_t>(u % 5) * bins_];
    std::fill(gr, gr + bins_, 1.0f);
    std::fill(sh, sh + bins_, 0.0f);
    // steadiness: recompute a 1/step slice of the bins over the last 2 s of levels (every bin at the start)
    if (g >= 1) {
        const std::uint64_t c = g - 1; // newest level frame
        const std::uint64_t lo = c >= 2 * half_ ? c - 2 * half_ : 0;
        const bool all = g < 2 * step_;
        for (std::size_t k = k0_; k < bins_; ++k) {
            if (!all && (k % step_) != static_cast<std::size_t>(g % step_)) continue;
            std::size_t nwin = 0;
            for (std::uint64_t f = lo; f <= c; ++f) scratch_[nwin++] = ldb_[static_cast<std::size_t>(f % kHist) * bins_ + k];
            const double p90 = percentileOf(scratch_.data(), nwin, 0.9);
            const double p10 = percentileOf(scratch_.data(), nwin, 0.1);
            const double v = std::clamp((12.0 - (p90 - p10)) / 2.0, 0.0, 1.0);
            const double now = stPrev_[k] + (stNext_[k] - stPrev_[k]) * std::min(1.0, static_cast<double>(g - stAt_[k]) / static_cast<double>(step_));
            stPrev_[k] = all ? v : now;
            stNext_[k] = v;
            stAt_[k] = g;
        }
    }
    const double depth = std::clamp(s.depth, 0.0, 1.0);
    if (depth <= 0.0) {
        shimmer_.store(0.0f, std::memory_order_relaxed);
        return;
    }
    const double floorGain = dbToLin(-12.0 * depth);
    const double overSub = 1.0 + depth;
    const double nScale = 2.5 * std::pow(10.0, s.thresholdDb / 10.0);
    const double focus = std::clamp(s.focusHz, 2000.0, 0.45 * fs_);
    const std::size_t kStart = std::max(k0_, bin(focus / 2.5));
    // transient preserve: 0.5 = app (decay 8..15 dB, attack +-2 frames); 0 = off; 1 = 4..10 dB
    const double tp = std::clamp(s.transient, 0.0, 1.0);
    const double decayLo = tp <= 0.5 ? 8.0 : 8.0 - 8.0 * (tp - 0.5);
    const double decayHi = tp <= 0.5 ? 15.0 : 15.0 - 10.0 * (tp - 0.5);
    const double decayWeight = tp <= 0.5 ? tp / 0.5 : 1.0;
    bool attack = false;
    if (tp > 0.0)
        for (std::uint64_t f = u >= 2 ? u - 2 : 0; f <= u + 2; ++f)
            if (f >= 2) {
                const std::size_t a = static_cast<std::size_t>(f % kHist), b = static_cast<std::size_t>((f - 2) % kHist);
                if (wide_[a] - wide_[b] > 3.0 || crack_[a] - crack_[b] > 6.0) attack = true;
            }
    const std::uint64_t mnLo = u + 1 >= 2 * half_ ? u + 1 - 2 * half_ : 0; // haze-floor window: 189 frames ending at u+1
    const std::uint64_t hLo = u >= 8 ? u - 8 : 0;
    const std::uint64_t tLo = u >= tail_ ? u - tail_ : 0;
    const float* mu = &M(u, 0);
    double eShim = 0.0, eHf = 0.0;
    for (std::size_t k = kStart; k < bins_; ++k) {
        const double hz = static_cast<double>(k) * fs_ / static_cast<double>(n_);
        const double w = ramp(hz, focus / 2.5, focus);
        if (w <= 0.0) continue;
        // haze floor (minimum statistics)
        double mn = 1e300;
        for (std::uint64_t f = mnLo; f <= u + 1; ++f) mn = std::min(mn, static_cast<double>(sm_[static_cast<std::size_t>(f % kHist) * bins_ + k]));
        const double P = static_cast<double>(mu[k]) * mu[k] + kEps, N = nScale * mn;
        floorDb_[k] = static_cast<float>(10.0 * std::log10(N + 1e-20) - 20.0 * std::log10(static_cast<double>(n_) / 4.0));
        // HPSS: median over +-8 frames (time) and +-8 bins (frequency)
        std::size_t nh = 0;
        for (std::uint64_t f = hLo; f <= u + 8; ++f) scratch_[nh++] = M(f, k);
        const double H = medianOf(scratch_.data(), nh) + kEps;
        std::size_t np = 0;
        for (std::size_t j = k >= 8 ? k - 8 : 0; j <= std::min(bins_ - 1, k + 8); ++j) scratch_[np++] = mu[j];
        const double Pp = medianOf(scratch_.data(), np) + kEps;
        const double d = std::log2(H / Pp);
        const double hw = std::clamp(d, 0.0, 1.0);
        // tonality: bin over the median of its +-4 neighbours
        std::size_t nt = 0;
        for (std::size_t j = k >= 4 ? k - 4 : 0; j <= std::min(bins_ - 1, k + 4); ++j) nb_[nt++] = mu[j];
        const double tonal = std::clamp((mu[k] / (medianOf(nb_.data(), nt) + kEps) - 1.5) / 1.5, 0.0, 1.0);
        // decay protection: the bin rose well above the floor within the last 150 ms
        double recentDb = -400.0;
        for (std::uint64_t f = tLo; f <= u; ++f) recentDb = std::max(recentDb, static_cast<double>(ldb_[static_cast<std::size_t>(f % kHist) * bins_ + k]));
        const double riseDb = recentDb - 10.0 * std::log10(N + kEps);
        const double decay = decayWeight * std::clamp((riseDb - decayLo) / (decayHi - decayLo), 0.0, 1.0);
        const double protect = std::max({hw, std::clamp(-d, 0.0, 1.0), tonal, decay});
        const double sub = std::max(floorGain * floorGain, 1.0 - overSub * N / P);
        const double steadyNow = s.autoMode ? stPrev_[k] + (stNext_[k] - stPrev_[k]) * std::min(1.0, static_cast<double>(g - stAt_[k]) / static_cast<double>(step_))
                                            : 1.0;
        double gain = 1.0 - w * steadyNow * (1.0 - protect) * (1.0 - std::sqrt(sub));
        // metallic shimmer: an isolated sparkle well above the harmonic and percussive estimates that dies within 65-85 ms
        const double Mk = mu[k] + kEps, ref = std::max(H, Pp);
        double later = 0.0;
        for (std::uint64_t f = u + 6; f <= u + 8; ++f) later = std::max(later, static_cast<double>(M(f, k)));
        const double pwt = std::clamp(-d, 0.0, 1.0);
        eHf += P;
        if (Mk > 2.0 * ref && pwt < 0.5 && later < 0.5 * Mk && !attack) {
            const double gs = 2.0 * ref / Mk;
            const double before = std::clamp(gain, dbToLin(-18.0), 1.0);
            gain *= 1.0 - depth * w * (1.0 - std::max(gs, dbToLin(-12.0)));
            const double after = std::clamp(gain, dbToLin(-18.0), 1.0);
            eShim += P * (before * before - after * after);
            sh[k] = 1.0f;
        }
        gr[k] = static_cast<float>(std::clamp(gain, dbToLin(-18.0), 1.0));
    }
    shimSum_ = std::max(0.0, shimSum_ - shimE_[shimPos_] + eShim);
    hfSum_ = std::max(0.0, hfSum_ - hfE_[shimPos_] + eHf);
    shimE_[shimPos_] = eShim;
    hfE_[shimPos_] = eHf;
    shimPos_ = (shimPos_ + 1) % shimE_.size();
    shimmer_.store(static_cast<float>(hfSum_ > 1e-20 ? std::clamp(shimSum_ / hfSum_, 0.0, 1.0) : 0.0), std::memory_order_relaxed);
}

// ------------------------------------------------------------------------------------------------ smoothing + synthesis (frame t)
void HazeCore::synthesize(const Settings& s) noexcept {
    const std::uint64_t g = framesSeen_;
    const std::uint64_t t = g - kLookahead;
    const std::uint64_t u = g - kAhead; // newest raw gains = t + 2
    const int r = std::clamp(s.smoothRadius, 0, 2);
    const double depth = std::clamp(s.depth, 0.0, 1.0);
    const float* gt = &g_[static_cast<std::size_t>(t % 5) * bins_];
    const float* m = &M(t, 0);
    bool any = false;
    // app smoothGains: mean in dB over the (2r+1) x (2r+1) neighbourhood; may only soften the raw decision
    for (std::size_t k = 0; k < bins_; ++k) {
        double gk = gt[k];
        if (depth > 0.0 && r > 0) {
            double sdb = 0.0;
            int cnt = 0;
            for (int df = -r; df <= r; ++df) {
                if (df < 0 && t < static_cast<std::uint64_t>(-df)) continue;
                const std::uint64_t f = t + static_cast<std::uint64_t>(static_cast<std::int64_t>(df));
                if (f > u) continue;
                const float* gf = &g_[static_cast<std::size_t>(f % 5) * bins_];
                for (int dk = -r; dk <= r; ++dk) {
                    const long kk = static_cast<long>(k) + dk;
                    if (kk < 0 || kk >= static_cast<long>(bins_)) continue;
                    sdb += 20.0 * std::log10(static_cast<double>(gf[static_cast<std::size_t>(kk)]));
                    ++cnt;
                }
            }
            gk = std::min(1.0, std::max(gk, std::pow(10.0, sdb / std::max(1, cnt) / 20.0)));
        }
        gain_[k] = depth > 0.0 ? gk : 1.0;
    }
    // AUTO CLEAN: scale the cut (in dB) per 1/3-octave band so no band loses more than BUDGET LIMIT over 4 s
    std::fill(fx_.begin(), fx_.end(), 0.0);
    std::fill(fl_.begin(), fl_.end(), 0.0);
    for (std::size_t k = 0; k < bins_; ++k) {
        const int bb = band_[k];
        if (bb < 0) continue;
        const double e = static_cast<double>(m[k]) * m[k];
        fx_[static_cast<std::size_t>(bb)] += e;
        fl_[static_cast<std::size_t>(bb)] += e * (1.0 - gain_[k] * gain_[k]);
    }
    double used = 0.0;
    {
        const std::size_t slot = bIdx_ % phraseFrames_;
        for (std::size_t bb = 0; bb < nb_bands_; ++bb) {
            const std::size_t i = slot * nb_bands_ + bb;
            phX_[bb] = std::max(0.0, phX_[bb] - bx_[i] + fx_[bb]);
            phL_[bb] = std::max(0.0, phL_[bb] - bl_[i] + fl_[bb]);
            bx_[i] = fx_[bb];
            bl_[i] = fl_[bb];
            const double lossDb = phX_[bb] > 1e-20 ? -10.0 * std::log10(std::max(1e-12, 1.0 - std::min(phL_[bb] / phX_[bb], 0.999999))) : 0.0;
            scale_[bb] = s.budget && s.budgetDb > 0.0 && lossDb > s.budgetDb ? s.budgetDb / lossDb : 1.0;
            if (s.budgetDb > 0.0) used = std::max(used, lossDb * scale_[bb] / s.budgetDb);
        }
        ++bIdx_;
    }
    const double mix = std::clamp(s.mix, 0.0, 1.0);
    double eIn = 0.0, eOut = 0.0;
    const std::size_t r0 = bin(2000.0);
    for (std::size_t k = 0; k < bins_; ++k) {
        double gk = gain_[k];
        const int bb = band_[k];
        if (s.budget && bb >= 0 && gk < 1.0) gk = std::pow(gk, scale_[static_cast<std::size_t>(bb)]);
        gk = 1.0 + mix * (gk - 1.0);
        gain_[k] = gk;
        if (gk < 1.0) any = true;
        if (k >= r0) {
            const double e = static_cast<double>(m[k]) * m[k];
            eIn += e;
            eOut += e * gk * gk;
        }
    }
    redDb_.store(static_cast<float>(eIn > 1e-20 ? std::max(0.0, -10.0 * std::log10(std::max(eOut, 1e-30) / eIn)) : 0.0), std::memory_order_relaxed);
    budgetUsed_.store(static_cast<float>(s.budget ? used : 0.0), std::memory_order_relaxed);
    if (any) {
        const std::size_t sslot = static_cast<std::size_t>(t % static_cast<std::uint64_t>(kLookahead + 1));
        const std::uint64_t frameStart = (t + 1) * hop_ >= n_ ? (t + 1) * hop_ - n_ : 0;
        const std::size_t skip = (t + 1) * hop_ >= n_ ? 0 : static_cast<std::size_t>(n_ - (t + 1) * hop_);
        for (int c = 0; c < ch_; ++c) {
            const std::complex<double>* X = &spec_[(sslot * static_cast<std::size_t>(ch_) + static_cast<std::size_t>(c)) * bins_];
            std::fill(buf_.begin(), buf_.end(), std::complex<double>{});
            for (std::size_t k = 0; k < bins_; ++k)
                if (gain_[k] < 1.0) buf_[k] = X[k] * (gain_[k] - 1.0);
            for (std::size_t k = 1; k < n_ / 2; ++k) buf_[n_ - k] = std::conj(buf_[k]);
            buf_[0] = {buf_[0].real(), 0.0};
            buf_[n_ / 2] = {buf_[n_ / 2].real(), 0.0};
            fft_.inverse(buf_.data());
            auto& acc = corrRing_[static_cast<std::size_t>(c)];
            for (std::size_t i = skip; i < n_; ++i) {
                const std::uint64_t abs = frameStart + (i - skip);
                acc[static_cast<std::size_t>(abs % ringLen_)] += buf_[i].real() * win_[i] / kOlaNorm;
            }
        }
    }
    // display: frame t in / out, haze floor (as last estimated)
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
    const double norm = static_cast<double>(n_) / 4.0;
    for (int i = 0; i < kDisplayBands; ++i) {
        double ei = 0.0, eo = 0.0, fl = -400.0;
        const auto b0 = static_cast<std::size_t>(dispBin0_[static_cast<std::size_t>(i)]);
        const auto b1 = static_cast<std::size_t>(dispBin1_[static_cast<std::size_t>(i)]);
        for (std::size_t k = b0; k < b1 && k < bins_; ++k) {
            ei = std::max(ei, static_cast<double>(m[k]));
            eo = std::max(eo, static_cast<double>(m[k]) * gain_[k]);
            fl = std::max(fl, static_cast<double>(floorDb_[k]));
        }
        dispIn_[static_cast<std::size_t>(i)] = static_cast<float>(20.0 * std::log10(ei / norm + 1e-9));
        dispOut_[static_cast<std::size_t>(i)] = static_cast<float>(20.0 * std::log10(eo / norm + 1e-9));
        dispFloor_[static_cast<std::size_t>(i)] = static_cast<float>(fl);
    }
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
}

bool HazeCore::readDisplay(std::array<float, kDisplayBands>& inDb, std::array<float, kDisplayBands>& outDb,
                           std::array<float, kDisplayBands>& floorDb) const noexcept {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const std::uint32_t s0 = dispSeq_.load(std::memory_order_acquire);
        if (s0 & 1u) continue;
        inDb = dispIn_;
        outDb = dispOut_;
        floorDb = dispFloor_;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (dispSeq_.load(std::memory_order_acquire) == s0) return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ audio
void HazeCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                       bool bypass) noexcept {
    const int ch = std::min(channels, ch_);
    float blockPeak = 0.0f;
    float xs[8];
    for (int i = 0; i < frames; ++i) {
        for (int c = 0; c < ch && c < 8; ++c) {
            xs[c] = in[c][i];
            blockPeak = std::max(blockPeak, std::abs(xs[c]));
        }
        const std::size_t ip = static_cast<std::size_t>(t_ % n_);
        const std::size_t rp = static_cast<std::size_t>(t_ % ringLen_);
        for (int c = 0; c < ch_; ++c) {
            const float x = xs[std::min(c, ch - 1)];
            inRing_[static_cast<std::size_t>(c)][ip] = x;
            dryRing_[static_cast<std::size_t>(c)][rp] = x;
        }
        if ((t_ + 1) % hop_ == 0) {
            analyzeFrame();
            if (framesSeen_ >= static_cast<std::uint64_t>(kAhead)) rawGains(s);
            if (framesSeen_ >= static_cast<std::uint64_t>(kLookahead)) synthesize(s);
            ++framesSeen_;
        }
        const bool ready = t_ >= latency_;
        const std::size_t op = ready ? static_cast<std::size_t>((t_ - latency_) % ringLen_) : 0;
        for (int c = 0; c < ch; ++c) {
            float y = 0.0f;
            if (ready) {
                auto& acc = corrRing_[static_cast<std::size_t>(c)];
                const float dry = dryRing_[static_cast<std::size_t>(c)][op];
                const double corr = acc[op];
                acc[op] = 0.0;
                if (bypass) y = dry;
                else if (listen) y = static_cast<float>(-corr);
                else y = corr == 0.0 ? dry : static_cast<float>(static_cast<double>(dry) + corr);
            }
            out[c][i] = y;
        }
        for (int c = ch; c < ch_; ++c)
            if (ready) corrRing_[static_cast<std::size_t>(c)][op] = 0.0;
        ++t_;
    }
    const float pdb = blockPeak > 0.0f ? 20.0f * std::log10(blockPeak) : -120.0f;
    peakHold_ = std::max(pdb, peakHold_ - 20.0f * static_cast<float>(frames) / static_cast<float>(fs_));
    inPeakDb_.store(peakHold_, std::memory_order_relaxed);
}

} // namespace hem::haze
