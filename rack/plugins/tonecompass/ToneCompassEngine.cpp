// HEM ToneCompass - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ToneCompassEngine.h"

#include <numbers>

namespace hem::tonecompass {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
inline double pdb(double p) { return 10.0 * std::log10(std::max(p, 1e-14)); }
} // namespace

void ToneCompassEngine::Chan::reset() {
    for (auto& f : hp) f.reset();
    for (auto& f : lp) f.reset();
    for (auto& f : node) f.reset();
    for (auto& f : bell) f.reset();
    solo.reset();
}
void ToneCompassEngine::Det::reset() {
    for (auto& f : bp) f.reset();
    fast.fill(1e-12);
    slow.fill(1e-12);
}

void ToneCompassEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (int b = 0; b < kBands; ++b) {
        const Coefs c = matched(proto::bandPass(kDetQ), 2.0 * kPi * bandFreq(b) / fs); // analog-matched: keeps its bandwidth near Nyquist
        for (auto* d : {&det_[0], &det_[1], &side_}) d->bp[static_cast<std::size_t>(b)].c = c;
        // interaction: dB of bell k (Q kBellQ, +6 dB) at band b's centre, per dB
        for (int k = 0; k < kBands; ++k) {
            const Proto pr = proto::peak(6.0, kBellQ);
            M_[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)] = 10.0 * std::log10(pr.mag2(bandFreq(b) / bandFreq(k))) / 6.0;
        }
    }
    sC_ = 32.0 * coefFor(3000.0, fs);
    gC_ = 1.0 - std::exp(-32.0 / (0.02 * fs));     // bell gains glide with a 20 ms time constant
    mkC_ = coefFor(1000.0, fs);
    limRel_ = coefFor(50.0, fs);
    mFall_ = std::exp(-1.0 / (0.3 * fs));
    inG_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    mixS_.setTime(20.0, fs);
    an_.prepare(fs);
    dirty_ = true;
    designStatic();
    inG_.snap(inG_.target);
    outG_.snap(outG_.target);
    mixS_.snap(mixS_.target);
    reset();
}

void ToneCompassEngine::reset() {
    for (auto& c : ch_) c.reset();
    for (auto& d : det_) d.reset();
    side_.reset();
    for (auto& a : corr_) a.fill(0.0);
    for (auto& a : bellG_) a.fill(0.0);
    for (auto& a : want_) a.fill(0.0);
    for (auto& a : bellOn_) a.fill(false);
    learnSum_.fill(0.0);
    learnN_ = 0;
    pin_ = pout_ = 1e-12;
    mk_ = lim_ = 1.0;
    for (double& v : pk_) v = 0.0;
    tick_ = 0;
}

void ToneCompassEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    const double old = p_[static_cast<std::size_t>(i)];
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kLearn) {
        if (old > 0.5 && v < 0.5) learnFinish_ = true;
        if (old < 0.5 && v > 0.5) {
            learnSum_.fill(0.0);
            learnN_ = 0;
        }
    } else if (i == kInGain) inG_.target = dbToLin(v);
    else if (i == kOutGain) outG_.target = dbToLin(v);
    else if (i == kMix) mixS_.target = v / 100.0;
    else if (i == kHpFreq || i == kHpSlope || i == kLpFreq || i == kLpSlope || i == kSel || (i >= kNodeBase && i < kSolo) || i == kAttack || i == kRelease)
        dirty_ = true;
}

void ToneCompassEngine::push(int i, double v) {
    if (qn_ < static_cast<int>(q_.size())) q_[static_cast<std::size_t>(qn_++)] = {i, v};
    p_[static_cast<std::size_t>(i)] = v;
}

bool ToneCompassEngine::outputParam(int& index, double& plain) {
    if (qr_ >= qn_) {
        qn_ = qr_ = 0;
        return false;
    }
    index = q_[static_cast<std::size_t>(qr_)].first;
    plain = q_[static_cast<std::size_t>(qr_)].second;
    ++qr_;
    return true;
}

void ToneCompassEngine::action(int id) {
    const int sel = std::clamp(I(kSel), 0, kNodes - 1);
    if (id == 1) { // RESET CURVE: forget the learned target in the selected slot
        if (P(kLockTarget) < 0.5) push(slotFlag(std::clamp(I(kTarget), 0, kSlots - 1)), 0.0);
    } else if (id == 2) { // DELETE the selected node: flat and off
        push(np(sel, kNGain), 0.0);
        push(np(sel, kNOn), 0.0);
        dirty_ = true;
    } else if (id == 3) {
        for (double& v : pk_) v = 0.0;
    }
}

std::array<double, kBands> ToneCompassEngine::target() const {
    const int s = std::clamp(I(kTarget), 0, kSlots - 1);
    if (P(slotFlag(s)) > 0.5) {
        std::array<double, kBands> t{};
        for (int b = 0; b < kBands; ++b) t[static_cast<std::size_t>(b)] = P(slotBand(s, b));
        return t;
    }
    return builtInTarget(I(kInstrument), I(kCategory));
}

void ToneCompassEngine::designStatic() {
    dirty_ = false;
    const double w = 2.0 * kPi / fs_;
    const double nyq = 0.45 * fs_;
    const int hs = I(kHpSlope), ls = I(kLpSlope);
    const bool hpOn = P(kHpFreq) > 20.0 + 1e-6, lpOn = P(kLpFreq) < 20000.0 - 1e-6;
    // Butterworth sections: 6 = 1st order, 12 = Q .707, 24 = 2 x LR-style Butterworth (Q .541 / 1.307), 48 = 4 sections
    static const double q24[2] = {0.5412, 1.3066}, q48[4] = {0.5098, 0.6013, 0.8999, 2.5629};
    auto build = [&](std::array<Biquad, 4>& f, bool high, double fc, int slope) {
        const double w0 = w * std::min(fc, nyq);
        int n = 0;
        if (slope == k6) f[static_cast<std::size_t>(n++)].c = onePole(high, w0);
        else if (slope == k12) f[static_cast<std::size_t>(n++)].c = bilinear(high ? proto::highPass(0.70710678) : proto::lowPass(0.70710678), w0);
        else if (slope == k24)
            for (double q : q24) f[static_cast<std::size_t>(n++)].c = bilinear(high ? proto::highPass(q) : proto::lowPass(q), w0);
        else
            for (double q : q48) f[static_cast<std::size_t>(n++)].c = bilinear(high ? proto::highPass(q) : proto::lowPass(q), w0);
        return n;
    };
    for (auto& c : ch_) {
        hpN_ = hpOn ? build(c.hp, true, P(kHpFreq), hs) : 0;
        lpN_ = lpOn ? build(c.lp, false, P(kLpFreq), ls) : 0;
    }
    for (int n = 0; n < kNodes; ++n) {
        const double g = P(np(n, kNGain)), f = P(np(n, kNFreq)), q = P(np(n, kNQ));
        const bool on = P(np(n, kNOn)) > 0.5 && std::fabs(g) > 1e-6;
        nodeOn_[static_cast<std::size_t>(n)] = on;
        if (!on) continue;
        Proto pr{};
        switch (I(np(n, kNType))) {
        case kLowShelf: pr = proto::lowShelf(g, q); break;
        case kHighShelf: pr = proto::highShelf(g, q); break;
        case kPeaking: pr = proto::peak(g, q * (1.0 + std::fabs(g) / 6.0)); break;
        default: pr = proto::peak(g, q); break;
        }
        const Coefs c = matched(pr, w * std::min(f, nyq));
        for (auto& ch : ch_) ch.node[static_cast<std::size_t>(n)].c = c;
    }
    const int sel = std::clamp(I(kSel), 0, kNodes - 1);
    const Coefs sc = bilinear(proto::bandPass(std::max(0.3, P(np(sel, kNQ)))), w * std::min(P(np(sel, kNFreq)), nyq));
    for (auto& ch : ch_) ch.solo.c = sc;
    aC_ = coefFor(P(kAttack), fs_);
    rC_ = coefFor(P(kRelease), fs_);
}

void ToneCompassEngine::control(bool sideOn) {
    const int sets = I(kStereo) == kLinked ? 1 : 2;
    const double k = P(kDynStatic) / 100.0, amt = P(kAmount) / 100.0;
    const auto tg = target();
    // learning: long-term power per band (both curves)
    if (P(kLearn) > 0.5) {
        for (int b = 0; b < kBands; ++b) {
            double p = 0.0;
            for (int s = 0; s < sets; ++s) p += det_[static_cast<std::size_t>(s)].fast[static_cast<std::size_t>(b)];
            learnSum_[static_cast<std::size_t>(b)] += p / sets;
        }
        ++learnN_;
    }
    if (learnFinish_) {
        learnFinish_ = false;
        if (learnN_ > 0 && P(kLockTarget) < 0.5) {
            const int slot = std::clamp(I(kTarget), 0, kSlots - 1);
            double mx = -300.0;
            std::array<double, kBands> d{};
            for (int b = 0; b < kBands; ++b) mx = std::max(mx, d[static_cast<std::size_t>(b)] = pdb(learnSum_[static_cast<std::size_t>(b)] / learnN_));
            for (int b = 0; b < kBands; ++b) push(slotBand(slot, b), std::clamp(d[static_cast<std::size_t>(b)] - mx, -60.0, 0.0));
            push(slotFlag(slot), 1.0);
        }
        learnN_ = 0;
        learnSum_.fill(0.0);
    }
    // zone limits and tilt
    double lo[kBands], hi[kBands], tilt[kBands];
    const int tm = I(kTiltMode);
    const double piv = P(kPivot), ta = P(kTilt);
    for (int b = 0; b < kBands; ++b) {
        const double f = bandFreq(b);
        const int z = zoneOf(f);
        lo[b] = std::max(P(kCut), P(zp(z, 0)));
        hi[b] = std::min(P(kBoost), P(zp(z, 1)));
        const double oct = std::log2(f / piv);
        const double span = oct > 0.0 ? std::log2(20000.0 / piv) : std::log2(piv / 20.0);
        double t = ta * oct / std::max(0.5, span);
        if (tm == kTiltFlat || (tm == kTiltTop && oct < 0.0) || (tm == kTiltBottom && oct > 0.0)) t = 0.0;
        tilt[b] = t;
    }
    const bool hearCut = P(kHearCut) > 0.5, hearBoost = P(kHearBoost) > 0.5;
    for (int s = 0; s < 2; ++s) {
        auto& corr = corr_[static_cast<std::size_t>(s)];
        if (s < sets && P(kLock) < 0.5) {
            const auto& d = det_[static_cast<std::size_t>(s)];
            double lev[kBands], mx = -300.0;
            for (int b = 0; b < kBands; ++b) {
                const auto bi = static_cast<std::size_t>(b);
                lev[b] = (1.0 - k) * pdb(d.fast[bi]) + k * pdb(d.slow[bi]);
                mx = std::max(mx, lev[b]);
            }
            if (s == 0)
                for (int b = 0; b < kBands; ++b) lev0_[static_cast<std::size_t>(b)] = lev[b];
            bool act[kBands];
            double mIn = 0.0, mT = 0.0;
            int na = 0;
            for (int b = 0; b < kBands; ++b) {
                act[b] = lev[b] > mx - 45.0 && lev[b] > -90.0;
                if (act[b]) {
                    mIn += lev[b];
                    mT += tg[static_cast<std::size_t>(b)];
                    ++na;
                }
            }
            double raw[kBands];
            for (int b = 0; b < kBands; ++b) raw[b] = 0.0;
            if (na > 0) {
                mIn /= na;
                mT /= na;
                for (int b = 0; b < kBands; ++b)
                    if (act[b]) raw[b] = amt * ((tg[static_cast<std::size_t>(b)] - mT) - (lev[b] - mIn));
            }
            // DETAIL: gaussian smoothing across bands
            const double sig = (1.0 - P(kDetail) / 100.0) * 3.0;
            double sm[kBands];
            for (int b = 0; b < kBands; ++b) {
                if (sig < 0.05) {
                    sm[b] = raw[b];
                    continue;
                }
                double sw = 0.0, sv = 0.0;
                for (int j = 0; j < kBands; ++j) {
                    if (!act[j]) continue;
                    const double wgt = std::exp(-0.5 * (b - j) * (b - j) / (sig * sig));
                    sw += wgt;
                    sv += wgt * raw[j];
                }
                sm[b] = act[b] && sw > 0.0 ? sv / sw : 0.0;
            }
            // MIX AWARE: duck where the side-chain is above LEVEL and this track competes there
            if (sideOn && P(kScOn) > 0.5)
                for (int b = 0; b < kBands; ++b) {
                    const double sc = pdb(side_.fast[static_cast<std::size_t>(b)]);
                    if (act[b] && sc > P(kScLevel) && lev[b] > sc - 12.0) sm[b] -= 0.5 * (sc - P(kScLevel));
                }
            for (int b = 0; b < kBands; ++b) corr[static_cast<std::size_t>(b)] = std::clamp(sm[b], lo[b], hi[b]);
        } else if (s >= sets) {
            corr = corr_[0];
        }
        // wanted curve -> bell gains (overlap solved by a few relaxed Jacobi passes)
        double want[kBands];
        for (int b = 0; b < kBands; ++b) {
            const double c = corr[static_cast<std::size_t>(b)];
            want[b] = hearCut ? std::min(c, 0.0) : hearBoost ? std::max(c, 0.0) : c + tilt[b] + P(kOffset);
        }
        auto& g = want_[static_cast<std::size_t>(s)];
        for (int b = 0; b < kBands; ++b) g[static_cast<std::size_t>(b)] = want[b];
        for (int it = 0; it < 6; ++it) {
            std::array<double, kBands> ng = g;
            for (int b = 0; b < kBands; ++b) {
                double m = 0.0;
                for (int j = 0; j < kBands; ++j) m += M_[static_cast<std::size_t>(b)][static_cast<std::size_t>(j)] * g[static_cast<std::size_t>(j)];
                ng[static_cast<std::size_t>(b)] = std::clamp(g[static_cast<std::size_t>(b)] + 0.8 * (want[b] - m), -36.0, 36.0);
            }
            g = ng;
        }
        // glide and redesign
        auto& bg = bellG_[static_cast<std::size_t>(s)];
        for (int b = 0; b < kBands; ++b) {
            const auto bi = static_cast<std::size_t>(b);
            const double prev = bg[bi];
            bg[bi] += (g[bi] - bg[bi]) * gC_;
            if (std::fabs(bg[bi]) < 1e-4 && std::fabs(g[bi]) < 1e-4) bg[bi] = 0.0;
            const bool on = bg[bi] != 0.0;
            if (on && (std::fabs(bg[bi] - prev) > 1e-5 || !bellOn_[static_cast<std::size_t>(s)][bi])) {
                const Coefs c = matched(proto::peak(bg[bi], kBellQ), 2.0 * kPi * bandFreq(b) / fs_);
                if (sets == 1) {
                    ch_[0].bell[bi].c = c;
                    ch_[1].bell[bi].c = c;
                } else ch_[static_cast<std::size_t>(s)].bell[bi].c = c;
            }
            bellOn_[static_cast<std::size_t>(s)][bi] = on;
        }
        if (sets == 1) break;
    }
    if (sets == 1) {
        bellG_[1] = bellG_[0];
        bellOn_[1] = bellOn_[0];
        corr_[1] = corr_[0];
    }
}

void ToneCompassEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) designStatic();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const int st = I(kStereo);
    const int sets = st == kLinked ? 1 : 2;
    sidePresent_ = side != nullptr && sideCh > 0;
    const bool solo = P(kSolo) > 0.5, hear = P(kHearCut) > 0.5 || P(kHearBoost) > 0.5, scListen = P(kScListen) > 0.5;
    const bool makeup = P(kAutoMakeup) > 0.5, limiter = P(kLimiter) > 0.5, pol = P(kPolarity) > 0.5;
    const double bal = P(kBalance) / 100.0, gl = std::min(1.0, 1.0 - bal), gr = std::min(1.0, 1.0 + bal);
    const double ceil = dbToLin(-0.3);
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        if (bypass) {
            out[0][i] = static_cast<float>(x0);
            if (nch > 1) out[1][i] = static_cast<float>(x1);
            continue;
        }
        const double gi = inG_.next();
        const double l = x0 * gi, r = x1 * gi;
        an_.push(static_cast<float>(0.5 * (l + r)));
        pk_[0] = std::max(std::fabs(l), pk_[0] * mFall_);
        pk_[1] = std::max(std::fabs(r), pk_[1] * mFall_);
        double a = l, b = r;
        if (st == kMidSide) {
            a = 0.5 * (l + r);
            b = 0.5 * (l - r);
        }
        // detectors
        const double dIn[2] = {sets == 1 ? 0.5 * (a + b) : a, b};
        for (int s = 0; s < sets; ++s) {
            auto& d = det_[static_cast<std::size_t>(s)];
            for (int k = 0; k < kBands; ++k) {
                const auto ki = static_cast<std::size_t>(k);
                const double y = d.bp[ki].tick(dIn[s]);
                const double p = 2.0 * y * y; // a sine of amplitude A reads A^2 (0 dBFS sine = 0 dB)
                d.fast[ki] += (p - d.fast[ki]) * (p > d.fast[ki] ? aC_ : rC_);
                if ((tick_ & 31) == 0) d.slow[ki] += (d.fast[ki] - d.slow[ki]) * sC_;
            }
        }
        double sv = 0.0;
        if (sidePresent_) {
            sv = 0.5 * (side[0][i] + side[sideCh > 1 ? 1 : 0][i]);
            for (int k = 0; k < kBands; ++k) {
                const auto ki = static_cast<std::size_t>(k);
                const double y = side_.bp[ki].tick(sv);
                const double p = 2.0 * y * y;
                side_.fast[ki] += (p - side_.fast[ki]) * (p > side_.fast[ki] ? aC_ : rC_);
            }
        }
        if ((tick_++ & 31) == 0) control(sidePresent_);
        // filters
        double v[2] = {a, b};
        for (int c = 0; c < 2; ++c) {
            auto& C = ch_[static_cast<std::size_t>(c)];
            double y = v[c];
            if (solo) {
                v[c] = C.solo.tick(y);
                continue;
            }
            if (!hear) {
                for (int k = 0; k < hpN_; ++k) y = C.hp[static_cast<std::size_t>(k)].tick(y);
                for (int k = 0; k < lpN_; ++k) y = C.lp[static_cast<std::size_t>(k)].tick(y);
                for (int n = 0; n < kNodes; ++n)
                    if (nodeOn_[static_cast<std::size_t>(n)]) y = C.node[static_cast<std::size_t>(n)].tick(y);
            }
            const double pre = y;
            const auto& on = bellOn_[static_cast<std::size_t>(c)];
            for (int k = 0; k < kBands; ++k)
                if (on[static_cast<std::size_t>(k)]) y = C.bell[static_cast<std::size_t>(k)].tick(y);
            v[c] = hear ? y - pre : y;
        }
        double wl = v[0], wr = v[1];
        if (st == kMidSide) {
            wl = v[0] + v[1];
            wr = v[0] - v[1];
        }
        if (pol) {
            wl = -wl;
            wr = -wr;
        }
        double ol, orr;
        if (scListen) {
            ol = orr = sidePresent_ ? sv : 0.0;
        } else if (solo || hear) {
            ol = wl;
            orr = wr;
        } else {
            if (makeup) {
                pin_ += (l * l + r * r - pin_) * mkC_;
                pout_ += (wl * wl + wr * wr - pout_) * mkC_;
                const double tgt = std::clamp(std::sqrt(std::max(pin_, 1e-12) / std::max(pout_, 1e-12)), 0.25, 4.0);
                mk_ += (tgt - mk_) * mkC_;
                wl *= mk_;
                wr *= mk_;
            }
            const double m = mixS_.next();
            ol = l + (wl - l) * m;
            orr = r + (wr - r) * m;
        }
        const double go = outG_.next();
        ol *= go * gl;
        orr *= go * gr;
        if (limiter) {
            const double pk = std::max(std::fabs(ol), std::fabs(orr));
            lim_ += (1.0 - lim_) * limRel_;
            if (pk * lim_ > ceil) lim_ = ceil / pk;
            ol *= lim_;
            orr *= lim_;
        }
        pk_[2] = std::max(std::fabs(ol), pk_[2] * mFall_);
        pk_[3] = std::max(std::fabs(orr), pk_[3] * mFall_);
        out[0][i] = static_cast<float>(ol);
        if (nch > 1) out[1][i] = static_cast<float>(orr);
    }
}

void ToneCompassEngine::publish(hem::rack::Telemetry& t) {
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
    const auto tg = target();
    double mIn = 0.0, mT = 0.0;
    for (int b = 0; b < kBands; ++b) {
        mIn += lev0_[static_cast<std::size_t>(b)];
        mT += tg[static_cast<std::size_t>(b)];
    }
    mIn /= kBands;
    mT /= kBands;
    for (int b = 0; b < kBands; ++b) {
        const auto bi = static_cast<std::size_t>(b);
        t.set(kTInBand + b, static_cast<float>(lev0_[bi]));
        t.set(kTTarget + b, static_cast<float>(tg[bi] - mT + mIn));
        t.set(kTGainA + b, static_cast<float>(bellG_[0][bi]));
        t.set(kTGainB + b, static_cast<float>(bellG_[1][bi]));
    }
    auto db = [](double v) { return static_cast<float>(20.0 * std::log10(std::max(v, 1e-9))); };
    t.set(kTInL, db(pk_[0]));
    t.set(kTInR, db(pk_[1]));
    t.set(kTOutL, db(pk_[2]));
    t.set(kTOutR, db(pk_[3]));
    t.set(kTLearnSec, static_cast<float>(learnN_ * 32.0 / fs_));
    t.set(kTSide, sidePresent_ ? 1.0f : 0.0f);
    t.set(kTMakeup, db(mk_));
    t.set(kTLimGr, -db(lim_));
}

} // namespace hem::tonecompass
