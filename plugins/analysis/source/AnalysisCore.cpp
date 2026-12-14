// HEM Analysis Meters - read-only analysis panel built on the CounterWave app's own analysers, unchanged.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "AnalysisCore.h"

#include "core/analysis/SongAnalyzer.h"
#include "core/audio/AudioBuffer.h"
#include "core/budget/CorrectionBudget.h"
#include "core/preservation/MusicalDna.h"
#include "engines/declip/Declip.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace hem::analysis {

namespace {
constexpr double kHistorySec = 7200.0; // loudness bins kept: 2 hours
double blockLoudness(double ms) { return ms > 0.0 ? -0.691 + 10.0 * std::log10(ms) : -400.0; }
double toDb(double power) { return power > 1e-24 ? 10.0 * std::log10(power) : -240.0; }

// The app's gatedLoudness() (core/budget/CorrectionBudget.cpp), on bins [a, b).
double gatedLoudness(const std::vector<double>& bins) {
    std::vector<double> blocks;
    for (std::size_t i = 0; i + 4 <= bins.size(); ++i) blocks.push_back(0.25 * (bins[i] + bins[i + 1] + bins[i + 2] + bins[i + 3]));
    double s = 0.0;
    std::size_t n = 0;
    for (double z : blocks)
        if (blockLoudness(z) > -70.0) { s += z; ++n; }
    if (n == 0) return -70.0;
    const double rel = blockLoudness(s / static_cast<double>(n)) - 10.0;
    s = 0.0;
    n = 0;
    for (double z : blocks) {
        const double l = blockLoudness(z);
        if (l > -70.0 && l > rel) { s += z; ++n; }
    }
    return n ? blockLoudness(s / static_cast<double>(n)) : -70.0;
}
} // namespace

AnalysisCore::AnalysisCore() = default;
AnalysisCore::~AnalysisCore() { shutdown(); }

void AnalysisCore::prepare(double sampleRate, int channels) {
    shutdown();
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    ch_ = std::max(1, channels);
    ring_ = static_cast<std::size_t>(std::ceil(kCaptureSec * fs_));
    capMain_.assign(static_cast<std::size_t>(ch_), std::vector<float>(ring_, 0.0f));
    capSide_.assign(static_cast<std::size_t>(ch_), std::vector<float>(ring_, 0.0f));
    const auto co = cw::budget::kWeightingCoefficients(fs_);
    shelf_ = co[0];
    hp_ = co[1];
    kState_.assign(static_cast<std::size_t>(ch_), {});
    binAcc_.assign(static_cast<std::size_t>(ch_), 0.0);
    binLen_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(0.1 * fs_))); // the app's bin length
    const std::size_t cap = static_cast<std::size_t>(kHistorySec / 0.1);
    bins_.assign(cap, 0.0);
    rmsBins_.assign(cap, 0.0);
    peakBins_.assign(cap, 0.0);
    applyReset();
    resetRequested_.store(false);
    {
        std::lock_guard<std::mutex> lk(mtx_);
        snap_ = Snapshot{};
        count_ = 0;
    }
    lastAnalyzedAt_ = 0;
    stop_.store(false);
    worker_ = std::thread([this] { workerLoop(); });
}

void AnalysisCore::shutdown() {
    stop_.store(true);
    if (worker_.joinable()) worker_.join();
}

void AnalysisCore::reset() noexcept { resetRequested_.store(true, std::memory_order_release); }

void AnalysisCore::applyReset() noexcept {
    for (auto& st : kState_) st.fill(0.0);
    std::fill(binAcc_.begin(), binAcc_.end(), 0.0);
    binPos_ = 0;
    binCount_.store(0, std::memory_order_release);
    rmsAcc_ = peakAcc_ = resAcc_ = origAcc_ = 0.0;
    resBins_.fill(0.0);
    origBins_.fill(0.0);
    resPos_ = 0;
    peakHold_ = 0.0;
    peakHoldDb_.store(-120.0f);
    residualDb_.store(-120.0f);
    written_.store(0, std::memory_order_release);
    sideLastActive_.store(0);
}

// ---------------------------------------------------------------------------------------------------- audio thread
void AnalysisCore::process(const float* const* in, int inChannels, const float* const* side, int sideChannels, float* const* out,
                           int outChannels, int frames, const Settings& s, bool bypass) noexcept {
    const int C = std::min({inChannels, outChannels, ch_});
    const bool haveSide = side != nullptr && sideChannels > 0;
    const int SC = haveSide ? std::min(sideChannels, ch_) : 0;
    // ---- output (the input unless REF TONE BALANCE or MONITOR is used)
    const std::uint64_t n0 = written_.load(std::memory_order_relaxed);
    const bool origLive = haveSide && sideLastActive_.load(std::memory_order_relaxed) + static_cast<std::uint64_t>(fs_) > n0;
    for (int c = 0; c < C; ++c) {
        const float* x = in[c];
        float* y = out[c];
        const float* o = (haveSide && c < SC) ? side[c] : (haveSide ? side[SC - 1] : nullptr);
        if (bypass || (!s.monitor && (s.refBalance <= 0.0 || !o))) {
            if (y != x) std::memcpy(y, x, static_cast<std::size_t>(frames) * sizeof(float));
        } else if (s.monitor) {
            if (!o || !origLive) std::fill(y, y + frames, 0.0f);
            else
                for (int i = 0; i < frames; ++i) y[i] = x[i] - o[i];
        } else {
            const float g = static_cast<float>(std::clamp(s.refBalance, 0.0, 1.0));
            if (g >= 1.0f) std::memcpy(y, o, static_cast<std::size_t>(frames) * sizeof(float)); // the original, bit for bit
            else
                for (int i = 0; i < frames; ++i) y[i] = x[i] + g * (o[i] - x[i]);
        }
    }
    for (int c = C; c < outChannels; ++c) std::fill(out[c], out[c] + frames, 0.0f);
    if (bypass || bins_.empty()) return; // bypassed, or prepare() not called yet: nothing is measured
    if (resetRequested_.exchange(false, std::memory_order_acq_rel)) applyReset();

    // ---- measurement (on the input, i.e. what arrives from the chain)
    const std::size_t cap = bins_.size();
    std::uint64_t n = written_.load(std::memory_order_relaxed);
    double sideBlock = 0.0;
    for (int i = 0; i < frames; ++i) {
        const std::size_t ri = static_cast<std::size_t>((n + static_cast<std::uint64_t>(i)) % ring_);
        double ms = 0.0, pk = 0.0, res = 0.0, org = 0.0;
        for (int c = 0; c < C; ++c) {
            const double x = static_cast<double>(in[c][i]);
            capMain_[static_cast<std::size_t>(c)][ri] = in[c][i];
            // K-weighting, the app's two biquads in series (direct form I, same order of operations)
            auto& st = kState_[static_cast<std::size_t>(c)];
            const double y1 = shelf_[0] * x + shelf_[1] * st[0] + shelf_[2] * st[1] - shelf_[3] * st[2] - shelf_[4] * st[3];
            st[1] = st[0];
            st[0] = x;
            st[3] = st[2];
            st[2] = y1;
            const double y2 = hp_[0] * y1 + hp_[1] * st[4] + hp_[2] * st[5] - hp_[3] * st[6] - hp_[4] * st[7];
            st[5] = st[4];
            st[4] = y1;
            st[7] = st[6];
            st[6] = y2;
            binAcc_[static_cast<std::size_t>(c)] += y2 * y2;
            ms += x * x;
            pk = std::max(pk, std::fabs(x));
            if (SC > 0) {
                const float ov = side[std::min(c, SC - 1)][i];
                const double d = x - static_cast<double>(ov);
                res += d * d;
                org += static_cast<double>(ov) * static_cast<double>(ov);
            }
        }
        for (int c = 0; c < SC && c < ch_; ++c) {
            capSide_[static_cast<std::size_t>(c)][ri] = side[c][i];
            sideBlock = std::max(sideBlock, std::fabs(static_cast<double>(side[c][i])));
        }
        if (SC > 0 && SC < C)
            for (int c = SC; c < C; ++c) capSide_[static_cast<std::size_t>(c)][ri] = side[SC - 1][i];
        rmsAcc_ += ms / std::max(1, C);
        peakAcc_ = std::max(peakAcc_, pk);
        resAcc_ += res;
        origAcc_ += org;
        if (++binPos_ >= binLen_) {
            const std::size_t k = binCount_.load(std::memory_order_relaxed);
            double b = 0.0;
            for (int c = 0; c < C; ++c) { // the app: bins[b] += s / binLen, channel by channel
                b += binAcc_[static_cast<std::size_t>(c)] / static_cast<double>(binLen_);
                binAcc_[static_cast<std::size_t>(c)] = 0.0;
            }
            bins_[k % cap] = b;
            rmsBins_[k % cap] = rmsAcc_ / static_cast<double>(binLen_);
            peakBins_[k % cap] = peakAcc_;
            binCount_.store(k + 1, std::memory_order_release);
            resBins_[resPos_] = resAcc_;
            origBins_[resPos_] = origAcc_;
            resPos_ = (resPos_ + 1) % resBins_.size();
            double rs = 0.0, os = 0.0;
            for (std::size_t q = 0; q < resBins_.size(); ++q) {
                rs += resBins_[q];
                os += origBins_[q];
            }
            residualDb_.store(SC > 0 && os > 1e-20 ? static_cast<float>(std::max(-120.0, toDb(rs / os))) : -120.0f, std::memory_order_relaxed);
            binPos_ = 0;
            rmsAcc_ = peakAcc_ = resAcc_ = origAcc_ = 0.0;
        }
        peakHold_ = std::max(peakHold_, pk);
    }
    n += static_cast<std::uint64_t>(frames);
    written_.store(n, std::memory_order_release);
    if (sideBlock > 1e-5) sideLastActive_.store(n, std::memory_order_relaxed); // above -100 dBFS
    // sample-peak hold falling 20 dB/s
    const double pkDb = peakHold_ > 1e-6 ? 20.0 * std::log10(peakHold_) : -120.0;
    const float held = std::max(static_cast<float>(pkDb), peakHoldDb_.load(std::memory_order_relaxed) - static_cast<float>(20.0 * frames / fs_));
    peakHoldDb_.store(held, std::memory_order_relaxed);
    peakHold_ = 0.0;
}

// ---------------------------------------------------------------------------------------------------- live values
Live AnalysisCore::live() const {
    Live L;
    const std::size_t cap = bins_.size();
    const std::size_t k = binCount_.load(std::memory_order_acquire);
    const std::uint64_t n = written_.load(std::memory_order_acquire);
    L.seconds = static_cast<double>(n) / fs_;
    L.peakDb = peakHoldDb_.load(std::memory_order_relaxed);
    L.residualDb = residualDb_.load(std::memory_order_relaxed);
    L.original = sideLastActive_.load(std::memory_order_relaxed) + static_cast<std::uint64_t>(fs_) > n && n > 0;
    const auto meanOf = [&](const std::vector<double>& v, std::size_t last) {
        const std::size_t m = std::min({last, k, cap});
        if (m == 0) return 0.0;
        double s = 0.0;
        for (std::size_t i = k - m; i < k; ++i) s += v[i % cap];
        return s / static_cast<double>(m);
    };
    if (k >= 4) L.momentaryLufs = std::max(-70.0, blockLoudness(meanOf(bins_, 4)));
    if (k >= 10) L.fastLufs = std::max(-70.0, blockLoudness(meanOf(bins_, 10)));
    if (k >= 30) L.shortLufs = std::max(-70.0, blockLoudness(meanOf(bins_, 30)));
    else if (k >= 4) L.shortLufs = std::max(-70.0, blockLoudness(meanOf(bins_, k)));
    {
        const std::size_t m = std::min(k, cap);
        std::vector<double> all(m);
        for (std::size_t i = 0; i < m; ++i) all[i] = bins_[(k - m + i) % cap];
        L.integratedLufs = gatedLoudness(all);
    }
    const double rms3 = meanOf(rmsBins_, 3);
    L.rmsDb = rms3 > 1e-12 ? 10.0 * std::log10(rms3) : -120.0;
    double pk30 = 0.0;
    for (std::size_t i = k - std::min({k, cap, std::size_t{30}}); i < k; ++i) pk30 = std::max(pk30, peakBins_[i % cap]);
    const double rms30 = meanOf(rmsBins_, 30);
    L.crestDb = (pk30 > 1e-6 && rms30 > 1e-12) ? 20.0 * std::log10(pk30) - 10.0 * std::log10(rms30) : 0.0;
    // per TIME WINDOW: SLOW 30 bins, FAST 10, INTEGRATED all since RESET, MOMENTARY 4
    const std::size_t winBins[4] = {30, 10, std::max<std::size_t>(1, std::min(k, cap)), 4};
    for (int w = 0; w < 4; ++w) {
        const std::size_t m = std::min({winBins[w], k, cap});
        if (m == 0) continue;
        double s = 0.0, pk = 0.0;
        for (std::size_t i = k - m; i < k; ++i) {
            s += rmsBins_[i % cap];
            pk = std::max(pk, peakBins_[i % cap]);
        }
        s /= static_cast<double>(m);
        L.rmsWinDb[static_cast<std::size_t>(w)] = s > 1e-12 ? std::max(-120.0, 10.0 * std::log10(s)) : -120.0;
        L.peakWinDb[static_cast<std::size_t>(w)] = pk > 1e-6 ? std::max(-120.0, 20.0 * std::log10(pk)) : -120.0;
    }
    return L;
}

Reading reading(const Live& L, MeterScale scale, TimeWindow window) noexcept {
    const auto w = static_cast<std::size_t>(window);
    Reading r;
    switch (scale) {
    case MeterScale::Vu:
        r = {L.rmsWinDb[w] + 18.0, -20.0, 3.0, "VU"};
        break;
    case MeterScale::Lufs: {
        const double v[4] = {L.shortLufs, L.fastLufs, L.integratedLufs, L.momentaryLufs};
        r = {v[w], -40.0, 0.0, "LUFS"};
        break;
    }
    case MeterScale::Peak:
        r = {L.peakWinDb[w], -40.0, 3.0, "dBFS"};
        break;
    case MeterScale::K14:
        r = {L.rmsWinDb[w] + 14.0, -20.0, 4.0, "K-14"};
        break;
    }
    return r;
}

Snapshot AnalysisCore::snapshot() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return snap_;
}

// ---------------------------------------------------------------------------------------------------- worker
void AnalysisCore::workerLoop() {
    while (!stop_.load()) {
        const std::uint64_t n = written_.load(std::memory_order_acquire);
        if (n < lastAnalyzedAt_) lastAnalyzedAt_ = 0; // RESET
        const auto win = static_cast<std::uint64_t>(kWindowSec * fs_);
        if (n >= win && n - lastAnalyzedAt_ >= win) {
            running_.store(true);
            (void)runAnalysis();
            running_.store(false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

bool AnalysisCore::analyzeNow() { return runAnalysis(); }

bool AnalysisCore::runAnalysis() {
    const std::uint64_t n = written_.load(std::memory_order_acquire);
    const std::uint64_t want = static_cast<std::uint64_t>(kWindowSec * fs_);
    const std::uint64_t len = std::min<std::uint64_t>(want, n);
    if (len < static_cast<std::uint64_t>(fs_)) return false; // less than 1 s
    lastAnalyzedAt_ = n;
    const std::uint64_t from = n - len;
    const auto N = static_cast<std::size_t>(len);
    // copy the window out of the rings (the audio thread is at least 22 s ahead of anything read here)
    cw::AudioBuffer mainBuf(ch_, N, fs_), sideBuf(ch_, N, fs_);
    double sidePk = 0.0, mainPk = 0.0;
    for (int c = 0; c < ch_; ++c)
        for (std::size_t i = 0; i < N; ++i) {
            const std::size_t ri = static_cast<std::size_t>((from + i) % ring_);
            mainBuf.channel(c)[i] = static_cast<double>(capMain_[static_cast<std::size_t>(c)][ri]);
            sideBuf.channel(c)[i] = static_cast<double>(capSide_[static_cast<std::size_t>(c)][ri]);
            sidePk = std::max(sidePk, std::fabs(sideBuf.channel(c)[i]));
            mainPk = std::max(mainPk, std::fabs(mainBuf.channel(c)[i]));
        }
    if (written_.load(std::memory_order_acquire) - from > ring_) return false; // overrun (cannot happen at 8 s of 30)
    Snapshot S;
    S.windowSec = static_cast<double>(N) / fs_;
    S.endSec = static_cast<double>(n) / fs_;
    const bool hasOrig = sidePk > 1e-5 && sideLastActive_.load() > from;
    S.hasOriginal = hasOrig;
    if (mainPk <= 1e-6) {
        S.valid = true;
        S.text = "SILENCE: NOTHING TO ANALYSE";
        std::lock_guard<std::mutex> lk(mtx_);
        S.count = ++count_;
        snap_ = std::move(S);
        return true;
    }
    // ---- artifact map: 1/3-octave spectrogram (the app's DNA features) + the app's click and clip detectors
    const auto bands = cw::dna::thirdOctaveBands(fs_);
    const auto fx = cw::dna::extractFeatures(mainBuf, 1);
    S.bands = static_cast<int>(fx.bands);
    for (const auto& b : bands) S.bandHz.push_back(static_cast<float>(b.centreHz));
    S.bandHz.resize(fx.bands);
    S.mapCols = kMapCols;
    S.mapDb.assign(static_cast<std::size_t>(kMapCols) * fx.bands, -240.0f);
    S.specMain.assign(fx.bands, -240.0f);
    if (fx.frames > 0) {
        std::vector<double> lt(fx.bands, 0.0);
        for (int col = 0; col < kMapCols; ++col) {
            const std::size_t f0 = fx.frames * static_cast<std::size_t>(col) / kMapCols;
            const std::size_t f1 = std::max(f0 + 1, fx.frames * static_cast<std::size_t>(col + 1) / kMapCols);
            for (std::size_t b = 0; b < fx.bands; ++b) {
                double s = 0.0;
                for (std::size_t f = f0; f < f1 && f < fx.frames; ++f) s += fx.bandE[f * fx.bands + b];
                S.mapDb[static_cast<std::size_t>(col) * fx.bands + b] = static_cast<float>(toDb(s / static_cast<double>(f1 - f0)));
            }
        }
        for (std::size_t f = 0; f < fx.frames; ++f)
            for (std::size_t b = 0; b < fx.bands; ++b) lt[b] += fx.bandE[f * fx.bands + b];
        for (std::size_t b = 0; b < fx.bands; ++b) S.specMain[b] = static_cast<float>(toDb(lt[b] / static_cast<double>(fx.frames)));
    }
    const auto rep = cw::analyzeSong(mainBuf, "");
    for (const auto& e : rep.clicks.events)
        if (e.kind == "click") {
            ++S.clicks;
            if (S.clickSec.size() < 256) S.clickSec.push_back(static_cast<float>(static_cast<double>(e.start) / fs_));
        }
    const auto dcfg = cw::declip::configForRate(fs_);
    for (int c = 0; c < ch_; ++c) {
        const auto a = cw::declip::analyzeClipping(mainBuf.channel(c), dcfg);
        S.clipRuns += a.runs;
        S.clipSamples += a.clippedSamples;
        for (std::size_t i = 0; i < a.mask.size(); ++i)
            if (a.mask[i] != 0 && (i == 0 || a.mask[i - 1] == 0) && S.clipSec.size() < 256)
                S.clipSec.push_back(static_cast<float>(static_cast<double>(i) / fs_));
    }
    // ---- DNA and budget
    cw::dna::Settings ds;
    ds.threads = 1;
    if (hasOrig) {
        const auto fo = cw::dna::extractFeatures(sideBuf, 1);
        cw::AudioBuffer resBuf = mainBuf;
        for (int c = 0; c < ch_; ++c)
            for (std::size_t i = 0; i < N; ++i) resBuf.channel(c)[i] -= sideBuf.channel(c)[i];
        const auto fr = cw::dna::extractFeatures(resBuf, 1);
        const auto longTerm = [](const cw::dna::Features& f, std::vector<float>& out) {
            out.assign(f.bands, -240.0f);
            if (f.frames == 0) return;
            for (std::size_t b = 0; b < f.bands; ++b) {
                double s = 0.0;
                for (std::size_t q = 0; q < f.frames; ++q) s += f.bandE[q * f.bands + b];
                out[b] = static_cast<float>(toDb(s / static_cast<double>(f.frames)));
            }
        };
        longTerm(fo, S.specOrig);
        longTerm(fr, S.specResidual);
        auto dna = cw::dna::MusicalDna::analyze(sideBuf, ds);
        if (dna) {
            const auto v = dna->evaluate(mainBuf);
            S.dnaJudged = true;
            S.dnaPass = v.pass;
            S.dnaWorstRatio = v.worstRatio;
            S.dnaWorst = v.worstId;
            for (const auto& cr : v.criteria)
                if (cr.id == v.worstId) S.dnaWorst = cr.name;
            const auto& sm = dna->summary();
            S.tempoBpm = sm.tempoBpm;
            S.voicedShare = sm.voicedShare;
            S.rangeLu = sm.loudnessRangeDb;
            S.stereoCorr = sm.stereoWidthCorr;
        }
        cw::budget::CorrectionBudget budget(sideBuf, cw::budget::Limits::forLevel(cw::budget::Level::Normal));
        const auto br = budget.measure(mainBuf);
        S.budgetJudged = true;
        for (const auto& it : br.items) {
            if (!it.applicable) continue;
            if (it.id == "band") S.bandDb = it.measured;
            else if (it.spent > S.budgetOtherSpent) {
                S.budgetOtherSpent = it.spent;
                S.budgetOtherWorst = it.name;
            }
        }
        char t[200];
        std::snprintf(t, sizeof t, "DNA %s (worst: %s %.0f %% of its limit)", S.dnaJudged ? (S.dnaPass ? "PASS" : "FAIL") : "NOT JUDGED",
                      S.dnaWorst.c_str(), 100.0 * S.dnaWorstRatio);
        S.text = t;
    } else {
        auto dna = cw::dna::MusicalDna::analyze(mainBuf, ds);
        if (dna) {
            const auto& sm = dna->summary();
            S.tempoBpm = sm.tempoBpm;
            S.voicedShare = sm.voicedShare;
            S.rangeLu = sm.loudnessRangeDb;
            S.stereoCorr = sm.stereoWidthCorr;
        }
        S.text = "NO ORIGINAL ON THE SIDE-CHAIN: DNA AND BUDGET NOT JUDGED";
    }
    S.valid = true;
    std::lock_guard<std::mutex> lk(mtx_);
    S.count = ++count_;
    snap_ = std::move(S);
    return true;
}

} // namespace hem::analysis
