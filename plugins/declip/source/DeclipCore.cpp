// HEM Declip Live - low-latency (real-time) port of CounterWave stage 5b, conservative declip.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
//
// The reconstruction below repeats, operation for operation, the app's declipRuns() -> declick::reconstructGap(LSAR)
// -> ar::burg() -> la::solveSpd() (hem-counterwave v1.1.1, commit 959786ce47580b7754ade305e522a476a7091723), with
// preallocated work buffers instead of vectors made per run, so a run repaired here is the same, bit for bit, as the
// app's when it is detected at the same clip level.
#include "DeclipCore.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace hem::declip {

namespace {
float toDb(double v) { return static_cast<float>(v > 1e-6 ? 20.0 * std::log10(v) : -120.0); }
} // namespace

void DeclipCore::prepare(double sampleRate, int channels) {
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    ch_ = std::max(1, channels);
    maxRun_ = std::max<std::size_t>(3, static_cast<std::size_t>(0.002 * fs_)); // app: static_cast<size_t>(0.002 * fs)
    latency_ = maxRun_ + kContext + 1;
    const std::size_t span = 2 * kContext + maxRun_ + latency_ + 16;
    ring_ = 4096;
    while (ring_ < 2 * span) ring_ *= 2;
    mask_ = ring_ - 1;
    chans_.assign(static_cast<std::size_t>(ch_), Chan{});
    for (Chan& c : chans_) {
        c.orig.assign(ring_, 0.0);
        c.rep.assign(ring_, 0.0);
        c.mask.assign(ring_, 0);
        c.queue.assign(1024, Run{});
    }
    const std::size_t ctxLen = 2 * kContext + 2;
    lin_.assign(ctxLen, 0.0);
    f_.assign(ctxLen, 0.0);
    b_.assign(ctxLen, 0.0);
    segOff_.assign(ctxLen, 0);
    segLen_.assign(ctxLen, 0);
    a_.assign(kMaxOrder + 1, 0.0);
    tmp_.assign(kMaxOrder + 1, 0.0);
    ra_.assign(kMaxOrder + 1, 0.0);
    R_.assign(maxRun_ * maxRun_, 0.0);
    W_.assign(maxRun_ * maxRun_, 0.0);
    rhs_.assign(maxRun_, 0.0);
    est_.assign(maxRun_, 0.0);
    bucketLen_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(0.1 * fs_)));
    reset();
}

void DeclipCore::reset() noexcept {
    n_ = 0;
    for (Chan& c : chans_) {
        std::fill(c.orig.begin(), c.orig.end(), 0.0);
        std::fill(c.rep.begin(), c.rep.end(), 0.0);
        std::fill(c.mask.begin(), c.mask.end(), 0);
        c.qHead = c.qCount = 0;
        c.active = c.tooLong = false;
        c.cur = Run{};
        c.level = 0.0;
        c.peakBuckets.fill(0.0);
        c.peakPos = 0;
        c.peakRest = 0.0;
    }
    eIn_.fill(0.0);
    eAdd_.fill(0.0);
    eInSum_ = eAddSum_ = 0.0;
    bIdx_ = bucketPos_ = 0;
    repPk_ = 0.0;
    runBuckets_.fill(0);
    runPos_ = 0;
    runsNow_ = 0;
    inHold_ = outHold_ = -120.0f;
    repHold_ = 0.0f;
    inPeakDb_.store(-120.0f);
    outPeakDb_.store(-120.0f);
    repairDb_.store(0.0f);
    budgetUsed_.store(0.0f);
    levelDb_.store(-120.0f);
    runsPerSec_.store(0.0f);
    runsTotal_.store(0);
    scopeValid_ = false;
    scopePending_ = false;
    lastScope_ = 0;
}

// ---------------------------------------------------------------------------------------------------- detection
void DeclipCore::detect(Chan& c, std::uint64_t n, double x, const Settings& s) noexcept {
    const double ax = std::fabs(x);
    // running peak over the last 10 s (100 buckets of 100 ms); the app uses the whole file's peak
    double& bucket = c.peakBuckets[c.peakPos];
    bucket = std::max(bucket, ax);
    if (!s.lock) {
        if (s.autoThresh) {
            const double pk = std::max(c.peakRest, bucket);
            c.level = pk >= 0.98 ? 0.999 * pk : 0.0; // app: only a file peaking at >= 0.98 full scale is declipped
        } else {
            c.level = std::pow(10.0, std::clamp(s.thresholdDb, -12.0, 0.0) / 20.0);
        }
    }
    const double thr = c.level > 0.0 ? c.level * curveFactor(s.curve) : std::numeric_limits<double>::infinity();
    const bool clipped = ax >= thr;
    const double sign = x > 0 ? 1.0 : -1.0;
    if (c.active && clipped && sign == c.cur.sign) {
        ++c.cur.length;
        if (c.cur.length == 3) {
            for (std::uint64_t k = c.cur.start; k <= n; ++k) c.mask[idx(k)] = 1;
        } else if (c.cur.length > 3) {
            c.mask[idx(n)] = 1;
        }
        if (c.cur.length > maxRun_) c.tooLong = true; // app: runs longer than 2 ms are left alone
        return;
    }
    if (c.active) { // the run ends at n
        if (c.cur.length >= 3 && !c.tooLong && c.qCount < c.queue.size()) {
            c.queue[(c.qHead + c.qCount) % c.queue.size()] = c.cur;
            ++c.qCount;
        }
        c.active = false;
    }
    if (clipped) {
        c.active = true;
        c.tooLong = false;
        c.cur.start = n;
        c.cur.length = 1;
        c.cur.sign = sign;
        c.cur.level = c.level;
        c.cur.threshold = thr;
    }
}

// ---------------------------------------------------------------------------------------------------- LSAR
bool DeclipCore::lsar(const Chan& c, const Run& r, int order) noexcept {
    const std::size_t L = r.length;
    const std::uint64_t gs = r.start, ge = r.start + L;
    const std::size_t ctx = std::max(kContext, 4 * static_cast<std::size_t>(order));
    const std::uint64_t c0 = gs >= ctx ? gs - ctx : 0;
    const std::uint64_t c1 = ge + ctx;
    // trusted segments in [c0, c1): not the gap, not any clipped sample (copied in order, as trustedSegments())
    std::size_t nSeg = 0, fill = 0, usable = 0;
    std::size_t runStart = fill;
    bool open = false;
    for (std::uint64_t i = c0; i < c1; ++i) {
        const bool bad = (i >= gs && i < ge) || c.mask[idx(i)] != 0;
        if (bad) {
            if (open && fill > runStart) {
                segOff_[nSeg] = runStart;
                segLen_[nSeg] = fill - runStart;
                ++nSeg;
            }
            open = false;
            continue;
        }
        if (!open) {
            runStart = fill;
            open = true;
        }
        lin_[fill++] = c.orig[idx(i)];
    }
    if (open && fill > runStart) {
        segOff_[nSeg] = runStart;
        segLen_[nSeg] = fill - runStart;
        ++nSeg;
    }
    for (std::size_t k = 0; k < nSeg; ++k) usable += segLen_[k];
    const std::size_t p = std::min(static_cast<std::size_t>(order), usable / 4);
    if (p < 2) return false;

    // ---- Burg over the segments that are long enough (ar::burg)
    double energy = 0.0;
    bool any = false;
    for (std::size_t k = 0; k < nSeg; ++k) {
        if (segLen_[k] < p + 1) continue;
        any = true;
        for (std::size_t i = 0; i < segLen_[k]; ++i) {
            const double v = lin_[segOff_[k] + i];
            f_[segOff_[k] + i] = v;
            b_[segOff_[k] + i] = v;
            energy += v * v;
        }
    }
    if (!any || !(energy > 0.0)) return false;
    std::fill(a_.begin(), a_.begin() + static_cast<std::ptrdiff_t>(p + 1), 0.0);
    a_[0] = 1.0;
    for (std::size_t m = 1; m <= p; ++m) {
        double num = 0.0, den = 0.0;
        for (std::size_t k = 0; k < nSeg; ++k) {
            if (segLen_[k] < p + 1) continue;
            const double* fs = f_.data() + segOff_[k];
            const double* bs = b_.data() + segOff_[k];
            for (std::size_t n = m; n < segLen_[k]; ++n) {
                num += fs[n] * bs[n - 1];
                den += fs[n] * fs[n] + bs[n - 1] * bs[n - 1];
            }
        }
        if (!(den > 0.0)) break;
        const double kk = -2.0 * num / den;
        std::copy(a_.begin(), a_.begin() + static_cast<std::ptrdiff_t>(p + 1), tmp_.begin());
        for (std::size_t i = 1; i < m; ++i) a_[i] = tmp_[i] + kk * tmp_[m - i];
        a_[m] = kk;
        for (std::size_t k = 0; k < nSeg; ++k) {
            if (segLen_[k] < p + 1) continue;
            double* fs = f_.data() + segOff_[k];
            double* bs = b_.data() + segOff_[k];
            for (std::size_t n = segLen_[k] - 1; n >= m; --n) {
                const double fn = fs[n];
                const double bn1 = bs[n - 1];
                fs[n] = fn + kk * bn1;
                bs[n] = bn1 + kk * fn;
                if (n == m) break;
            }
        }
    }
    // ---- coefficient autocorrelation (declick::coefficientAutocorrelation)
    for (std::size_t d = 0; d <= p; ++d) {
        double v = 0.0;
        for (std::size_t k = 0; k + d <= p; ++k) v += a_[k] * a_[k + d];
        ra_[d] = v;
    }
    // ---- LSAR normal equations
    if (gs >= p) { // interior (a stream has no end, so only its start can be an edge)
        for (std::size_t i = 0; i < L; ++i)
            for (std::size_t j = 0; j < L; ++j) {
                const std::size_t d = i > j ? i - j : j - i;
                R_[i * L + j] = d <= p ? ra_[d] : 0.0;
            }
        for (std::size_t i = 0; i < L; ++i) {
            const std::uint64_t n = gs + i;
            double sum = 0.0;
            for (std::size_t d = 1; d <= p; ++d) {
                if (n >= d && n - d < gs) sum += ra_[d] * c.orig[idx(n - d)];
                if (n + d >= ge) sum += ra_[d] * c.orig[idx(n + d)];
            }
            rhs_[i] = sum;
        }
    } else {
        // run within p samples of the stream start: the app's file-edge path, prediction-error rows whose full support
        // lies inside the signal
        std::fill(R_.begin(), R_.begin() + static_cast<std::ptrdiff_t>(L * L), 0.0);
        std::fill(rhs_.begin(), rhs_.begin() + static_cast<std::ptrdiff_t>(L), 0.0);
        std::array<std::size_t, kMaxOrder + 1> mi{};
        std::array<double, kMaxOrder + 1> ma{};
        const std::uint64_t rowFrom = std::max<std::uint64_t>(gs, p);
        const std::uint64_t rowTo = ge - 1 + p;
        for (std::uint64_t n = rowFrom; n <= rowTo; ++n) {
            double known = 0.0;
            std::size_t nm = 0;
            for (std::size_t k = 0; k <= p; ++k) {
                const std::uint64_t at = n - k;
                if (at >= gs && at < ge) {
                    mi[nm] = static_cast<std::size_t>(at - gs);
                    ma[nm] = a_[k];
                    ++nm;
                } else {
                    known += a_[k] * c.orig[idx(at)];
                }
            }
            for (std::size_t u = 0; u < nm; ++u) {
                for (std::size_t v = 0; v < nm; ++v) R_[mi[u] * L + mi[v]] += ma[u] * ma[v];
                rhs_[mi[u]] += ma[u] * known;
            }
        }
    }
    // ---- la::solveSpd: Cholesky with a growing diagonal load when needed
    double trace = 0.0;
    for (std::size_t i = 0; i < L; ++i) trace += R_[i * L + i];
    const double meanDiag = trace / static_cast<double>(L);
    double load = 0.0;
    bool solved = false;
    for (int attempt = 0; attempt <= 6 && !solved; ++attempt) {
        std::copy(R_.begin(), R_.begin() + static_cast<std::ptrdiff_t>(L * L), W_.begin());
        if (load > 0.0)
            for (std::size_t i = 0; i < L; ++i) W_[i * L + i] += load * meanDiag;
        bool ok = true;
        for (std::size_t j = 0; j < L && ok; ++j) {
            double d = W_[j * L + j];
            for (std::size_t k = 0; k < j; ++k) d -= W_[j * L + k] * W_[j * L + k];
            if (!(d > 0.0) || !std::isfinite(d)) {
                ok = false;
                break;
            }
            const double l = std::sqrt(d);
            W_[j * L + j] = l;
            for (std::size_t i = j + 1; i < L; ++i) {
                double sv = W_[i * L + j];
                for (std::size_t k = 0; k < j; ++k) sv -= W_[i * L + k] * W_[j * L + k];
                W_[i * L + j] = sv / l;
            }
        }
        if (ok) {
            for (std::size_t i = 0; i < L; ++i) {
                double sv = rhs_[i];
                for (std::size_t k = 0; k < i; ++k) sv -= W_[i * L + k] * rhs_[k];
                rhs_[i] = sv / W_[i * L + i];
            }
            for (std::size_t ii = L; ii-- > 0;) {
                double sv = rhs_[ii];
                for (std::size_t k = ii + 1; k < L; ++k) sv -= W_[k * L + ii] * rhs_[k];
                rhs_[ii] = sv / W_[ii * L + ii];
            }
            solved = true;
            break;
        }
        load = (load == 0.0) ? 1e-12 : load * 100.0;
    }
    if (!solved) return false;
    for (std::size_t i = 0; i < L; ++i) est_[i] = -rhs_[i];
    return true;
}

// ---------------------------------------------------------------------------------------------------- repair
void DeclipCore::repair(Chan& c, const Run& r, const Settings& s) noexcept {
    const int order = std::clamp(s.arOrder, 2, kMaxOrder);
    if (!lsar(c, r, order)) return;
    const double bound = (1.0 + 3.0 * std::clamp(s.punch, 0.0, 1.0)) * r.level; // app: 4 x the level
    const double lower = r.threshold;                                            // app (HARD): the level
    const double strength = std::clamp(s.mix, 0.0, 1.0);
    double sumD2 = 0.0, sumOD = 0.0, top = 0.0;
    for (std::size_t k = 0; k < r.length; ++k) {
        const double o = c.orig[idx(r.start + k)];
        double est = est_[k];
        if (!std::isfinite(est)) return;
        if (r.sign * est < lower) est = r.sign * lower;          // consistency: the true value was at least the clip level
        est = r.sign * std::min(std::fabs(est), bound);          // bound overshoot of unstable estimates
        const double y = o + strength * (est - o);
        est_[k] = y;
        const double d = y - o;
        sumD2 += d * d;
        sumOD += 2.0 * o * d;
        top = std::max(top, std::fabs(y));
    }
    // BUDGET LIMIT: the repairs may raise the level of the last 4 s by at most budgetDb
    const double added = sumD2 + sumOD;
    double f = 1.0;
    if (added > 0.0) {
        const double allowed = eInSum_ * (std::pow(10.0, std::clamp(s.budgetDb, 0.5, 3.0) / 10.0) - 1.0) - eAddSum_;
        if (added > allowed) {
            if (allowed <= 0.0 || sumD2 <= 0.0) f = 0.0;
            else f = std::clamp((-sumOD + std::sqrt(sumOD * sumOD + 4.0 * sumD2 * allowed)) / (2.0 * sumD2), 0.0, 1.0);
        }
    }
    if (f <= 0.0) return;
    double realAdded = 0.0;
    top = 0.0;
    for (std::size_t k = 0; k < r.length; ++k) {
        const std::size_t i = idx(r.start + k);
        const double o = c.orig[i];
        const double y = f >= 1.0 ? est_[k] : o + f * (est_[k] - o);
        c.rep[i] = y;
        realAdded += y * y - o * o;
        top = std::max(top, std::fabs(y));
    }
    if (realAdded > 0.0) {
        eAdd_[bIdx_] += realAdded;
        eAddSum_ += realAdded;
    }
    repPk_ = std::max(repPk_, r.level > 0.0 ? top / r.level : 1.0);
    ++runsNow_;
    runsTotal_.fetch_add(1, std::memory_order_relaxed);
    // scope: at most ten pictures a second, centred on the run; taken once every run in the picture is repaired
    if (!scopePending_ && (!scopeValid_ || r.start >= lastScope_ + static_cast<std::uint64_t>(0.1 * fs_))) {
        lastScope_ = r.start;
        const std::uint64_t centre = r.start + r.length / 2;
        scopeFrom_ = centre >= kScopeLen / 2 ? centre - kScopeLen / 2 : 0;
        scopeChan_ = static_cast<int>(&c - chans_.data());
        scopePendLevel_ = static_cast<float>(r.sign * r.level);
        scopePendThr_ = static_cast<float>(r.sign * r.threshold);
        scopePending_ = true;
    }
}

void DeclipCore::captureScope() noexcept {
    const Chan& c = chans_[static_cast<std::size_t>(scopeChan_)];
    scopeSeq_.fetch_add(1, std::memory_order_acq_rel);
    for (int k = 0; k < kScopeLen; ++k) {
        const std::size_t i = idx(scopeFrom_ + static_cast<std::uint64_t>(k));
        scopeIn_[static_cast<std::size_t>(k)] = static_cast<float>(c.orig[i]);
        scopeOut_[static_cast<std::size_t>(k)] = static_cast<float>(c.rep[i]);
    }
    scopeLevel_ = scopePendLevel_;
    scopeThr_ = scopePendThr_;
    scopeSeq_.fetch_add(1, std::memory_order_release);
    scopeValid_ = true;
    scopePending_ = false;
}

bool DeclipCore::readScope(std::array<float, kScopeLen>& input, std::array<float, kScopeLen>& output, float& level,
                           float& threshold) const noexcept {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const std::uint32_t a = scopeSeq_.load(std::memory_order_acquire);
        if (a == 0) return false;
        if (a & 1u) continue;
        input = scopeIn_;
        output = scopeOut_;
        level = scopeLevel_;
        threshold = scopeThr_;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (scopeSeq_.load(std::memory_order_relaxed) == a) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------- process
void DeclipCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                         bool bypass) noexcept {
    const int C = std::min(channels, ch_);
    const bool work = !bypass && s.mix > 0.0;
    const double trim = s.trimDb == 0.0 ? 1.0 : std::pow(10.0, std::clamp(s.trimDb, -12.0, 12.0) / 20.0);
    const std::size_t qcap = chans_.empty() ? 1 : chans_[0].queue.size();
    double blockIn = 0.0, blockOut = 0.0;
    for (int t = 0; t < frames; ++t) {
        const std::uint64_t n = n_;
        for (int ci = 0; ci < C; ++ci) {
            Chan& c = chans_[static_cast<std::size_t>(ci)];
            const double x = static_cast<double>(in[ci][t]);
            const std::size_t i = idx(n);
            c.orig[i] = x;
            c.rep[i] = x;
            c.mask[i] = 0;
            eIn_[bIdx_] += x * x;
            eInSum_ += x * x;
            blockIn = std::max(blockIn, std::fabs(x));
            detect(c, n, x, s);
            // repair every run whose right-hand context (and its clip mask) is now complete
            while (c.qCount > 0) {
                const Run& r = c.queue[c.qHead];
                if (n < r.start + r.length + kContext + 1) break;
                if (work) repair(c, r, s);
                c.qHead = (c.qHead + 1) % qcap;
                --c.qCount;
            }
        }
        // every run starting inside the pictured window has been repaired once the window's end is latency_ samples old
        if (scopePending_ && n >= scopeFrom_ + static_cast<std::uint64_t>(kScopeLen) + latency_) captureScope();
        // output the sample that entered latency_ samples ago
        const std::size_t o = idx(n - static_cast<std::uint64_t>(latency_));
        const bool primed = n >= latency_;
        for (int ci = 0; ci < C; ++ci) {
            const Chan& c = chans_[static_cast<std::size_t>(ci)];
            float v;
            if (!primed) v = 0.0f;
            else if (bypass) v = static_cast<float>(c.orig[o]);
            else {
                double y = listen ? c.rep[o] - c.orig[o] : c.rep[o];
                if (trim != 1.0) y *= trim;
                v = static_cast<float>(y);
            }
            out[ci][t] = v;
            blockOut = std::max(blockOut, std::fabs(static_cast<double>(v)));
        }
        ++n_;
        // 100 ms buckets: budget window (4 s), running peak (10 s), runs per second
        if (++bucketPos_ >= bucketLen_) {
            bucketPos_ = 0;
            bIdx_ = (bIdx_ + 1) % eIn_.size();
            eIn_[bIdx_] = 0.0;
            eAdd_[bIdx_] = 0.0;
            eInSum_ = eAddSum_ = 0.0;
            for (std::size_t k = 0; k < eIn_.size(); ++k) {
                eInSum_ += eIn_[k];
                eAddSum_ += eAdd_[k];
            }
            for (Chan& c : chans_) {
                c.peakPos = (c.peakPos + 1) % c.peakBuckets.size();
                c.peakBuckets[c.peakPos] = 0.0;
                c.peakRest = 0.0;
                for (double v : c.peakBuckets) c.peakRest = std::max(c.peakRest, v);
            }
            runBuckets_[runPos_] = runsNow_;
            runPos_ = (runPos_ + 1) % runBuckets_.size();
            runsNow_ = 0;
            std::uint32_t total = 0;
            for (auto v : runBuckets_) total += v;
            runsPerSec_.store(static_cast<float>(total), std::memory_order_relaxed);
        }
    }
    for (int ci = C; ci < channels; ++ci) std::fill(out[ci], out[ci] + frames, 0.0f);
    // meters: peak holds falling 20 dB/s
    const float fall = static_cast<float>(20.0 * frames / fs_);
    inHold_ = std::max(toDb(blockIn), inHold_ - fall);
    outHold_ = std::max(toDb(blockOut), outHold_ - fall);
    repHold_ = std::max(repPk_ > 1.0 ? toDb(repPk_) : 0.0f, repHold_ - fall);
    repPk_ = 0.0;
    inPeakDb_.store(inHold_, std::memory_order_relaxed);
    outPeakDb_.store(outHold_, std::memory_order_relaxed);
    repairDb_.store(work ? repHold_ : 0.0f, std::memory_order_relaxed);
    const double rise = eInSum_ > 1e-20 ? 10.0 * std::log10(1.0 + eAddSum_ / eInSum_) : 0.0;
    budgetUsed_.store(work ? static_cast<float>(std::clamp(rise / std::clamp(s.budgetDb, 0.5, 3.0), 0.0, 1.0)) : 0.0f, std::memory_order_relaxed);
    double lv = 0.0;
    for (const Chan& c : chans_) lv = std::max(lv, c.level);
    levelDb_.store(lv > 0.0 ? toDb(lv) : -120.0f, std::memory_order_relaxed);
}

} // namespace hem::declip
