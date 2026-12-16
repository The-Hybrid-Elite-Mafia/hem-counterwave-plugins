// HEM BandCouncil - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "BandCouncilEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::bandc {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kFreeIdx[2] = {0, kBandsN - 1};
Coefs allpass2(double w0, double q) {
    // second-order allpass: (1 - a s + s^2) / (1 + a s + s^2), a = 1/q, pre-warped bilinear
    const double k = std::tan(w0 / 2.0), a = 1.0 / q;
    const double n = 1.0 / (1.0 + a * k + k * k);
    Coefs c;
    c.b0 = (1.0 - a * k + k * k) * n;
    c.b1 = 2.0 * (k * k - 1.0) * n;
    c.b2 = 1.0;
    c.a1 = c.b1;
    c.a2 = c.b0;
    return c;
}
hem::eqs::BandCoefs bell(double f, double g, double q, double fs) {
    if (std::fabs(g) < 1e-9) return hem::eqs::BandCoefs{};
    hem::eqs::BandSpec s;
    s.shape = hem::eqs::kBell;
    s.f = f;
    s.g = g;
    s.q = q;
    s.order = 2;
    return hem::eqs::design(s, fs);
}
} // namespace

double BandCouncilEngine::staticDb(const std::array<double, kNumParams>& v, double f, double fs) {
    const auto P = [&](int k) { return v[static_cast<std::size_t>(k)]; };
    double db = 0.0;
    for (int w = 0; w < 2; ++w) {
        const int b = kFreeIdx[w];
        if (P(bandParam(b, kBandBypass)) > 0.5) continue;
        db += hem::eqs::bandDb(bell(P(bandParam(b, kFreq)), P(bandParam(b, kGain)), P(bandParam(b, kQ)), fs), f, fs);
    }
    // crossover bands: each band's GAIN weighted by how much of f it carries (LR4 power split)
    const double lx = P(kLowX), mx = std::max(P(kMidX), lx * 1.25), hx = std::max(P(kHighX), mx * 1.25);
    const auto lp = [](double f0, double x) { const double r = std::pow(x / f0, 4.0); return 1.0 / (1.0 + r); };
    const double w[4] = {lp(lx, f) * lp(mx, f), (1.0 - lp(lx, f)) * lp(mx, f), (1.0 - lp(mx, f)) * lp(hx, f), (1.0 - lp(mx, f)) * (1.0 - lp(hx, f))};
    double lin = 0.0;
    for (int k = 0; k < 4; ++k) {
        const double g = P(bandParam(k + 1, kBandBypass)) > 0.5 ? 0.0 : P(bandParam(k + 1, kGain));
        lin += w[k] * std::pow(10.0, g / 10.0);
    }
    return db + 10.0 * std::log10(std::max(lin, 1e-12));
}

void BandCouncilEngine::prepare(double fs, int, int) {
    fs_ = fs;
    an_.prepare(fs);
    msC_ = coefFor(10.0, fs);
    fall_ = std::exp(-1.0 / (0.002 * fs));
    dirty_ = true;
    configure();
    reset();
}

void BandCouncilEngine::reset() {
    for (auto* a : {&lpM_, &hpM_, &lpL_, &hpL_, &lpH_, &hpH_, &sLpM_, &sHpM_, &sLpL_, &sHpL_, &sLpH_, &sHpH_})
        for (auto& f : *a) f.reset();
    for (auto& a : apH_) a.reset();
    for (auto& a : apL_) a.reset();
    for (int w = 0; w < 2; ++w) {
        for (auto& c : freeEq_[static_cast<std::size_t>(w)]) c.reset();
        for (auto& d : freeDet_[static_cast<std::size_t>(w)]) d.reset();
        for (auto& d : freeListen_[static_cast<std::size_t>(w)]) d.reset();
        freeShown_[static_cast<std::size_t>(w)] = 1e9;
        designFree(w, B(kFreeIdx[w], kGain));
    }
    env_ = {};
    gr_ = {};
    lvl_ = {};
    mEnv_ = mMs_ = mGr_ = mHot_ = 0.0;
    clip_[0] = clip_[1] = false;
}

void BandCouncilEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    dirty_ = true;
}

void BandCouncilEngine::designFree(int w, double gainDb) {
    const int b = kFreeIdx[w];
    const auto c = bell(B(b, kFreq), gainDb, B(b, kQ), fs_);
    for (auto& ch : freeEq_[static_cast<std::size_t>(w)]) ch.set(0, c);
    freeShown_[static_cast<std::size_t>(w)] = gainDb;
}

void BandCouncilEngine::configure() {
    dirty_ = false;
    const double q = P(kXQ);
    const double lx = std::min(P(kLowX), 0.45 * fs_), mx = std::min(std::max(P(kMidX), lx * 1.25), 0.45 * fs_),
                 hx = std::min(std::max(P(kHighX), mx * 1.25), 0.45 * fs_);
    const auto set = [&](std::array<Lr4, 2>& f, bool high, double fc) {
        const Coefs c = bilinear(high ? proto::highPass(q) : proto::lowPass(q), 2.0 * kPi * fc / fs_);
        for (auto& s : f) { s.a.c = c; s.b.c = c; }
    };
    set(lpM_, false, mx); set(hpM_, true, mx); set(lpL_, false, lx); set(hpL_, true, lx); set(lpH_, false, hx); set(hpH_, true, hx);
    set(sLpM_, false, mx); set(sHpM_, true, mx); set(sLpL_, false, lx); set(sHpL_, true, lx); set(sLpH_, false, hx); set(sHpH_, true, hx);
    for (auto& a : apH_) a.c = allpass2(2.0 * kPi * hx / fs_, q);
    for (auto& a : apL_) a.c = allpass2(2.0 * kPi * lx / fs_, q);
    for (int w = 0; w < 2; ++w) {
        const int b = kFreeIdx[w];
        const Coefs d = bilinear(proto::bandPass(B(b, kQ)), 2.0 * kPi * std::min(B(b, kFreq), 0.45 * fs_) / fs_);
        for (auto& x : freeDet_[static_cast<std::size_t>(w)]) x.c = d;
        for (auto& x : freeListen_[static_cast<std::size_t>(w)]) x.c = d;
        freeShown_[static_cast<std::size_t>(w)] = 1e9; // redesign the bell at the next sample
    }
    for (int b = 0; b < kBandsN; ++b) {
        att_[static_cast<std::size_t>(b)] = coefFor(B(b, kAttack), fs_);
        rel_[static_cast<std::size_t>(b)] = coefFor(B(b, kRelease), fs_);
    }
    mAtt_ = coefFor(P(kMAttack), fs_);
    mRel_ = coefFor(P(kMRelease), fs_);
}

double BandCouncilEngine::gainComputer(double lv, double thr, double range, double knee) {
    const double over = lv - thr, slope = 1.0 - 1.0 / kRatio;
    double amt;
    if (knee > 0.0 && std::fabs(over) < knee / 2.0) amt = slope * (over + knee / 2.0) * (over + knee / 2.0) / (2.0 * knee);
    else amt = over > 0.0 ? slope * over : 0.0;
    return std::clamp(amt, 0.0, range);
}

void BandCouncilEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    bool anySolo = false, anyListen = false;
    for (int b = 0; b < kBandsN; ++b) {
        anySolo |= B(b, kSolo) > 0.5;
        anyListen |= B(b, kListen) > 0.5;
    }
    const double mThr = P(kMThr), mRange = P(kMRange), mKnee = std::lround(P(kMKnee)) == kSoftKnee ? 10.0 : 0.0;
    const bool mFast = std::lround(P(kMBehavior)) == kFast, mAuto = std::lround(P(kMRelMode)) == kAutoRel;
    const double mGain = dbToLin(P(kMGain)), outG = dbToLin(P(kOutput));
    const double hotC = coefFor(1000.0, fs_);
    double bandGainLin[kBandsN];
    for (int b = 0; b < kBandsN; ++b) bandGainLin[b] = dbToLin(B(b, kGain));
    if (clipReset_) { clip_[0] = clip_[1] = false; clipReset_ = false; }
    for (int i = 0; i < frames; ++i) {
        double x[2], k[2];
        x[0] = in[0][i];
        x[1] = nch > 1 ? in[1][i] : x[0];
        const bool hasSide = side && sideCh > 0;
        k[0] = hasSide ? side[0][i] : 0.0;
        k[1] = hasSide ? (sideCh > 1 ? side[1][i] : k[0]) : 0.0;
        // ---- split the input (and the key) into 4 bands
        double band[4][2], key[4][2];
        for (int c = 0; c < 2; ++c) {
            const std::size_t s = static_cast<std::size_t>(c);
            const double lo = apH_[s].tick(lpM_[s].tick(x[c])), hi = apL_[s].tick(hpM_[s].tick(x[c]));
            band[0][c] = lpL_[s].tick(lo);
            band[1][c] = hpL_[s].tick(lo);
            band[2][c] = lpH_[s].tick(hi);
            band[3][c] = hpH_[s].tick(hi);
            if (hasSide) {
                const double sl = sLpM_[s].tick(k[c]), sh = sHpM_[s].tick(k[c]);
                key[0][c] = sLpL_[s].tick(sl);
                key[1][c] = sHpL_[s].tick(sl);
                key[2][c] = sLpH_[s].tick(sh);
                key[3][c] = sHpH_[s].tick(sh);
            } else {
                for (auto& kk : key) kk[c] = 0.0;
            }
        }
        double l = 0.0, r = 0.0, soloL = 0.0, soloR = 0.0, lisL = 0.0, lisR = 0.0;
        // ---- crossover bands 2..5
        for (int j = 0; j < 4; ++j) {
            const int b = j + 1;
            const std::size_t bs = static_cast<std::size_t>(b);
            const bool ext = std::lround(B(b, kSc)) == kScExt;
            const bool bandOnly = std::lround(B(b, kDetector)) == kBandOnly;
            double dl, dr;
            if (ext) { dl = bandOnly ? key[j][0] : k[0]; dr = bandOnly ? key[j][1] : k[1]; }
            else { dl = bandOnly ? band[j][0] : x[0]; dr = bandOnly ? band[j][1] : x[1]; }
            const double a = std::max(std::fabs(dl), std::fabs(dr));
            env_[bs] = std::max(a, env_[bs] * fall_);
            lvl_[bs] = std::max(lvl_[bs], a);
            const double want = B(b, kBandBypass) > 0.5 ? 0.0 : gainComputer(linToDb(env_[bs]), B(b, kThr), B(b, kRange), 6.0);
            gr_[bs] += (want - gr_[bs]) * (want > gr_[bs] ? att_[bs] : rel_[bs]);
            const double g = B(b, kBandBypass) > 0.5 ? 1.0 : dbToLin(-gr_[bs]) * bandGainLin[b];
            const double ol = band[j][0] * g, orr = band[j][1] * g;
            l += ol;
            r += orr;
            if (B(b, kSolo) > 0.5) { soloL += ol; soloR += orr; }
            if (B(b, kListen) > 0.5) { lisL += dl; lisR += dr; }
        }
        // ---- FREE bands (bells on the summed signal)
        for (int w = 0; w < 2; ++w) {
            const int b = kFreeIdx[w];
            const std::size_t bs = static_cast<std::size_t>(b), ws = static_cast<std::size_t>(w);
            const bool ext = std::lround(B(b, kSc)) == kScExt;
            const bool bandOnly = std::lround(B(b, kDetector)) == kBandOnly;
            const double sl = ext ? k[0] : x[0], sr = ext ? k[1] : x[1];
            const double dl = bandOnly ? freeDet_[ws][0].tick(sl) : sl, dr = bandOnly ? freeDet_[ws][1].tick(sr) : sr;
            const double a = std::max(std::fabs(dl), std::fabs(dr));
            env_[bs] = std::max(a, env_[bs] * fall_);
            lvl_[bs] = std::max(lvl_[bs], a);
            const bool byp = B(b, kBandBypass) > 0.5;
            const double want = byp ? 0.0 : gainComputer(linToDb(env_[bs]), B(b, kThr), B(b, kRange), 6.0);
            gr_[bs] += (want - gr_[bs]) * (want > gr_[bs] ? att_[bs] : rel_[bs]);
            const double gdb = byp ? 0.0 : B(b, kGain) - gr_[bs];
            if ((freeCount_ & 15) == 0 || freeShown_[ws] > 1e8)
                if (std::fabs(gdb - freeShown_[ws]) > 0.02) designFree(w, gdb);
            const double pl = l, pr = r;
            l = freeEq_[ws][0].tick(l, 1);
            r = freeEq_[ws][1].tick(r, 1);
            if (B(b, kSolo) > 0.5) {
                // solo: the bell's own range, band-passed out of the processed signal
                soloL += freeListen_[ws][0].tick(l);
                soloR += freeListen_[ws][1].tick(r);
            }
            (void)pl;
            (void)pr;
            if (B(b, kListen) > 0.5) { lisL += dl; lisR += dr; }
        }
        ++freeCount_;
        if (anyListen) { l = lisL; r = lisR; }
        else if (anySolo) { l = soloL; r = soloR; }
        // ---- MASTER
        const double pk = std::max(std::fabs(l), std::fabs(r));
        mMs_ += (0.5 * (l * l + r * r) - mMs_) * msC_;
        mEnv_ = mFast ? std::max(pk, mEnv_ * fall_) : std::sqrt(mMs_); // SMOOTH = true RMS (a sine reads 3 dB under its peak)
        const double mWant = gainComputer(linToDb(mEnv_), mThr, mRange, mKnee);
        double rel = mRel_;
        if (mAuto) {
            // program-dependent: the longer it has been working, the slower it lets go (0.3x .. 1.5x RELEASE)
            mHot_ += ((mWant > 0.5 ? 1.0 : 0.0) - mHot_) * hotC;
            rel = coefFor(P(kMRelease) * (0.3 + 1.2 * mHot_), fs_);
        }
        mGr_ += (mWant - mGr_) * (mWant > mGr_ ? mAtt_ : rel);
        const double mg = dbToLin(-mGr_) * mGain * outG;
        l *= mg;
        r *= mg;
        if (bypass) { l = x[0]; r = x[1]; }
        out[0][i] = static_cast<float>(nch > 1 ? l : 0.5 * (l + r));
        if (nch > 1) out[1][i] = static_cast<float>(r);
        outPk_[0] = std::max(outPk_[0], std::fabs(l));
        outPk_[1] = std::max(outPk_[1], std::fabs(r));
        if (std::fabs(l) > 1.0) clip_[0] = true;
        if (std::fabs(r) > 1.0) clip_[1] = true;
        an_.push(static_cast<float>(0.5 * (x[0] + x[1])));
    }
}

void BandCouncilEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    for (int b = 0; b < kBandsN; ++b) {
        t.set(kTGr0 + b, static_cast<float>(gr_[static_cast<std::size_t>(b)]));
        t.set(kTLvl0 + b, static_cast<float>(linToDb(lvl_[static_cast<std::size_t>(b)])));
        lvl_[static_cast<std::size_t>(b)] *= 0.7;
    }
    t.set(kTMGr, static_cast<float>(mGr_));
    t.set(kTOutL, static_cast<float>(linToDb(outPk_[0])));
    t.set(kTOutR, static_cast<float>(linToDb(outPk_[1])));
    outPk_[0] *= 0.7;
    outPk_[1] *= 0.7;
    t.set(kTClipL, clip_[0] ? 1.0f : 0.0f);
    t.set(kTClipR, clip_[1] ? 1.0f : 0.0f);
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
}

} // namespace hem::bandc
