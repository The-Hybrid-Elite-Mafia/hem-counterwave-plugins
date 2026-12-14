// HEM Resonance Guard - streaming port of CounterWave stage 4 (dynamic resonance control).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ResonanceCore.h"

#include <algorithm>
#include <cmath>

namespace hem::res {

namespace {
constexpr double kEps = 1e-12;            // app kEps
constexpr double kOlaNorm = 1.5;          // sum of squared periodic Hann windows at hop N/4
constexpr double kPhraseSec = 4.0;        // budget window

std::size_t fftSizeFor(double fs) { // same rule as the app (AutoChain.cpp)
    std::size_t n = 512;
    while (static_cast<double>(n) < 2048.0 * fs / 48000.0 * 0.75) n <<= 1;
    return n;
}
} // namespace

std::size_t ResonanceCore::bin(double hz) const noexcept { // app hzToBin
    return std::min(bins_ - 1, static_cast<std::size_t>(std::lround(hz * static_cast<double>(n_) / fs_)));
}

void ResonanceCore::bandBins(Band b, std::size_t& k0, std::size_t& k1) const noexcept {
    double lo = 2000.0, hi = 12000.0; // app
    switch (b) {
    case Band::All: break;
    case Band::Low: lo = 2000.0; hi = 4000.0; break;
    case Band::Mid: lo = 4000.0; hi = 8000.0; break;
    case Band::High: lo = 8000.0; hi = 12000.0; break;
    case Band::Wide: lo = 500.0; hi = 16000.0; break;
    }
    hi = std::min(hi, 0.45 * fs_);
    k0 = std::max<std::size_t>(3, bin(lo));
    k1 = std::min(bins_ - 3, bin(hi));
}

void ResonanceCore::prepare(double sampleRate, int channels, int halfWindow) {
    fs_ = sampleRate;
    ch_ = std::clamp(channels, 1, 8);
    L_ = std::clamp(halfWindow, 1, kMaxHalf);
    n_ = fftSizeFor(fs_);
    hop_ = n_ / 4;
    bins_ = n_ / 2 + 1;
    latency_ = n_ - 1 + static_cast<std::size_t>(L_) * hop_;
    hist_ = static_cast<std::size_t>(2 * L_ + 1);
    fft_.prepare(n_);
    win_ = rt::hannPeriodic(n_);
    ringLen_ = latency_ + 1;
    inRing_.assign(static_cast<std::size_t>(ch_), std::vector<float>(n_, 0.0f));
    dryRing_.assign(static_cast<std::size_t>(ch_), std::vector<float>(ringLen_, 0.0f));
    corrRing_.assign(static_cast<std::size_t>(ch_), std::vector<double>(ringLen_, 0.0));
    const std::size_t S = static_cast<std::size_t>(L_ + 1);
    spec_.assign(S * static_cast<std::size_t>(ch_) * bins_, {});
    mag_.assign(S * bins_, 0.0f);
    flag_.assign(hist_ * bins_, 0);
    isPeak_.assign(hist_ * bins_, 0);
    excess_.assign(hist_ * bins_, 0.0f);
    sdb_.assign(bins_, 0.0);
    win2_.reserve(bins_);
    win2_.assign(bins_, 0.0);
    cut_.assign(bins_, 0.0);
    rel_.assign(bins_, 0.0);
    relRaw_.assign(bins_, 0.0);
    held_.assign(bins_, 0.0);
    gain_.assign(bins_, 1.0);
    peaks_.reserve(bins_);
    buf_.assign(n_, {});
    // budget bands: 1/3 octave, centres 25 Hz x 2^(k/3), 400 Hz .. 16.5 kHz (covers every BAND SELECT range)
    band_.assign(bins_, -1);
    nb_ = 0;
    for (int k = 0;; ++k) {
        const double c = 25.0 * std::pow(2.0, k / 3.0);
        if (c > 16500.0 || c * std::pow(2.0, 1.0 / 6.0) > 0.5 * fs_) break;
        if (c < 400.0) continue;
        const double lo = c * std::pow(2.0, -1.0 / 6.0), hi = c * std::pow(2.0, 1.0 / 6.0);
        for (std::size_t i = 0; i < bins_; ++i) {
            const double hz = static_cast<double>(i) * fs_ / static_cast<double>(n_);
            if (hz >= lo && hz < hi) band_[i] = static_cast<int>(nb_);
        }
        ++nb_;
    }
    phraseFrames_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(kPhraseSec * fs_ / static_cast<double>(hop_))));
    bx_.assign(phraseFrames_ * nb_, 0.0);
    bl_.assign(phraseFrames_ * nb_, 0.0);
    phX_.assign(nb_, 0.0);
    phL_.assign(nb_, 0.0);
    fx_.assign(nb_, 0.0);
    fl_.assign(nb_, 0.0);
    scale_.assign(nb_, 1.0);
    // display bands
    dispBin0_.assign(kDisplayBands, 0);
    dispBin1_.assign(kDisplayBands, 0);
    for (int i = 0; i < kDisplayBands; ++i) {
        const double f0 = 20.0 * std::pow(1000.0, static_cast<double>(i) / kDisplayBands);
        const double f1 = 20.0 * std::pow(1000.0, static_cast<double>(i + 1) / kDisplayBands);
        const auto b0 = static_cast<int>(std::lround(f0 * static_cast<double>(n_) / fs_));
        const auto b1 = static_cast<int>(std::lround(f1 * static_cast<double>(n_) / fs_));
        dispBin0_[static_cast<std::size_t>(i)] = std::clamp(b0, 0, static_cast<int>(bins_) - 1);
        dispBin1_[static_cast<std::size_t>(i)] = std::clamp(std::max(b1, b0 + 1), 1, static_cast<int>(bins_));
    }
    reset();
}

void ResonanceCore::reset() noexcept {
    for (auto& r : inRing_) std::fill(r.begin(), r.end(), 0.0f);
    for (auto& r : dryRing_) std::fill(r.begin(), r.end(), 0.0f);
    for (auto& r : corrRing_) std::fill(r.begin(), r.end(), 0.0);
    std::fill(spec_.begin(), spec_.end(), std::complex<double>{});
    std::fill(mag_.begin(), mag_.end(), 0.0f);
    std::fill(flag_.begin(), flag_.end(), 0);
    std::fill(isPeak_.begin(), isPeak_.end(), 0);
    std::fill(excess_.begin(), excess_.end(), 0.0f);
    std::fill(cut_.begin(), cut_.end(), 0.0);
    std::fill(rel_.begin(), rel_.end(), 0.0);
    std::fill(relRaw_.begin(), relRaw_.end(), 0.0);
    std::fill(held_.begin(), held_.end(), 0.0);
    std::fill(gain_.begin(), gain_.end(), 1.0);
    std::fill(bx_.begin(), bx_.end(), 0.0);
    std::fill(bl_.begin(), bl_.end(), 0.0);
    std::fill(phX_.begin(), phX_.end(), 0.0);
    std::fill(phL_.begin(), phL_.end(), 0.0);
    std::fill(scale_.begin(), scale_.end(), 1.0);
    bIdx_ = 0;
    t_ = 0;
    framesSeen_ = 0;
    peakHold_ = -120.0f;
    wasLocked_ = false;
    inPeakDb_.store(-120.0f);
    grDb_.store(0.0f);
    budgetUsed_.store(0.0f);
    count_.store(0);
    framesCut_.store(0);
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
    dispSpec_.fill(-120.0f);
    dispGain_.fill(0.0f);
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
}

// ------------------------------------------------------------------------------------------------ pass 1 (newest frame)
void ResonanceCore::analyzeFrame(const Settings& s) noexcept {
    const std::uint64_t g = framesSeen_;
    const std::size_t S = static_cast<std::size_t>(L_ + 1);
    const std::size_t sslot = static_cast<std::size_t>(g % S);
    float* m = &mag_[sslot * bins_];
    std::fill(m, m + bins_, 0.0f);
    const std::size_t start = static_cast<std::size_t>((t_ + 1) % n_);
    std::vector<double>& mm = cut_; // scratch for the double-precision linked magnitude (cut_ is rebuilt in pass 2)
    std::fill(mm.begin(), mm.end(), 0.0);
    for (int c = 0; c < ch_; ++c) {
        const auto& ring = inRing_[static_cast<std::size_t>(c)];
        for (std::size_t i = 0; i < n_; ++i) buf_[i] = {static_cast<double>(ring[(start + i) % n_]) * win_[i], 0.0};
        fft_.forward(buf_.data());
        std::complex<double>* X = &spec_[(sslot * static_cast<std::size_t>(ch_) + static_cast<std::size_t>(c)) * bins_];
        for (std::size_t k = 0; k < bins_; ++k) {
            X[k] = buf_[k];
            mm[k] += std::abs(buf_[k]) / static_cast<double>(ch_);
        }
    }
    for (std::size_t k = 0; k < bins_; ++k) m[k] = static_cast<float>(mm[k]);

    const std::size_t h = static_cast<std::size_t>(g % hist_);
    unsigned char* fl = &flag_[h * bins_];
    unsigned char* pk = &isPeak_[h * bins_];
    float* ex = &excess_[h * bins_];
    std::fill(fl, fl + bins_, 0);
    std::fill(pk, pk + bins_, 0);
    std::fill(ex, ex + bins_, 0.0f);
    std::size_t k0 = 0, k1 = 0;
    bandBins(s.band, k0, k1);
    if (k1 <= k0) return;
    const double span = std::pow(2.0, 1.0 / 3.0);
    const std::size_t p0 = std::max<std::size_t>(3, static_cast<std::size_t>(static_cast<double>(k0) / span) - 1);
    const std::size_t p1 = std::min(bins_ - 3, static_cast<std::size_t>(static_cast<double>(k1) * span) + 1);
    for (std::size_t k = 0; k < bins_; ++k) sdb_[k] = 20.0 * std::log10(mm[k] + kEps);
    peaks_.clear();
    for (std::size_t k = p0; k < p1; ++k)
        if (sdb_[k] >= sdb_[k - 1] && sdb_[k] >= sdb_[k + 1] && sdb_[k] >= sdb_[k - 2] && sdb_[k] >= sdb_[k + 2]) peaks_.push_back(k);
    for (std::size_t k : peaks_) {
        if (k < k0 || k >= k1) continue;
        pk[k] = 1;
        const std::size_t lo = std::max<std::size_t>(1, static_cast<std::size_t>(static_cast<double>(k) / span));
        const std::size_t hi = std::min(bins_ - 1, static_cast<std::size_t>(static_cast<double>(k) * span) + 1);
        double other = -400.0;
        for (std::size_t j : peaks_)
            if (j >= lo && j <= hi && (j > k ? j - k : k - j) > 3) other = std::max(other, sdb_[j]);
        const std::size_t wn = hi - lo + 1;
        for (std::size_t j = 0; j < wn; ++j) win2_[j] = sdb_[lo + j];
        auto mid = win2_.begin() + static_cast<std::ptrdiff_t>(wn / 2);
        std::nth_element(win2_.begin(), mid, win2_.begin() + static_cast<std::ptrdiff_t>(wn));
        const double med = *mid;
        if (sdb_[k] - other > s.thresholdDb && sdb_[k] - med > s.medianMarginDb) {
            fl[k] = 1;
            ex[k] = static_cast<float>(sdb_[k] - std::max(other, med));
        }
    }
}

// ------------------------------------------------------------------------------------------------ pass 2 + synthesis
void ResonanceCore::decideAndSynthesize(const Settings& s) noexcept {
    const std::uint64_t g = framesSeen_;            // newest analysed frame
    const std::uint64_t t = g - static_cast<std::uint64_t>(L_); // frame decided now
    const std::size_t th = static_cast<std::size_t>(t % hist_);
    const std::size_t S = static_cast<std::size_t>(L_ + 1);
    const float* m = &mag_[static_cast<std::size_t>(t % S) * bins_];
    std::fill(cut_.begin(), cut_.end(), 0.0);
    std::size_t k0 = 0, k1 = 0;
    bandBins(s.band, k0, k1);
    const double depth = std::clamp(s.depth, 0.0, 1.0);
    const double w = std::clamp(s.widthBins, 0.0, 3.0);
    if (!s.lock && depth > 0.0 && k1 > k0) {
        const std::uint64_t a = t >= static_cast<std::uint64_t>(L_) ? t - static_cast<std::uint64_t>(L_) : 0;
        const std::uint64_t b = std::min(g, t + static_cast<std::uint64_t>(L_));
        const unsigned char* pkT = &isPeak_[th * bins_];
        const int need = 2 * L_ + 1;
        for (std::size_t k = k0; k < k1; ++k) {
            if (!pkT[k]) continue;
            int c = 0;
            double sum = 0.0;
            for (std::uint64_t f = a; f <= b; ++f) {
                const std::size_t fh = static_cast<std::size_t>(f % hist_);
                const unsigned char* fl = &flag_[fh * bins_];
                const float* ex = &excess_[fh * bins_];
                int any = 0;
                double e = 0.0;
                for (std::size_t j = k - 1; j <= k + 1; ++j)
                    if (fl[j]) { any = 1; e = std::max(e, static_cast<double>(ex[j])); }
                c += any;
                sum += e;
            }
            if (c * 2 < need) continue;
            const double cdb = depth * std::clamp(sum / c - 3.0, 0.0, 12.0);
            cut_[k] = std::max(cut_[k], cdb);
            for (int d = 1; d <= 3; ++d) {
                const double wt = std::max(0.0, 1.0 - d / (w + 1.0));
                if (wt <= 0.0) break;
                if (k >= static_cast<std::size_t>(d)) cut_[k - static_cast<std::size_t>(d)] = std::max(cut_[k - static_cast<std::size_t>(d)], wt * cdb);
                if (k + static_cast<std::size_t>(d) < bins_) cut_[k + static_cast<std::size_t>(d)] = std::max(cut_[k + static_cast<std::size_t>(d)], wt * cdb);
            }
        }
    }
    // release (app: x0.85 per frame), budget scaling per 1/3-octave band, LOCK
    const double r = std::clamp(s.release, 0.0, 0.99);
    if (s.lock && !wasLocked_) held_ = rel_;
    wasLocked_ = s.lock;
    for (std::size_t k = 0; k < bins_; ++k) {
        relRaw_[k] = std::max(cut_[k], relRaw_[k] * r);
        const int bb = band_[k];
        const double sc = bb >= 0 ? scale_[static_cast<std::size_t>(bb)] : 1.0;
        rel_[k] = s.lock ? held_[k] : std::max(cut_[k] * sc, rel_[k] * r);
    }
    if (depth <= 0.0) {
        std::fill(rel_.begin(), rel_.end(), 0.0);
        std::fill(relRaw_.begin(), relRaw_.end(), 0.0);
    }
    bool any = false;
    double maxCut = 0.0;
    for (std::size_t k = 0; k < bins_; ++k) {
        const double c = depth > 0.0 ? rel_[k] : 0.0;
        if (c > 0.01) { // app: a cut below 0.01 dB is not applied
            gain_[k] = std::pow(10.0, -c / 20.0);
            any = true;
            maxCut = std::max(maxCut, c);
        } else {
            gain_[k] = 1.0;
        }
    }
    // budget bookkeeping on the unscaled cut (no feedback): energy removed beyond the ringing peaks' own excess
    std::fill(fx_.begin(), fx_.end(), 0.0);
    std::fill(fl_.begin(), fl_.end(), 0.0);
    const unsigned char* flT = &flag_[th * bins_];
    const float* exT = &excess_[th * bins_];
    for (std::size_t k = 0; k < bins_; ++k) {
        const int bb = band_[k];
        if (bb < 0) continue;
        const double e = static_cast<double>(m[k]) * m[k];
        fx_[static_cast<std::size_t>(bb)] += e;
        if (relRaw_[k] > 0.01 && depth > 0.0) {
            const double removed = e * (1.0 - std::pow(10.0, -relRaw_[k] / 10.0));
            const double credit = flT[k] ? e * (1.0 - std::pow(10.0, -static_cast<double>(exT[k]) / 10.0)) : 0.0;
            fl_[static_cast<std::size_t>(bb)] += std::max(0.0, removed - credit);
        }
    }
    double used = 0.0;
    {
        const std::size_t slot = bIdx_ % phraseFrames_;
        for (std::size_t bb = 0; bb < nb_; ++bb) {
            const std::size_t i = slot * nb_ + bb;
            phX_[bb] = std::max(0.0, phX_[bb] - bx_[i] + fx_[bb]);
            phL_[bb] = std::max(0.0, phL_[bb] - bl_[i] + fl_[bb]);
            bx_[i] = fx_[bb];
            bl_[i] = fl_[bb];
            const double lossDb = phX_[bb] > 1e-20 ? -10.0 * std::log10(std::max(1e-12, 1.0 - std::min(phL_[bb] / phX_[bb], 0.999999))) : 0.0;
            const double sc = s.budgetDb > 0.0 && lossDb > s.budgetDb ? s.budgetDb / lossDb : 1.0;
            scale_[bb] = sc;
            if (s.budgetDb > 0.0) used = std::max(used, lossDb * sc / s.budgetDb);
        }
        ++bIdx_;
    }
    int count = 0;
    for (std::size_t k = 1; k + 1 < bins_; ++k)
        if (rel_[k] > 1.0 && depth > 0.0 && rel_[k] >= rel_[k - 1] && rel_[k] > rel_[k + 1]) ++count;
    grDb_.store(static_cast<float>(maxCut), std::memory_order_relaxed);
    budgetUsed_.store(static_cast<float>(used), std::memory_order_relaxed);
    count_.store(count, std::memory_order_relaxed);
    if (any) framesCut_.fetch_add(1, std::memory_order_relaxed);

    // correction = ISTFT(X_t x (g - 1)), written at frame t's position
    if (any) {
        const std::size_t sslot = static_cast<std::size_t>(t % S);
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
    // display: spectrum of frame t (dBFS for a sine) and the gain applied
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
    for (int i = 0; i < kDisplayBands; ++i) {
        double e = 0.0, gmin = 1.0;
        const auto b0 = static_cast<std::size_t>(dispBin0_[static_cast<std::size_t>(i)]);
        const auto b1 = static_cast<std::size_t>(dispBin1_[static_cast<std::size_t>(i)]);
        for (std::size_t k = b0; k < b1 && k < bins_; ++k) {
            e = std::max(e, static_cast<double>(m[k]));
            gmin = std::min(gmin, gain_[k]);
        }
        dispSpec_[static_cast<std::size_t>(i)] = static_cast<float>(20.0 * std::log10(e / (static_cast<double>(n_) / 4.0) + 1e-9));
        dispGain_[static_cast<std::size_t>(i)] = static_cast<float>(20.0 * std::log10(gmin));
    }
    dispSeq_.fetch_add(1, std::memory_order_acq_rel);
}

bool ResonanceCore::readDisplay(std::array<float, kDisplayBands>& specDb, std::array<float, kDisplayBands>& gainDb) const noexcept {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const std::uint32_t s0 = dispSeq_.load(std::memory_order_acquire);
        if (s0 & 1u) continue;
        specDb = dispSpec_;
        gainDb = dispGain_;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (dispSeq_.load(std::memory_order_acquire) == s0) return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ audio
void ResonanceCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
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
            analyzeFrame(s);
            if (framesSeen_ >= static_cast<std::uint64_t>(L_)) decideAndSynthesize(s);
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
                else if (listen) y = static_cast<float>(-corr); // what is removed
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

} // namespace hem::res
