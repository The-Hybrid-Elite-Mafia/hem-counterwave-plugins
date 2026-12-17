// HEM HitContour - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HitContourEngine.h"

#include <algorithm>
#include <cmath>

namespace hem::hitcontour {
using namespace hem::dsp;

namespace {
int idx(double v) { return static_cast<int>(std::lround(v)); }
inline double toDb(double a) { return 20.0 * std::log10(std::max(a, 1e-12)); }
inline double rise(double& env, double a, double atk, double rel) { env += (a - env) * (a > env ? atk : rel); return env; }
constexpr double kClipKnee = 0.8912509381337456; // -1 dBFS
constexpr double kLimCeil = 0.9660508789898133;  // -0.3 dBFS
} // namespace

void HitContourEngine::prepare(double fs, int, int) {
    fs_ = fs;
    mix_.setTime(20.0, fs);
    out_.setTime(20.0, fs);
    mix_.snap(P(kMix) / 100.0);
    out_.snap(dbToLin(P(kOutput)));
    colLen_ = std::max(1, static_cast<int>(0.005 * fs));
    pkFall_ = std::exp(-1.0 / (0.3 * fs));
    limRel_ = coefFor(80.0, fs);
    overHoldLen_ = static_cast<int>(0.05 * fs);
    dirty_ = true;
    configure();
    reset();
}

void HitContourEngine::reset() {
    aFast_ = aSlow_ = sFast_ = sSlow_ = 0.0;
    gSm_ = 0.0;
    limG_ = 1.0;
    guardRed_ = maxRed_ = 0.0;
    overs_ = 0;
    overHold_ = 0;
    inPk_ = outPk_ = 0.0;
    colPos_ = histPos_ = 0;
    colIn_ = colOut_ = colGain_ = 0.0;
    hIn_.fill(-120.0f);
    hOut_.fill(-120.0f);
    hGain_.fill(0.0f);
}

void HitContourEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kMix) mix_.target = v / 100.0;
    else if (i == kOutput) out_.target = dbToLin(v);
    else dirty_ = true;
}

void HitContourEngine::action(int id) {
    if (id == 1) {
        overs_ = 0;
        maxRed_ = 0.0;
    }
}

void HitContourEngine::configure() {
    dirty_ = false;
    const double ad = P(kAtkDuration), sd = P(kSusDuration);
    cPeakA_ = coefFor(0.05, fs_);
    cAtkRel_ = coefFor(ad, fs_);        // the fast follower falls back over the same DURATION
    cAtkSlow_ = coefFor(ad, fs_);       // the slow follower rises over DURATION: the gap = the hit's start
    cSusFastRel_ = coefFor(20.0, fs_);  // the fast follower drops right after the hit
    cSusSlowAtk_ = coefFor(5.0, fs_);
    cSusSlowRel_ = coefFor(sd, fs_);    // the slow one holds on over DURATION: the gap = the tail
    cGain_ = coefFor(0.3, fs_);
}

void HitContourEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const double aAmt = P(kAtkAmount) / 100.0 * kMaxDb, sAmt = P(kSusAmount) / 100.0 * kMaxDb;
    const double aGate = gateDb(P(kAtkSens)), sGate = gateDb(P(kSusSens));
    const double aK = sensGain(P(kAtkSens)), sK = sensGain(P(kSusSens));
    const int aShape = idx(P(kAtkShape)), sShape = idx(P(kSusShape)), guard = idx(P(kGuard));
    const bool active = aAmt != 0.0 || sAmt != 0.0;
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        const double a = std::max(std::fabs(x0), std::fabs(x1));
        // followers always run so the screen and a later AMOUNT move start settled
        rise(aFast_, a, cPeakA_, cAtkRel_);
        rise(aSlow_, aFast_, cAtkSlow_, cAtkRel_);
        rise(sFast_, a, cPeakA_, cSusFastRel_);
        rise(sSlow_, a, cSusSlowAtk_, cSusSlowRel_);
        double gDb = 0.0;
        if (active) {
            const double fDb = toDb(aFast_);
            if (aAmt != 0.0 && fDb > aGate) {
                // fade in over the first 6 dB above the gate so a hit at the gate does not switch on abruptly
                const double open = std::min(1.0, (fDb - aGate) / 6.0);
                double t = std::clamp((fDb - toDb(aSlow_)) * aK / 12.0, 0.0, 1.0);
                t = aShape == kNeedle ? t * t * t : aShape == kBlunt ? std::sqrt(t) : t;
                gDb += aAmt * t * open;
            }
            const double ssDb = toDb(sSlow_);
            if (sAmt != 0.0 && ssDb > sGate) {
                const double open = std::min(1.0, (ssDb - sGate) / 6.0);
                double t = std::clamp((ssDb - toDb(sFast_)) * sK / 24.0, 0.0, 1.0);
                t = sShape == kNonLinear ? t * t : sShape == kSoftLinear ? t * t * (3.0 - 2.0 * t) : t;
                gDb += sAmt * t * open;
            }
        }
        gSm_ += (gDb - gSm_) * cGain_;
        const double g = dbToLin(gSm_), m = mix_.next(), o = out_.next();
        double y0 = x0 * (1.0 + (g - 1.0) * m) * o, y1 = x1 * (1.0 + (g - 1.0) * m) * o;
        // GUARD
        const double pk = std::max(std::fabs(y0), std::fabs(y1));
        const bool over = pk > 1.0;
        // one OVER per event: overs closer than 50 ms together belong to the same hit
        if (over) {
            if (overHold_ == 0) ++overs_;
            overHold_ = overHoldLen_;
        } else if (overHold_ > 0) --overHold_;
        double red = 0.0;
        if (guard == kGuardClip) {
            const auto clip = [](double v) {
                const double s = v < 0.0 ? -1.0 : 1.0, av = std::fabs(v);
                if (av <= kClipKnee) return v;
                const double r = 1.0 - kClipKnee;
                return s * (kClipKnee + r * std::tanh((av - kClipKnee) / r));
            };
            const double c0 = clip(y0), c1 = clip(y1);
            if (pk > kClipKnee) red = toDb(pk) - toDb(std::max(std::fabs(c0), std::fabs(c1)));
            y0 = c0;
            y1 = c1;
        } else if (guard == kGuardLimit) {
            const double need = pk > kLimCeil ? kLimCeil / pk : 1.0;
            limG_ = need < limG_ ? need : limG_ + (1.0 - limG_) * limRel_;
            limG_ = std::min(limG_, need);
            y0 *= limG_;
            y1 *= limG_;
            red = -toDb(limG_);
        }
        guardRed_ = red > guardRed_ ? red : guardRed_ * pkFall_;
        maxRed_ = std::max(maxRed_, red);
        if (bypass) { y0 = x0; y1 = x1; }
        out[0][i] = static_cast<float>(y0);
        if (nch > 1) out[1][i] = static_cast<float>(y1);
        // meters + scrolling history
        const double oa = std::max(std::fabs(y0), std::fabs(y1));
        inPk_ = a > inPk_ ? a : inPk_ * pkFall_;
        outPk_ = oa > outPk_ ? oa : outPk_ * pkFall_;
        colIn_ = std::max(colIn_, a);
        colOut_ = std::max(colOut_, oa);
        if (std::fabs(gSm_) > std::fabs(colGain_)) colGain_ = gSm_;
        if (++colPos_ >= colLen_) {
            colPos_ = 0;
            const auto h = static_cast<std::size_t>(histPos_);
            hIn_[h] = static_cast<float>(toDb(colIn_));
            hOut_[h] = static_cast<float>(toDb(colOut_));
            hGain_[h] = static_cast<float>(colGain_);
            histPos_ = (histPos_ + 1) % kHistN;
            colIn_ = colOut_ = colGain_ = 0.0;
        }
    }
}

void HitContourEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInDb, static_cast<float>(toDb(inPk_)));
    t.set(kTOutDb, static_cast<float>(toDb(outPk_)));
    t.set(kTGainDb, static_cast<float>(gSm_));
    t.set(kTGuardRed, static_cast<float>(guardRed_));
    t.set(kTOvers, static_cast<float>(overs_));
    t.set(kTMaxRed, static_cast<float>(maxRed_));
    for (int k = 0; k < kHistN; ++k) {
        const auto s = static_cast<std::size_t>((histPos_ + k) % kHistN);
        t.set(kTHistIn + k, hIn_[s]);
        t.set(kTHistOut + k, hOut_[s]);
        t.set(kTHistGain + k, hGain_[s]);
    }
}

} // namespace hem::hitcontour
