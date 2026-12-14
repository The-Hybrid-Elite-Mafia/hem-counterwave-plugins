// HEM Sibilance Zero - streaming port of the CounterWave shaped sibilance stage.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SibilanceCore.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::sib {

namespace {
constexpr double kEps = 1e-12;
constexpr std::size_t kMedFrames = 128;   // running median / usual-level window (app: +-64 frames)
constexpr std::size_t kHarmFrames = 17;   // HPSS time median length (app: 17, centred; here causal)
constexpr long kFreqHalf = 8;             // HPSS frequency median +-8 bins (app: 17)

double ramp(double f, double a, double b) {
    if (f <= a) return 0.0;
    if (f >= b) return 1.0;
    return 0.5 - 0.5 * std::cos(std::numbers::pi * (f - a) / (b - a));
}

std::size_t fftSizeFor(double fs) { // same rule as the app (AutoChain.cpp)
    std::size_t n = 512;
    while (static_cast<double>(n) < 2048.0 * fs / 48000.0 * 0.75) n <<= 1;
    return n;
}

template <class T> T medianOf(T* v, std::size_t n) noexcept {
    T* mid = v + n / 2;
    std::nth_element(v, mid, v + n);
    return *mid;
}
} // namespace

std::size_t SibilanceCore::bin(double hz) const noexcept {
    return std::min(bins_ - 1, static_cast<std::size_t>(std::lround(hz * static_cast<double>(n_) / fs_)));
}

void SibilanceCore::prepare(double sampleRate, int channels, int lookaheadFrames) {
    fs_ = sampleRate;
    ch_ = std::clamp(channels, 1, 8);
    L_ = std::clamp(lookaheadFrames, 1, kMaxLookahead);
    n_ = fftSizeFor(fs_);
    hop_ = n_ / 4;
    bins_ = n_ / 2 + 1;
    latency_ = n_ - 1 + static_cast<std::size_t>(L_) * hop_;
    fft_.prepare(n_);
    win_ = rt::hannPeriodic(n_);
    ringLen_ = latency_ + 1;
    inRing_.assign(static_cast<std::size_t>(ch_), std::vector<float>(n_, 0.0f));
    dryRing_.assign(static_cast<std::size_t>(ch_), std::vector<float>(ringLen_, 0.0f));
    corrRing_.assign(static_cast<std::size_t>(ch_), std::vector<double>(ringLen_, 0.0));
    mag_.assign(kHist * bins_, 0.0f);
    spec_.assign(static_cast<std::size_t>(kMaxLookahead + 1) * static_cast<std::size_t>(ch_) * bins_, {});
    edb_.assign(kHist, -400.0);
    harm_.assign(kHist, 0.0);
    voiced_.assign(kHist, 0.0);
    vlev_.assign(kHist, -400.0);
    onset_.assign(kHist, 0);
    wideDb_.assign(kHist, -400.0);
    crackDb_.assign(kHist, -400.0);
    cutRaw_.assign(kHist, 0.0);
    // bins: widest band the knobs allow (FREQUENCY 4.5..8 kHz -> taper from 4 kHz; top taper to 13 kHz)
    a_ = bin(4000.0);
    b_ = bin(13000.0);
    nbBand_ = b_ > a_ ? b_ - a_ : 0;
    usualDb_.assign(kHist * nbBand_, 0.0);
    usualSum_.assign(nbBand_, 0.0);
    v0_ = bin(150.0);
    v1_ = bin(1000.0);
    w0_ = bin(150.0);
    w1_ = bin(4000.0);
    c0_ = bin(1000.0);
    c1_ = bin(3500.0);
    buf_.assign(n_, {});
    gain_.assign(bins_, 1.0);
    scratch_.assign(std::max<std::size_t>(kMedFrames + 8, 64), 0.0);
    H_.assign(bins_, 0.0);
    P_.assign(bins_, 0.0);
    med_.assign(64, 0.0f);
    // budget bands: 1/3 octave, centres 25 Hz x 2^(k/3), 4 to 16.5 kHz (same as the app)
    band_.assign(bins_, -1);
    nb_ = 0;
    for (int k = 0;; ++k) {
        const double c = 25.0 * std::pow(2.0, k / 3.0);
        if (c > 16500.0 || c * std::pow(2.0, 1.0 / 6.0) > 0.5 * fs_) break;
        if (c < 4000.0) continue;
        const double lo = c * std::pow(2.0, -1.0 / 6.0), hi = c * std::pow(2.0, 1.0 / 6.0);
        for (std::size_t i = 0; i < bins_; ++i) {
            const double hz = static_cast<double>(i) * fs_ / static_cast<double>(n_);
            if (hz >= lo && hz < hi) band_[i] = static_cast<int>(nb_);
        }
        ++nb_;
    }
    const double hopSec = static_cast<double>(hop_) / fs_;
    phraseFrames_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(4.0 / hopSec)));
    songFrames_ = std::max<std::size_t>(phraseFrames_, static_cast<std::size_t>(std::llround(30.0 / hopSec)));
    bx_.assign(songFrames_ * (nb_ + 1), 0.0);
    by_.assign(songFrames_ * (nb_ + 1), 0.0);
    bbu_.assign(songFrames_ * (nb_ + 1), 0.0);
    for (auto* v : {&phX_, &phY_, &phB_, &soX_, &soY_, &soB_, &fx_, &fy_, &fb_}) v->assign(nb_ + 1, 0.0);
    // display bands: log 20 Hz .. Nyquist
    dispBin0_.assign(kDisplayBands, 0);
    dispBin1_.assign(kDisplayBands, 1);
    for (int i = 0; i < kDisplayBands; ++i) {
        const double lo = 20.0 * std::pow(fs_ / 2.0 / 20.0, static_cast<double>(i) / kDisplayBands);
        const double hi = 20.0 * std::pow(fs_ / 2.0 / 20.0, static_cast<double>(i + 1) / kDisplayBands);
        dispBin0_[static_cast<std::size_t>(i)] = static_cast<int>(bin(lo));
        dispBin1_[static_cast<std::size_t>(i)] = std::max(dispBin0_[static_cast<std::size_t>(i)] + 1, static_cast<int>(bin(hi)));
    }
    reset();
}

void SibilanceCore::reset() noexcept {
    for (auto& r : inRing_) std::fill(r.begin(), r.end(), 0.0f);
    for (auto& r : dryRing_) std::fill(r.begin(), r.end(), 0.0f);
    for (auto& r : corrRing_) std::fill(r.begin(), r.end(), 0.0);
    std::fill(mag_.begin(), mag_.end(), 0.0f);
    std::fill(usualDb_.begin(), usualDb_.end(), 0.0);
    std::fill(usualSum_.begin(), usualSum_.end(), 0.0);
    std::fill(cutRaw_.begin(), cutRaw_.end(), 0.0);
    std::fill(onset_.begin(), onset_.end(), 0);
    for (auto* v : {&bx_, &by_, &bbu_, &phX_, &phY_, &phB_, &soX_, &soY_, &soB_}) std::fill(v->begin(), v->end(), 0.0);
    bIdx_ = bCount_ = 0;
    t_ = 0;
    framesSeen_ = 0;
    vMax_ = -400.0;
    smooth_ = 0.0;
    peakHold_ = -120.0f;
    grDb_.store(0.0f);
    budgetUsed_.store(0.0f);
    framesCut_.store(0);
}

// ------------------------------------------------------------------------------------------------ HPSS features
// Harmonic share of 4.5-12 kHz (harm_) and voicing of 150-1000 Hz (voiced_) for frame h. Harmonic estimate = median of
// the magnitude over frames [h-r, h+r], r = the frames after h that have arrived (at most 8, as the app's +-8; at least
// 2 frames before h); percussive estimate = median over +-8 bins of frame h (app: CleanStages computeHpss, 17 x 17).
// Every frame still inside the look-ahead is re-estimated each time a new frame arrives, so a new note's first frames
// are judged with the note's own following frames, not with the note before it.
void SibilanceCore::harmonicFeatures(std::uint64_t h, std::uint64_t newest) noexcept {
    const std::uint64_t oldest = newest + 1 > kHist ? newest + 1 - kHist : 0;
    // Symmetric window around h, as wide as the frames after it allow (at most +-8 like the app, at least h-2..h+0).
    const std::uint64_t ahead = std::min<std::uint64_t>(8, newest - h);
    const std::uint64_t r = std::max<std::uint64_t>(ahead, 2);
    const std::uint64_t hi = h + ahead;
    std::uint64_t lo = h >= r ? h - r : 0;
    lo = std::max(lo, oldest);
    const std::size_t cntH = static_cast<std::size_t>(hi - lo + 1);
    const float* m = &mag_[static_cast<std::size_t>(h % kHist) * bins_];
    auto harmAt = [&](std::size_t k) {
        for (std::size_t j = 0; j < cntH; ++j) med_[j] = mag_[static_cast<std::size_t>((lo + j) % kHist) * bins_ + k];
        return static_cast<double>(medianOf(med_.data(), cntH));
    };
    auto percAt = [&](std::size_t k) {
        std::size_t cnt = 0;
        for (long d = -kFreqHalf; d <= kFreqHalf; ++d) {
            const long kk = static_cast<long>(k) + d;
            if (kk >= 0 && kk < static_cast<long>(bins_)) med_[cnt++] = m[static_cast<std::size_t>(kk)];
        }
        return static_cast<double>(medianOf(med_.data(), cnt));
    };
    const std::size_t sb0 = bin(4500.0), sb1 = bin(12000.0); // harmonic share is measured on the app's fixed band
    double e = 0.0, eh = 0.0;
    for (std::size_t k = sb0; k < sb1; ++k) {
        const double mk = m[k];
        const double m2 = mk * mk + kEps;
        e += m2;
        const double d = std::log2((harmAt(k) + kEps) / (percAt(k) + kEps));
        eh += m2 * std::clamp(d, 0.0, 1.0);
    }
    const std::size_t slot = static_cast<std::size_t>(h % kHist);
    harm_[slot] = eh / (e + kEps);
    double ev = 0.0, et = 0.0;
    for (std::size_t k = v0_; k < v1_; ++k) {
        const double mk = m[k];
        const double m2 = mk * mk;
        const double d = std::log2((harmAt(k) + kEps) / (percAt(k) + kEps));
        ev += m2 * std::clamp(d, 0.0, 1.0);
        et += m2;
    }
    voiced_[slot] = et > 0.0 ? ev / et : 0.0;
}

// ------------------------------------------------------------------------------------------------ analysis (newest frame)
void SibilanceCore::analyzeFrame() noexcept {
    const std::uint64_t g = framesSeen_;
    const std::size_t slot = static_cast<std::size_t>(g % kHist);
    float* m = &mag_[slot * bins_];
    std::fill(m, m + bins_, 0.0f);
    const std::size_t sslot = static_cast<std::size_t>(g % static_cast<std::uint64_t>(kMaxLookahead + 1));
    const std::size_t start = static_cast<std::size_t>((t_ + 1) % n_); // oldest sample of the window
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
    const std::size_t sb1 = bin(12000.0);
    {   // band level for detection (FREQUENCY sets the lower edge; app: fixed 4.5 kHz)
        double eb = 0.0;
        for (std::size_t k = bin(std::clamp(last_.freqLoHz, 4500.0, 8000.0)); k < sb1; ++k) eb += static_cast<double>(m[k]) * m[k] + kEps;
        edb_[slot] = 10.0 * std::log10(eb + kEps);
    }
    double et = 0.0;
    for (std::size_t k = v0_; k < v1_; ++k) et += static_cast<double>(m[k]) * m[k];
    vlev_[slot] = 10.0 * std::log10(et + kEps);
    // Harmonic share (4.5-12 kHz) and voicing (150-1000 Hz): every frame in the look-ahead, with the frames known now.
    for (std::uint64_t h = g >= static_cast<std::uint64_t>(L_) ? g - static_cast<std::uint64_t>(L_) : 0; h <= g; ++h) harmonicFeatures(h, g);
    vMax_ = std::max(vMax_, vlev_[slot]);
    double ew = 0.0, ec = 0.0;
    for (std::size_t k = w0_; k < w1_; ++k) {
        const double m2 = static_cast<double>(m[k]) * m[k];
        ew += m2;
        if (k >= c0_ && k < c1_) ec += m2;
    }
    wideDb_[slot] = 10.0 * std::log10(ew + kEps);
    crackDb_[slot] = 10.0 * std::log10(ec + kEps);
    onset_[slot] = 0;
    if (g >= 2) {
        const std::size_t p2 = static_cast<std::size_t>((g - 2) % kHist);
        onset_[slot] = (wideDb_[slot] - wideDb_[p2] > 3.0 || crackDb_[slot] - crackDb_[p2] > 6.0) ? 1 : 0;
    }
    // usual level per band bin: running sum of the last kMedFrames frames' dB
    double* u = &usualDb_[slot * nbBand_];
    const bool full = g >= kMedFrames;
    const double* old = full ? &usualDb_[static_cast<std::size_t>((g - kMedFrames) % kHist) * nbBand_] : nullptr;
    for (std::size_t k = a_; k < b_; ++k) {
        const double db = 20.0 * std::log10(static_cast<double>(m[k]) + kEps);
        u[k - a_] = db;
        usualSum_[k - a_] += db - (old ? old[k - a_] : 0.0);
    }
    ++framesSeen_;
}

// ------------------------------------------------------------------------------------------------ decision + synthesis
void SibilanceCore::decideAndSynthesize() noexcept {
    const Settings& s = last_;
    const std::uint64_t g = framesSeen_ - 1;               // newest frame
    const std::uint64_t f = g - static_cast<std::uint64_t>(L_); // frame decided now
    auto sl = [](std::uint64_t x) { return static_cast<std::size_t>(x % kHist); };

    auto bandDb = [&](std::uint64_t h) { return edb_[sl(h)]; };
    const std::uint64_t first = framesSeen_ > kHist ? framesSeen_ - kHist : 0; // oldest frame still in history
    // candidate cut for frame h (app: excess over running median, not harmonic, voice nearby)
    auto candidate = [&](std::uint64_t h) {
        const std::uint64_t end = std::min<std::uint64_t>(h + 64, g);
        const std::uint64_t beg = end + 1 >= kMedFrames ? std::max<std::uint64_t>(end + 1 - kMedFrames, first) : first;
        std::size_t cnt = 0;
        for (std::uint64_t i = beg; i <= end; ++i) scratch_[cnt++] = bandDb(i);
        const double med = medianOf(scratch_.data(), cnt);
        const double excess = bandDb(h) - med - s.thresholdDb;
        if (!(excess > 0.0) || harm_[sl(h)] >= 0.4) return 0.0;
        if (s.voiceGate) {
            double vNear = 0.0;
            const std::uint64_t v0 = h >= 8 ? std::max(h - 8, first) : first, v1 = std::min<std::uint64_t>(h + 8, g);
            for (std::uint64_t i = v0; i <= v1; ++i) vNear = std::max(vNear, voiced_[sl(i)]);
            for (std::uint64_t i = v0; i <= v1; ++i)
                if (vlev_[sl(i)] < vMax_ - 40.0) vNear = std::min(vNear, 0.0);
            if (!(vNear > 0.7)) return 0.0;
        }
        return std::min(s.rangeDb, s.ratio * excess);
    };
    // event rules for frame h: run length >= 5, no broadband attack at its start, 4-frame plateau; attack protection
    auto finalCut = [&](std::uint64_t h, double candH) {
        if (candH <= 0.0) return 0.0;
        // run start: walk back over earlier decided candidates
        std::uint64_t st = h;
        while (st > first && st + 120 > h && cutRaw_[sl(st - 1)] > 0.0 && st - 1 < f) --st;
        // run end within what can be seen
        std::uint64_t e = h + 1;
        while (e <= g && candidate(e) > 0.0) ++e;
        const std::uint64_t len = e - st;
        if (len < 5) return 0.0;
        for (std::uint64_t i = st >= 3 ? std::max(st - 3, first) : first; i <= std::min<std::uint64_t>(st + 3, g); ++i)
            if (onset_[sl(i)]) return 0.0;
        double peak = -400.0;
        for (std::uint64_t i = st; i < e; ++i) peak = std::max(peak, bandDb(i));
        std::size_t plateau = 0;
        for (std::uint64_t i = st; i < e; ++i) plateau += bandDb(i) >= peak - 6.0;
        if (plateau < 4) return 0.0;
        for (std::uint64_t i = h >= 4 ? std::max(h - 4, first) : first; i <= std::min<std::uint64_t>(h + 2, g); ++i)
            if (onset_[sl(i)]) return 0.0;
        return candH;
    };
    double cand = 0.0, cutF = 0.0, cutNext = 0.0;
    if (s.rangeDb > 0.0) {
        cand = candidate(f);
        cutRaw_[sl(f)] = cand;
        cutF = finalCut(f, cand);
        if (f + 1 <= g) cutNext = finalCut(f + 1, candidate(f + 1));
    } else {
        cutRaw_[sl(f)] = 0.0;
    }
    const double target = std::max(cutF, cutNext);
    smooth_ = std::max(target, smooth_ * std::clamp(s.release, 0.0, 0.99));
    if (smooth_ < 1e-6) smooth_ = 0.0;

    // per-bin gains for frame f
    const float* m = &mag_[sl(f) * bins_];
    bool any = false;
    double maxCut = 0.0;
    std::fill(gain_.begin(), gain_.end(), 1.0);
    if (smooth_ > 0.0) {
        const double fLo = std::clamp(s.freqLoHz, 4500.0, 8000.0);
        const double inv = 1.0 / static_cast<double>(std::min<std::uint64_t>(framesSeen_, kMedFrames));
        for (std::size_t k = a_; k < b_; ++k) {
            const double hz = static_cast<double>(k) * fs_ / static_cast<double>(n_);
            const double taper = ramp(hz, fLo - 500.0, fLo) * (1.0 - ramp(hz, 12000.0, 13000.0));
            if (taper <= 0.0) continue;
            const double c = smooth_;
            const double above = 20.0 * std::log10(static_cast<double>(m[k]) + kEps) - usualSum_[k - a_] * inv;
            const double shaped = std::min(c, std::max(0.0, above));
            const double cb = (shaped + std::clamp(s.shape, 0.0, 1.0) * (c - shaped)) * taper;
            if (cb > 0.0) {
                gain_[k] = std::pow(10.0, -cb / 20.0);
                any = true;
            }
        }
    }
    // Correction Budget self-limit, as the app (limitSibilanceToBudget) but over sliding windows that end at this frame:
    // phrase = the last 4 s (each 1/3-octave band 4-16.5 kHz), song = the last 30 s (each band plus the whole top end).
    // A band's loss is measured below its level without the bursts, up to burstCreditDb (app Deep: 2 dB).
    double used = 0.0;
    if (nb_ > 0) {
        const std::size_t NB = nb_ + 1; // last entry = whole 4-16.5 kHz top end
        const double inv = 1.0 / static_cast<double>(std::min<std::uint64_t>(framesSeen_, kMedFrames));
        const double thr = std::pow(10.0, std::max(0.0, s.thresholdDb) / 10.0);
        std::fill(fx_.begin(), fx_.end(), 0.0);
        std::fill(fb_.begin(), fb_.end(), 0.0);
        for (std::size_t k = 0; k < bins_; ++k) {
            if (band_[k] < 0) continue;
            const double m2 = static_cast<double>(m[k]) * m[k];
            double bp = 0.0;
            if (gain_[k] < 1.0 && k >= a_ && k < b_) bp = std::max(0.0, m2 - std::pow(10.0, usualSum_[k - a_] * inv / 10.0) * thr);
            fx_[static_cast<std::size_t>(band_[k])] += m2;
            fb_[static_cast<std::size_t>(band_[k])] += bp;
            fx_[nb_] += m2;
            fb_[nb_] += bp;
        }
        auto outEnergy = [&](double scale) {
            std::fill(fy_.begin(), fy_.end(), 0.0);
            for (std::size_t k = 0; k < bins_; ++k) {
                if (band_[k] < 0) continue;
                const double gs = gain_[k] < 1.0 ? std::pow(gain_[k], scale) : 1.0;
                const double e = static_cast<double>(m[k]) * m[k] * gs * gs;
                fy_[static_cast<std::size_t>(band_[k])] += e;
                fy_[nb_] += e;
            }
        };
        auto lossOf = [&](double x, double y, double bu) {
            const double full = 10.0 * std::log10(x / std::max(y, 1e-300));
            const double base = x - bu;
            const double credit = base > 0.0 ? 10.0 * std::log10(x / base) : 1e9;
            return full - std::min(credit, std::max(0.0, s.burstCreditDb));
        };
        // worst loss over bands holding at least 1e-5 of the strongest band's energy (plus the top end for the song)
        auto worst = [&](const std::vector<double>& X, const std::vector<double>& Y, const std::vector<double>& Bu, bool withTop) {
            double mx = 0.0, w = 0.0;
            for (std::size_t bb = 0; bb < nb_; ++bb) mx = std::max(mx, X[bb] + fx_[bb]);
            for (std::size_t bb = 0; bb < nb_; ++bb) {
                const double x = X[bb] + fx_[bb];
                if (x > 1e-5 * mx && x > 0.0) w = std::max(w, lossOf(x, Y[bb] + fy_[bb], Bu[bb] + fb_[bb]));
            }
            if (withTop) {
                const double x = X[nb_] + fx_[nb_];
                if (x > 0.0) w = std::max(w, lossOf(x, Y[nb_] + fy_[nb_], Bu[nb_] + fb_[nb_]));
            }
            return w;
        };
        auto fits = [&](double scale) {
            outEnergy(scale);
            if (s.phraseLimitDb > 0.0 && worst(phX_, phY_, phB_, false) > s.phraseLimitDb) return false;
            if (s.songLimitDb > 0.0 && worst(soX_, soY_, soB_, true) > s.songLimitDb) return false;
            return true;
        };
        if (any && s.budget && !fits(1.0)) {
            double loS = 0.0, hiS = 1.0;
            for (int it = 0; it < 14; ++it) {
                const double mid = 0.5 * (loS + hiS);
                if (fits(mid)) loS = mid;
                else hiS = mid;
            }
            if (loS <= 1e-4) {
                std::fill(gain_.begin(), gain_.end(), 1.0);
                any = false;
            } else {
                for (std::size_t k = 0; k < bins_; ++k)
                    if (gain_[k] < 1.0) gain_[k] = std::pow(gain_[k], loS);
            }
        }
        outEnergy(1.0); // energies with the final gains
        // push this frame into the sliding windows
        const std::size_t slot = bIdx_ % songFrames_;
        const std::size_t phOld = (bIdx_ + songFrames_ - phraseFrames_) % songFrames_;
        for (std::size_t bb = 0; bb < NB; ++bb) {
            if (bCount_ >= songFrames_) {
                soX_[bb] -= bx_[slot * NB + bb];
                soY_[bb] -= by_[slot * NB + bb];
                soB_[bb] -= bbu_[slot * NB + bb];
            }
            if (bCount_ >= phraseFrames_) {
                phX_[bb] -= bx_[phOld * NB + bb];
                phY_[bb] -= by_[phOld * NB + bb];
                phB_[bb] -= bbu_[phOld * NB + bb];
            }
            bx_[slot * NB + bb] = fx_[bb];
            by_[slot * NB + bb] = fy_[bb];
            bbu_[slot * NB + bb] = fb_[bb];
            soX_[bb] = std::max(0.0, soX_[bb] + fx_[bb]);
            soY_[bb] = std::max(0.0, soY_[bb] + fy_[bb]);
            soB_[bb] = std::max(0.0, soB_[bb] + fb_[bb]);
            phX_[bb] = std::max(0.0, phX_[bb] + fx_[bb]);
            phY_[bb] = std::max(0.0, phY_[bb] + fy_[bb]);
            phB_[bb] = std::max(0.0, phB_[bb] + fb_[bb]);
        }
        ++bIdx_;
        bCount_ = std::min(bCount_ + 1, songFrames_);
        // meter: phrase loss used, as a share of the phrase limit (0..1+)
        if (s.phraseLimitDb > 0.0) {
            std::fill(fx_.begin(), fx_.end(), 0.0);
            std::fill(fy_.begin(), fy_.end(), 0.0);
            std::fill(fb_.begin(), fb_.end(), 0.0);
            used = worst(phX_, phY_, phB_, false) / s.phraseLimitDb;
        }
    }
    for (std::size_t k = 0; k < bins_; ++k)
        if (gain_[k] < 1.0) maxCut = std::max(maxCut, -20.0 * std::log10(gain_[k]));
    grDb_.store(static_cast<float>(maxCut), std::memory_order_relaxed);
    budgetUsed_.store(static_cast<float>(std::max(0.0, used)), std::memory_order_relaxed);
    if (any) framesCut_.fetch_add(1, std::memory_order_relaxed);

    // correction = ISTFT(X_f * (g - 1)), written at frame f's position
    if (any) {
        const std::size_t sslot = static_cast<std::size_t>(f % static_cast<std::uint64_t>(kMaxLookahead + 1));
        const std::uint64_t frameStart = (f + 1) * hop_ >= n_ ? (f + 1) * hop_ - n_ : 0; // absolute index of the frame's first sample
        const std::size_t skip = (f + 1) * hop_ >= n_ ? 0 : static_cast<std::size_t>(n_ - (f + 1) * hop_);
        constexpr double kOlaNorm = 1.5; // sum of squared periodic Hann windows at hop N/4
        for (int c = 0; c < ch_; ++c) {
            const std::complex<double>* X = &spec_[(sslot * static_cast<std::size_t>(ch_) + static_cast<std::size_t>(c)) * bins_];
            std::fill(buf_.begin(), buf_.end(), std::complex<double>{});
            for (std::size_t k = a_; k < b_; ++k)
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
    // display: spectrum of frame f and the gain applied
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

bool SibilanceCore::readDisplay(std::array<float, kDisplayBands>& specDb, std::array<float, kDisplayBands>& gainDb) const noexcept {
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
void SibilanceCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                            bool bypass) noexcept {
    last_ = s;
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
            if (framesSeen_ > static_cast<std::uint64_t>(L_)) decideAndSynthesize();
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
    const float decay = 20.0f * static_cast<float>(frames) / static_cast<float>(fs_); // 20 dB per second
    peakHold_ = std::max(pdb, peakHold_ - decay);
    inPeakDb_.store(peakHold_, std::memory_order_relaxed);
}

} // namespace hem::sib
