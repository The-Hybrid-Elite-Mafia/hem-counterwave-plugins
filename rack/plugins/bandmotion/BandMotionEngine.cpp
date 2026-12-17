// HEM BandMotion - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandMotionEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::bandmotion {
using namespace hem::dsp;
namespace eqs = hem::eqs;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kKnee = 6.0, kSlope = 0.75; // 4:1
int shapeOf(double t) {
    const int i = static_cast<int>(std::lround(t));
    return i == kLowShelf ? eqs::kLowShelf : i == kHighShelf ? eqs::kHighShelf : eqs::kBell;
}
double amount(double over) {
    if (over <= -kKnee / 2) return 0.0;
    if (over >= kKnee / 2) return kSlope * over;
    return kSlope * (over + kKnee / 2) * (over + kKnee / 2) / (2.0 * kKnee);
}
eqs::BandSpec cutSpec(bool hp, double f, double slope) {
    eqs::BandSpec s;
    s.shape = hp ? eqs::kLowCut : eqs::kHighCut;
    s.f = f;
    s.order = static_cast<int>(std::lround(slope)) + 1;
    return s;
}
} // namespace

double BandMotionEngine::curveDb(const std::vector<double>& v, const double* dyn, double f, double fs) {
    const auto P = [&](int i) { return v[static_cast<std::size_t>(i)]; };
    double db = 0.0;
    for (int b = 0; b < kBands; ++b) {
        if (P(bp(b, kEnable)) < 0.5) continue;
        eqs::BandSpec s;
        s.shape = shapeOf(P(bp(b, kType)));
        s.f = P(bp(b, kFreq));
        s.q = P(bp(b, kQ));
        s.g = std::clamp(P(bp(b, kGain)) + (dyn ? dyn[b] : 0.0), -30.0, 18.0);
        db += eqs::bandDb(eqs::design(s, fs), f, fs);
    }
    if (P(kHpOn) > 0.5) db += eqs::bandDb(eqs::design(cutSpec(true, P(kHpFreq), P(kHpSlope)), fs), f, fs);
    if (P(kLpOn) > 0.5) db += eqs::bandDb(eqs::design(cutSpec(false, P(kLpFreq), P(kLpSlope)), fs), f, fs);
    return db;
}

void BandMotionEngine::prepare(double fs, int, int) {
    fs_ = fs;
    mix_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    mix_.snap(P(kMix) / 100.0);
    outG_.snap(dbToLin(P(kOutput)));
    fall_ = std::exp(-1.0 / (0.010 * fs));
    an_.prepare(fs);
    bandDirty_.fill(true);
    dirty_ = true;
    configure();
    reset();
}

void BandMotionEngine::reset() {
    for (auto& b : band_) b.reset();
    hp_.reset();
    lp_.reset();
    hpSolo_.reset();
    lpSolo_.reset();
    for (auto& d : det_)
        for (auto& q : d) q.reset();
    env_ = dyn_ = over_ = {};
    lvl_.fill(-120.0);
    designed_.fill(1e9);
    held_.fill(-120.0f);
    scPk_ = 0.0;
    outPk_ = {};
    count_ = 0;
}

void BandMotionEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kMix) mix_.target = v / 100.0;
    else if (i == kOutput) outG_.target = dbToLin(v);
    else if (i < kBands * kPerBand) bandDirty_[static_cast<std::size_t>(i / kPerBand)] = true;
    dirty_ = true;
}

void BandMotionEngine::design(int b) {
    const std::size_t i = static_cast<std::size_t>(b);
    eqs::BandSpec s;
    s.shape = shapeOf(B(b, kType));
    s.f = B(b, kFreq);
    s.q = B(b, kQ);
    s.on = B(b, kEnable) > 0.5;
    s.g = std::clamp(B(b, kGain) + dyn_[i], -30.0, 18.0);
    band_[i].set(eqs::design(s, fs_));
    designed_[i] = s.g;
}

void BandMotionEngine::configure() {
    dirty_ = false;
    for (int b = 0; b < kBands; ++b) {
        const std::size_t i = static_cast<std::size_t>(b);
        if (bandDirty_[i]) {
            const double w0 = 2.0 * kPi * std::clamp(B(b, kFreq), 5.0, 0.49 * fs_) / fs_;
            const Coefs c = matched(proto::bandPass(std::clamp(B(b, kQ), 0.1, 10.0)), w0);
            det_[i][0].c = det_[i][1].c = c;
            design(b);
            bandDirty_[i] = false;
        }
        aC_[i] = coefFor(B(b, kAttack), fs_);
        rC_[i] = coefFor(B(b, kRelease), fs_);
    }
    hp_.set(P(kHpOn) > 0.5 ? eqs::design(cutSpec(true, P(kHpFreq), P(kHpSlope)), fs_) : eqs::BandCoefs{});
    lp_.set(P(kLpOn) > 0.5 ? eqs::design(cutSpec(false, P(kLpFreq), P(kLpSlope)), fs_) : eqs::BandCoefs{});
    hpSolo_.set(P(kHpOn) > 0.5 && P(kHpSolo) > 0.5 ? eqs::design(cutSpec(false, P(kHpFreq), P(kHpSlope)), fs_) : eqs::BandCoefs{});
    lpSolo_.set(P(kLpOn) > 0.5 && P(kLpSolo) > 0.5 ? eqs::design(cutSpec(true, P(kLpFreq), P(kLpSlope)), fs_) : eqs::BandCoefs{});
    const int avg = static_cast<int>(std::lround(P(kAnAvg)));
    an_.setSmoothing(avg == kAverage ? 0.95 : 0.7);
    const int mode = avg * 16 + static_cast<int>(std::lround(P(kAnSrc))) * 4 + static_cast<int>(std::lround(P(kAnChan)));
    if (mode != heldMode_) { held_.fill(-120.0f); heldMode_ = mode; }
}

void BandMotionEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool ext = std::lround(P(kScSource)) == kExternal && side && sideCh > 0;
    const bool full = std::lround(P(kDetector)) == kFullRange;
    const bool autoRel = std::lround(P(kRelMode)) == kRelAuto;
    const bool hpSolo = P(kHpSolo) > 0.5 && P(kHpOn) > 0.5, lpSolo = P(kLpSolo) > 0.5 && P(kLpOn) > 0.5;
    const bool scSolo = P(kScSolo) > 0.5;
    const int sel = static_cast<int>(std::lround(P(kSelBand))) - 1; // -1 = HP, 6 = LP
    const int hpMode = static_cast<int>(std::lround(P(kHpChan))), lpMode = static_cast<int>(std::lround(P(kLpChan)));
    const int anSrc = static_cast<int>(std::lround(P(kAnSrc))), anCh = static_cast<int>(std::lround(P(kAnChan)));
    std::array<int, kBands> mode{};
    for (int b = 0; b < kBands; ++b) mode[static_cast<std::size_t>(b)] = static_cast<int>(std::lround(B(b, kChan)));
    for (int i = 0; i < frames; ++i) {
        if ((count_++ & 15) == 0)
            for (int b = 0; b < kBands; ++b) {
                const std::size_t bi = static_cast<std::size_t>(b);
                if (std::fabs(std::clamp(B(b, kGain) + dyn_[bi], -30.0, 18.0) - designed_[bi]) > 0.02) design(b);
            }
        const double xl = in[0][i], xr = in[nch > 1 ? 1 : 0][i];
        const double kl = ext ? side[0][i] : xl, kr = ext ? side[std::min(1, sideCh - 1)][i] : xr;
        scPk_ = std::max(scPk_, std::max(std::fabs(kl), std::fabs(kr)));
        double l = xl, r = xr;
        double soloOut[2] = {0.0, 0.0};
        bool soloing = false;
        {
            if (hpSolo) {
                double sl = l, sr = r;
                hpSolo_.apply(hpMode, sl, sr, nch);
                if (hpMode != kStereo && nch > 1) { // only the filtered channel's removed part
                    const double m = 0.5 * (sl + sr), sd = 0.5 * (sl - sr);
                    sl = hpMode == kMid ? m : sd;
                    sr = hpMode == kMid ? m : -sd;
                }
                soloOut[0] += sl;
                soloOut[1] += sr;
                soloing = true;
            }
            hp_.apply(hpMode, l, r, nch);
        }
        double keySel[2] = {0.0, 0.0};
        for (int b = 0; b < kBands; ++b) {
            const std::size_t bi = static_cast<std::size_t>(b);
            if (B(b, kEnable) < 0.5) { dyn_[bi] = 0.0; continue; }
            const int m = mode[bi];
            // the detector reads the band's channel: L / R (louder side), the mid, or the side
            double a0 = m == kStereo ? kl : m == kMid ? 0.5 * (kl + kr) : 0.5 * (kl - kr);
            double a1 = m == kStereo ? kr : a0;
            if (!full) {
                a0 = det_[bi][0].tick(a0);
                a1 = m == kStereo ? det_[bi][1].tick(a1) : a0;
            }
            if (b == sel) { keySel[0] = a0; keySel[1] = a1; }
            const double a = std::max(std::fabs(a0), std::fabs(a1));
            env_[bi] = a > env_[bi] ? a : env_[bi] * fall_;
            const double lv = 20.0 * std::log10(std::max(env_[bi], 1e-9));
            lvl_[bi] = lv;
            const double target = -std::min(amount(lv - B(b, kThr)), -B(b, kRange));
            const double cur = dyn_[bi];
            double rc = rC_[bi];
            if (autoRel) {
                // AUTO: lets go 4x faster after a short peak, at the set RELEASE after ~0.5 s of reduction
                over_[bi] = target < -0.5 ? std::min(1.0, over_[bi] + 1.0 / (0.5 * fs_)) : over_[bi] * (1.0 - 1.0 / (0.5 * fs_));
                rc = 1.0 - std::pow(1.0 - rC_[bi], 4.0 - 3.0 * over_[bi]);
            }
            dyn_[bi] += (target - cur) * (target < cur ? aC_[bi] : rc);
            band_[bi].apply(m, l, r, nch);
        }
        {
            if (lpSolo) {
                double sl = l, sr = r;
                lpSolo_.apply(lpMode, sl, sr, nch);
                if (lpMode != kStereo && nch > 1) {
                    const double m = 0.5 * (sl + sr), sd = 0.5 * (sl - sr);
                    sl = lpMode == kMid ? m : sd;
                    sr = lpMode == kMid ? m : -sd;
                }
                soloOut[0] += sl;
                soloOut[1] += sr;
                soloing = true;
            }
            lp_.apply(lpMode, l, r, nch);
        }
        if (soloing) { l = soloOut[0]; r = soloOut[1]; }
        if (scSolo) {
            if (sel >= 0 && sel < kBands && !full) { l = keySel[0]; r = keySel[1]; }
            else { l = kl; r = kr; }
        }
        const double mx = mix_.next(), og = outG_.next();
        double yl = (mx >= 1.0 ? l : xl + (l - xl) * mx) * og, yr = (mx >= 1.0 ? r : xr + (r - xr) * mx) * og;
        if (bypass) { yl = xl; yr = xr; }
        out[0][i] = static_cast<float>(yl);
        if (nch > 1) out[1][i] = static_cast<float>(yr);
        outPk_[0] = std::max(outPk_[0], std::fabs(yl));
        outPk_[1] = std::max(outPk_[1], std::fabs(nch > 1 ? yr : yl));
        if (anSrc != kAnOff) {
            const double sl = anSrc == kPre ? xl : anSrc == kPost ? yl : kl, sr = anSrc == kPre ? xr : anSrc == kPost ? yr : kr;
            const double v = anCh == kAnL ? sl : anCh == kAnR ? sr : anCh == kAnMid ? 0.5 * (sl + sr) : 0.5 * (sl - sr);
            an_.push(static_cast<float>(v));
        }
    }
}

void BandMotionEngine::publish(hem::rack::Telemetry& t) {
    for (int b = 0; b < kBands; ++b) {
        t.set(kTDyn0 + b, static_cast<float>(dyn_[static_cast<std::size_t>(b)]));
        t.set(kTLvl0 + b, static_cast<float>(lvl_[static_cast<std::size_t>(b)]));
    }
    t.set(kTSc, static_cast<float>(linToDb(scPk_)));
    t.set(kTOutL, static_cast<float>(linToDb(outPk_[0])));
    t.set(kTOutR, static_cast<float>(linToDb(outPk_[1])));
    scPk_ *= 0.7;
    outPk_[0] *= 0.7;
    outPk_[1] *= 0.7;
    const bool off = std::lround(P(kAnSrc)) == kAnOff;
    const bool pink = std::lround(P(kAnTilt)) == kPink;
    const bool peak = std::lround(P(kAnDet)) == kAnPeak, maxHold = std::lround(P(kAnAvg)) == kMaxHold;
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) {
        float db = off ? -120.0f : an_.db(i);
        if (pink && !off) db += static_cast<float>(3.0 * std::log2(hem::dsp::Analyzer::freqOf(i) / 1000.0));
        float& h = held_[static_cast<std::size_t>(i)];
        if (maxHold) h = std::max(h, db);
        else if (peak) h = std::max(db, h - 1.0f); // ~20 dB / s at the 20 Hz meter rate
        else h = db;
        t.set(kTSpec + i, off ? -120.0f : h);
    }
}

} // namespace hem::bandmotion
