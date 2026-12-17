// HEM ReelAura - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ReelAuraEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::reelaura {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
// tape stocks for the three characters (pinning k, reversible c, coupling alpha, headroom dB)
struct Stock { double k, c, alpha, headroomDb, hyst; };
constexpr Stock kStock[3] = {
    {0.30, 0.20, 0.08, 4.0, 0.15},  // A: modern high-output
    {0.42, 0.12, 0.10, 0.0, 0.25},  // B: classic
    {0.58, 0.08, 0.12, -5.0, 0.40}, // C: vintage consumer
};
constexpr double kWowDev = 0.004, kFlutDev = 0.0015, kWowCapMs = 3.0, kFlutCapMs = 1.0;
inline double hermite(const std::vector<double>& b, int len, int pos, double d) {
    // delay d samples behind the newest sample (at pos - 1)
    const int i = static_cast<int>(d);
    const double f = d - i;
    auto at = [&](int k) { int j = pos - 1 - k; while (j < 0) j += len; return b[static_cast<std::size_t>(j)]; };
    const double xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
    const double c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}
} // namespace

void ReelAuraEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& o : os_) o.setFactorLog2(1);
    baseD_ = static_cast<int>(std::ceil((kWowCapMs + kFlutCapMs + 0.5) * 0.001 * fs)) + 2;
    lat_ = os_[0].latency() + baseD_;
    wlen_ = 2 * baseD_ + 8;
    for (auto& w : wbuf_) w.assign(static_cast<std::size_t>(wlen_), 0.0);
    dryL_.prepare(lat_ + 2);
    dryR_.prepare(lat_ + 2);
    dlL_.prepare(static_cast<int>(2.05 * fs) + 4);
    dlR_.prepare(static_cast<int>(2.05 * fs) + 4);
    for (int c = 0; c < 2; ++c) {
        inG_[static_cast<std::size_t>(c)].setTime(20.0, fs);
        outG_[static_cast<std::size_t>(c)].setTime(20.0, fs);
    }
    dTL_.setTime(120.0, fs);
    dTR_.setTime(120.0, fs);
    lvL_.setTime(20.0, fs);
    lvR_.setTime(20.0, fs);
    dcR_ = std::exp(-2.0 * kPi * 5.0 / fs);
    driftC_ = coefFor(300.0, fs);
    vuC_ = coefFor(300.0, fs);
    for (int c = 0; c < 2; ++c) hissHp_[static_cast<std::size_t>(c)].c = bilinear(proto::highPass(0.5), 2.0 * kPi * 1500.0 / fs);
    dirty_ = true;
    configure();
    inG_[0].snap(inG_[0].target);
    inG_[1].snap(inG_[1].target);
    outG_[0].snap(outG_[0].target);
    outG_[1].snap(outG_[1].target);
    dTL_.snap(dTL_.target);
    dTR_.snap(dTR_.target);
    lvL_.snap(lvL_.target);
    lvR_.snap(lvR_.target);
    reset();
}

void ReelAuraEngine::reset() {
    for (auto& j : ja_) j.reset();
    for (auto& o : os_) o.reset();
    for (auto& ch : f_) for (auto& q : ch) q.reset();
    for (auto& w : wbuf_) std::fill(w.begin(), w.end(), 0.0);
    for (auto* b : {&hissHp_, &dHp_, &dLp_}) for (auto& q : *b) q.reset();
    dryL_.reset();
    dryR_.reset();
    dlL_.reset();
    dlR_.reset();
    wpos_ = 0;
    dcX_[0] = dcX_[1] = dcY_[0] = dcY_[1] = 0.0;
    phW_ = phF_ = drift_ = driftT_ = 0.0;
    driftCount_ = 0;
    vuIn_[0] = vuIn_[1] = vuOut_[0] = vuOut_[1] = 0.0;
    clip_ = false;
}

void ReelAuraEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kInL || i == kInR) inG_[static_cast<std::size_t>(i - kInL)].target = dbToLin(v);
    else if (i == kOutL || i == kOutR) outG_[static_cast<std::size_t>(i - kOutL)].target = dbToLin(v);
    else if (i != kCal && i != kVuSource && i != kBypass) dirty_ = true;
}

void ReelAuraEngine::action(int id) {
    if (id == 1) clip_ = false;
}

void ReelAuraEngine::configure() {
    dirty_ = false;
    const int ch = std::clamp(I(kCharacter), 0, 2), bias = std::clamp(I(kBias), 0, 2);
    const Stock& s = kStock[ch];
    const double bDb = bias == kBiasNom ? 0.0 : bias == kBias3 ? 3.0 : 5.0;
    // over-bias: more reversible share, narrower loop, less raw loop left, more headroom
    const double c = std::clamp(s.c * std::pow(2.0, bDb / 8.0), 0.01, 0.9), k = std::clamp(s.k * std::pow(2.0, -bDb / 12.0), 0.05, 2.0);
    for (auto& j : ja_) {
        j.k = k;
        j.c = c;
        j.alpha = s.alpha;
    }
    hyst_ = s.hyst * (1.0 - bDb / 8.0);
    hScale_ = 2.0 * std::pow(10.0, ((P(kSaturation) - 50.0) * 0.36 - s.headroomDb - 0.5 * bDb) / 20.0);
    norm_ = 1.0 / hem::tape::tapeGain(k, c, s.alpha, hyst_, hScale_);
    // machine EQ from the tape speed
    const double sp = std::clamp((P(kSpeed) - 7.5) / 7.5, 0.0, 1.0), w = 2.0 * kPi / fs_;
    const double emDb = 8.0 - 3.0 * sp, emHz = 2500.0 + 1500.0 * sp, bumpHz = 32.0 + 20.0 * sp;
    const double gapHz = 12000.0 * std::pow(2.0, sp);
    gapOn_ = gapHz < 0.45 * fs_ && gapHz < 20000.0;
    Coefs fc[kNumFilt];
    fc[kPre] = bilinear(proto::highShelf(emDb, 0.707), w * emHz);
    fc[kDe] = bilinear(proto::highShelf(-emDb, 0.707), w * emHz);
    fc[kBiasSh] = bilinear(proto::highShelf(-0.6 * bDb, 0.707), w * 8000.0);
    fc[kBump] = bilinear(proto::peak(3.0 - 0.8 * sp, 1.2 + 0.2 * sp), w * bumpHz);
    fc[kDip] = bilinear(proto::peak(-1.2 + 0.2 * sp, 1.4), w * 2.2 * bumpHz);
    fc[kGap] = bilinear(proto::lowPass(0.6), w * std::min(gapHz, 0.45 * fs_));
    if (ch == kCharA) {
        fc[kV1] = bilinear(proto::peak(0.0, 1.0), w * 1000.0);
        fc[kV2] = fc[kV1];
    } else if (ch == kCharB) {
        fc[kV1] = bilinear(proto::lowShelf(1.0, 0.707), w * 150.0);
        fc[kV2] = bilinear(proto::highShelf(-1.0, 0.707), w * 10000.0);
    } else {
        fc[kV1] = bilinear(proto::lowShelf(2.0, 0.707), w * 120.0);
        fc[kV2] = bilinear(proto::highShelf(-2.5, 0.707), w * 7000.0);
    }
    for (auto& chf : f_) for (int q = 0; q < kNumFilt; ++q) chf[static_cast<std::size_t>(q)].c = fc[q];
    // wow & flutter: modulation amplitude (samples) for the pitch deviation at the chosen rate, capped by the tape path
    wowA_ = std::min(kWowDev * P(kWowDepth) / 100.0 * fs_ / (2.0 * kPi * P(kWowRate)), kWowCapMs * 0.001 * fs_);
    flutA_ = std::min(kFlutDev * P(kFlutDepth) / 100.0 * fs_ / (2.0 * kPi * P(kFlutRate)), kFlutCapMs * 0.001 * fs_);
    hiss_ = P(kNoiseOn) > 0.5 ? dbToLin(-96.0 + 0.4 * P(kNoiseLevel)) : 0.0;
    // delay times (SYNC = nearest note at the host tempo; LINK = right follows left)
    syncIdxL_ = P(kSyncL) > 0.5 ? syncIndex(P(kTimeL), bpm_) : -1;
    tMsL_ = syncIdxL_ >= 0 ? syncMs(syncIdxL_, bpm_) : P(kTimeL);
    const bool link = P(kLink) > 0.5;
    syncIdxR_ = link ? syncIdxL_ : P(kSyncR) > 0.5 ? syncIndex(P(kTimeR), bpm_) : -1;
    tMsR_ = link ? tMsL_ : syncIdxR_ >= 0 ? syncMs(syncIdxR_, bpm_) : P(kTimeR);
    dTL_.target = std::clamp(tMsL_, 1.0, 2000.0) * 0.001 * fs_;
    dTR_.target = std::clamp(tMsR_, 1.0, 2000.0) * 0.001 * fs_;
    lvL_.target = P(kLevelL) <= -59.95 ? 0.0 : dbToLin(P(kLevelL));
    lvR_.target = P(kLevelR) <= -59.95 ? 0.0 : dbToLin(P(kLevelR));
    dHpOn_ = P(kDlHp) > 20.5;
    dLpOn_ = P(kDlLp) < 19999.0;
    if (dHpOn_) dHp_[0].c = dHp_[1].c = bilinear(proto::highPass(0.7071), w * std::min(P(kDlHp), 0.45 * fs_));
    if (dLpOn_) dLp_[0].c = dLp_[1].c = bilinear(proto::lowPass(0.7071), w * std::min(P(kDlLp), 0.45 * fs_));
}

void ReelAuraEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const int track = I(kTrack), type = I(kDlType);
    const bool send = I(kRouting) == kSendReturn, wobble = wowA_ > 0.0 || flutA_ > 0.0;
    const double dW = 2.0 * kPi * P(kWowRate) / fs_, dF = 2.0 * kPi * P(kFlutRate) / fs_;
    const double hs = hScale_, hy = hyst_;
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        dryL_.push(static_cast<float>(x0));
        dryR_.push(static_cast<float>(x1));
        // ---------------- INPUT faders + TRACK SELECT
        double v[2] = {x0 * inG_[0].next(), x1 * inG_[1].next()};
        if (track == kTrackA) v[1] = v[0];
        else if (track == kTrackB) v[0] = v[1];
        for (int c = 0; c < 2; ++c) vuIn_[c] += (v[c] * v[c] - vuIn_[c]) * vuC_;
        // ---------------- TAPE
        for (int c = 0; c < 2; ++c) {
            auto& F = f_[static_cast<std::size_t>(c)];
            auto& j = ja_[static_cast<std::size_t>(c)];
            double y = F[kPre].tick(v[c]);
            y = os_[static_cast<std::size_t>(c)].tick(y, [&j, hs, hy](double s) { return hem::tape::tapeMag(j, hs * s, hy); }) * norm_;
            const double dc = y - dcX_[c] + dcR_ * dcY_[c];
            dcX_[c] = y;
            dcY_[c] = dc;
            y = F[kDe].tick(dc);
            y = F[kBiasSh].tick(y);
            y = F[kBump].tick(y);
            y = F[kDip].tick(y);
            if (gapOn_) y = F[kGap].tick(y);
            y = F[kV1].tick(y);
            y = F[kV2].tick(y);
            wbuf_[static_cast<std::size_t>(c)][static_cast<std::size_t>(wpos_)] = y;
        }
        wpos_ = wpos_ + 1 >= wlen_ ? 0 : wpos_ + 1;
        double d = baseD_;
        if (wobble) {
            if (--driftCount_ <= 0) {
                rng_ = rng_ * 1664525u + 1013904223u;
                driftT_ = (static_cast<double>(rng_ >> 8) / 16777216.0) * 2.0 - 1.0;
                driftCount_ = static_cast<int>(0.4 * fs_);
            }
            drift_ += (driftT_ - drift_) * driftC_;
            phW_ += dW;
            phF_ += dF;
            if (phW_ > 2.0 * kPi) phW_ -= 2.0 * kPi;
            if (phF_ > 2.0 * kPi) phF_ -= 2.0 * kPi;
            d += wowA_ * (0.8 * std::sin(phW_) + 0.2 * drift_) + flutA_ * std::sin(phF_);
        }
        double t[2];
        for (int c = 0; c < 2; ++c) t[c] = hermite(wbuf_[static_cast<std::size_t>(c)], wlen_, wpos_, d);
        // ---------------- NOISE + OUTPUT faders
        if (hiss_ > 0.0)
            for (int c = 0; c < 2; ++c) {
                rng_ = rng_ * 1664525u + 1013904223u;
                const double n = (static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0) * 1.732;
                t[c] += hissHp_[static_cast<std::size_t>(c)].tick(n) * hiss_ * 2.0;
            }
        t[0] *= outG_[0].next();
        t[1] *= outG_[1].next();
        for (int c = 0; c < 2; ++c) vuOut_[c] += (t[c] * t[c] - vuOut_[c]) * vuC_;
        // ---------------- DELAY
        const double tl = dTL_.next(), tr = dTR_.next(), gl = lvL_.next(), gr = lvR_.next();
        const double eL = dlL_.tapf(std::max(0.0, tl - 1.0)), eR = dlR_.tapf(std::max(0.0, tr - 1.0));
        double wL = t[0], wR = t[1];
        if (type == kFeedback) {
            wL += 0.5 * std::tanh(eL);
            wR += 0.5 * std::tanh(eR);
        } else if (type == kPingPong) {
            wL = 0.5 * (t[0] + t[1]) + 0.5 * std::tanh(eR);
            wR = 0.5 * std::tanh(eL);
        }
        if (dHpOn_) { wL = dHp_[0].tick(wL); wR = dHp_[1].tick(wR); }
        if (dLpOn_) { wL = dLp_[0].tick(wL); wR = dLp_[1].tick(wR); }
        dlL_.push(static_cast<float>(wL));
        dlR_.push(static_cast<float>(wR));
        double o0 = (send ? 0.0 : t[0]) + eL * gl, o1 = (send ? 0.0 : t[1]) + eR * gr;
        if (bypass) {
            o0 = dryL_.tap(lat_);
            o1 = dryR_.tap(lat_);
        }
        out[0][i] = static_cast<float>(o0);
        if (nch > 1) out[1][i] = static_cast<float>(o1);
        if (std::max(std::fabs(o0), std::fabs(o1)) > 1.0) clip_ = true;
    }
    reel_ += 360.0 * (0.45 + 0.45 * std::clamp((P(kSpeed) - 7.5) / 7.5, 0.0, 1.0)) * frames / fs_;
    if (reel_ >= 360.0) reel_ -= 360.0;
}

void ReelAuraEngine::publish(hem::rack::Telemetry& t) {
    const bool src = I(kVuSource) == 1;
    for (int c = 0; c < 2; ++c) {
        const double ms = src ? vuOut_[c] : vuIn_[c];
        t.set(c == 0 ? kTVuA : kTVuB, static_cast<float>(10.0 * std::log10(std::max(2.0 * ms, 1e-20)) + 18.0 - P(kCal)));
    }
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    t.set(kTReel, static_cast<float>(reel_));
    t.set(kTSyncL, static_cast<float>(syncIdxL_));
    t.set(kTSyncR, static_cast<float>(syncIdxR_));
    t.set(kTTimeL, static_cast<float>(tMsL_));
    t.set(kTTimeR, static_cast<float>(tMsR_));
}

} // namespace hem::reelaura
