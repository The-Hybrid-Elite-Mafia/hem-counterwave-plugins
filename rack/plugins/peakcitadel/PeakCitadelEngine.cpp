// HEM PeakCitadel - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "PeakCitadelEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::peakcitadel {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
// soft knee from k (linear, under c) up to c: identity below k, never above c
inline double softTo(double x, double c, double k) {
    const double a = std::fabs(x);
    if (a <= k) return x;
    const double y = k + (c - k) * std::tanh((a - k) / (c - k));
    return x < 0.0 ? -y : y;
}
} // namespace

// ============================================================ LaGain
void LaGain::prepare(int maxLen) {
    pre_.assign(static_cast<std::size_t>(maxLen + 2), 1.0);
    avg_.assign(static_cast<std::size_t>(maxLen + 2), 1.0);
    dqV_.assign(static_cast<std::size_t>(maxLen + 4), 1.0);
    dqI_.assign(static_cast<std::size_t>(maxLen + 4), 0);
}
void LaGain::configure(int attack, int delay) {
    a_ = std::clamp(attack, 1, static_cast<int>(avg_.size()) - 2);
    preLen_ = std::clamp(delay - a_, 0, static_cast<int>(pre_.size()) - 2);
    cap_ = std::min(a_ + 2, static_cast<int>(dqV_.size()));
    reset();
}
void LaGain::reset() {
    std::fill(pre_.begin(), pre_.end(), 1.0);
    std::fill(avg_.begin(), avg_.end(), 1.0);
    prePos_ = avgPos_ = head_ = size_ = 0;
    n_ = 0;
    sum_ = static_cast<double>(a_);
    g_ = 1.0;
    held_ = 0;
}
double LaGain::tick(double req, double relC) {
    double r = req;
    if (preLen_ > 0) {
        r = pre_[static_cast<std::size_t>(prePos_)];
        pre_[static_cast<std::size_t>(prePos_)] = req;
        if (++prePos_ >= preLen_) prePos_ = 0;
    }
    // sliding minimum over the last a_ + 1 requirements (monotonic deque in a ring)
    ++n_;
    while (size_ > 0) {
        const int back = (head_ + size_ - 1) % cap_;
        if (dqV_[static_cast<std::size_t>(back)] >= r) --size_;
        else break;
    }
    const int slot = (head_ + size_) % cap_;
    dqV_[static_cast<std::size_t>(slot)] = r;
    dqI_[static_cast<std::size_t>(slot)] = n_;
    ++size_;
    while (dqI_[static_cast<std::size_t>(head_)] <= n_ - (a_ + 1)) {
        head_ = (head_ + 1) % cap_;
        --size_;
    }
    const double m = dqV_[static_cast<std::size_t>(head_)];
    // moving average over a_ (exact sum refreshed once per lap)
    sum_ += m - avg_[static_cast<std::size_t>(avgPos_)];
    avg_[static_cast<std::size_t>(avgPos_)] = m;
    if (++avgPos_ >= a_) {
        avgPos_ = 0;
        double s = 0.0;
        for (int i = 0; i < a_; ++i) s += avg_[static_cast<std::size_t>(i)];
        sum_ = s;
    }
    const double a = sum_ / a_;
    if (a < g_) g_ = a;
    else g_ += (a - g_) * relC;
    held_ = g_ < 0.9999 ? held_ + 1 : 0;
    return g_;
}

// ============================================================ engine
void PeakCitadelEngine::prepare(double fs, int, int) {
    fs_ = fs;
    D_ = static_cast<int>(std::lround(0.005 * fs));
    Af_ = static_cast<int>(std::lround(0.001 * fs));
    lat_ = D_ + Af_ + 4;
    for (auto& l : bandLa_) l.prepare(D_ + 2);
    mainLa_.prepare(D_ + 2);
    fin_.prepare(Af_ + 2);
    fin_.configure(Af_, Af_);
    for (auto& b : bandDl_) for (auto& d : b) d.prepare(D_ + 2);
    for (auto& d : mainDl_) d.prepare(D_ + 2);
    for (auto& d : finDl_) d.prepare(Af_ + 8);
    for (auto& d : dry_) d.prepare(lat_ + 2);
    drive_.setTime(20.0, fs);
    for (auto& s : bgS_) s.setTime(20.0, fs);
    eC_ = coefFor(20.0, fs);
    mFall_ = std::exp(-1.0 / (0.3 * fs));
    an_.prepare(fs);
    // 4x true-peak interpolators (Kaiser-windowed sinc, 8 taps): points 1/4, 2/4, 3/4 between x[n-4] and x[n-3]
    for (int p = 0; p < 3; ++p) {
        const double frac = 0.25 * (p + 1);
        double s = 0.0;
        for (int k = 0; k < 8; ++k) {
            const double t = (4.0 - frac) - k; // distance from tap k (x[n-k]) to the point at n - 4 + frac
            const double sinc = std::fabs(t) < 1e-12 ? 1.0 : std::sin(kPi * t) / (kPi * t);
            const double w = 0.5 + 0.5 * std::cos(kPi * t / 4.5);
            tpH_[static_cast<std::size_t>(p)][static_cast<std::size_t>(k)] = sinc * w;
            s += sinc * w;
        }
        for (auto& h : tpH_[static_cast<std::size_t>(p)]) h /= s;
    }
    dirty_ = true;
    configure();
    drive_.snap(drive_.target);
    for (auto& s : bgS_) s.snap(s.target);
    reset();
}

void PeakCitadelEngine::reset() {
    for (auto& c : lp_) for (auto& f : c) f.reset();
    for (auto& c : hp_) for (auto& f : c) f.reset();
    for (auto& c : ap_) for (auto& f : c) f.reset();
    for (auto& l : bandLa_) l.reset();
    mainLa_.reset();
    fin_.reset();
    for (auto& b : bandDl_) for (auto& d : b) d.reset();
    for (auto* a : {&mainDl_, &finDl_, &dry_}) for (auto& d : *a) d.reset();
    for (auto& h : tpHist_) h.fill(0.0);
    tpPos_ = 0;
    for (auto& e : err_) e.fill(0.0);
    prevU_[0] = prevU_[1] = 0.0;
    bandG_.fill(1.0);
    bandE_.fill(0.0);
    bandHold_.fill(0.0);
    bandIn_.fill(0.0);
    bandOut_.fill(0.0);
    inPk_ = outPk_ = inHold_ = outHold_ = 0.0;
}

void PeakCitadelEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kThreshold) drive_.target = dbToLin(-v);
    else if (i >= kBandBase && i < kXover1 && (i - kBandBase) % 4 == kBGain) bgS_[static_cast<std::size_t>((i - kBandBase) / 4)].target = dbToLin(v);
    else if (i != kBypass && i != kLink) dirty_ = true;
}

void PeakCitadelEngine::action(int id) {
    if (id == 1) {
        inHold_ = outHold_ = 0.0;
        bandHold_.fill(0.0);
    }
}

void PeakCitadelEngine::configure() {
    dirty_ = false;
    drive_.target = dbToLin(-P(kThreshold));
    for (int b = 0; b < kBands; ++b) bgS_[static_cast<std::size_t>(b)].target = dbToLin(P(bp(b, kBGain)));
    // crossovers, kept in order with at least a third of an octave between them
    xf_[0] = P(kXover1);
    xf_[1] = std::max(P(kXover2), xf_[0] * 1.26);
    xf_[2] = std::max(P(kXover3), xf_[1] * 1.26);
    xf_[3] = std::min(std::max(P(kXover4), xf_[2] * 1.26), 0.45 * fs_);
    const double w = 2.0 * kPi / fs_;
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < 4; ++k) {
            const Coefs l = bilinear(proto::lowPass(0.70710678), w * xf_[static_cast<std::size_t>(k)]);
            const Coefs h = bilinear(proto::highPass(0.70710678), w * xf_[static_cast<std::size_t>(k)]);
            auto& L = lp_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)];
            auto& H = hp_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)];
            L.a.c = L.b.c = l;
            H.a.c = H.b.c = h;
        }
    // all-pass = LR4 low + high: (s^2 - sqrt2 s + 1) / (s^2 + sqrt2 s + 1)
    const Proto apP{1.0, -std::numbers::sqrt2, 1.0, 1.0, std::numbers::sqrt2, 1.0};
    const int apAt[6] = {1, 2, 3, 2, 3, 3};
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < 6; ++k) ap_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)].c = bilinear(apP, w * xf_[static_cast<std::size_t>(apAt[k])]);
    const int prof = I(kProfile);
    const int A = std::clamp(static_cast<int>(std::lround((prof == kTransparent ? 0.005 : prof == kPunch ? 0.0015 : 0.0005) * fs_)), 1, D_);
    for (auto& l : bandLa_) l.configure(A, D_);
    mainLa_.configure(A, D_);
}

double PeakCitadelEngine::relCoef(const LaGain& g, double ms) const {
    const int beh = I(kRelBehavior);
    double t = ms;
    if (beh == kAuto) t = g.heldSamples() < static_cast<int>(0.05 * fs_) ? ms / 5.0 : ms;
    else if (beh == kAuto2) {
        const double gr = -20.0 * std::log10(std::max(1e-9, g.gain()));
        t = ms * (0.3 + 1.7 * std::min(1.0, gr / 12.0));
    }
    return coefFor(std::max(0.05, t), fs_);
}

void PeakCitadelEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const int mode = I(kMode), dom = I(kDomain), prof = I(kProfile);
    const bool bypass = P(kBypass) > 0.5;
    const double ceil = dbToLin(P(kCeiling)), iso = P(kIsolation) / 100.0, mRel = P(kMasterRelease);
    double share[kBands], sSum = 0.0, rel[kBands];
    for (int b = 0; b < kBands; ++b) {
        share[b] = P(bp(b, kBShare)) / 100.0;
        sSum += share[b];
        rel[b] = P(bp(b, kBLink)) > 0.5 ? mRel : P(bp(b, kBRelease));
    }
    if (sSum <= 1e-9) for (double& s : share) s = 1.0; // no preference: equal shares
    const int qb = I(kQuantize) == kQ16 ? 16 : I(kQuantize) == kQ20 ? 20 : 24;
    const double q = std::pow(2.0, -(qb - 1)), invQ = 1.0 / q;
    const int dith = I(kDither), shape = I(kShaping);
    static constexpr double kShapeH[4][3] = {{0, 0, 0}, {0.5, 0, 0}, {1.0, 0, 0}, {1.623, -0.982, 0.109}};
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        dry_[0].push(static_cast<float>(x0));
        dry_[1].push(static_cast<float>(x1));
        an_.push(static_cast<float>(0.5 * (x0 + x1)));
        const double gin = drive_.next();
        double v[2] = {x0 * gin, x1 * gin};
        if (prof == kAggressive) for (double& s : v) s = softTo(s, ceil * 1.122, ceil * 0.8);
        const double ia = std::max(std::fabs(v[0]), std::fabs(v[1]));
        inPk_ = std::max(ia, inPk_ * mFall_);
        inHold_ = std::max(inHold_, ia);
        double y[2] = {0.0, 0.0};
        if (mode == kBasic) {
            const double pk = ia;
            const double g = mainLa_.tick(pk > ceil ? ceil / pk : 1.0, relCoef(mainLa_, mRel));
            for (int c = 0; c < 2; ++c) {
                mainDl_[static_cast<std::size_t>(c)].push(static_cast<float>(v[c]));
                y[c] = mainDl_[static_cast<std::size_t>(c)].tap(D_) * g;
            }
            for (int b = 0; b < kBands; ++b) bandG_[static_cast<std::size_t>(b)] = g;
        } else {
            // ---- split into 5 bands (both channels)
            double bnd[kBands][2];
            for (int c = 0; c < 2; ++c) {
                auto& L = lp_[static_cast<std::size_t>(c)];
                auto& H = hp_[static_cast<std::size_t>(c)];
                auto& A = ap_[static_cast<std::size_t>(c)];
                const double l1 = L[0].tick(v[c]), h1 = H[0].tick(v[c]);
                const double l2 = L[1].tick(h1), h2 = H[1].tick(h1);
                const double l3 = L[2].tick(h2), h3 = H[2].tick(h2);
                const double l4 = L[3].tick(h3), h4 = H[3].tick(h3);
                bnd[0][c] = A[2].tick(A[1].tick(A[0].tick(l1)));
                bnd[1][c] = A[4].tick(A[3].tick(l2));
                bnd[2][c] = A[5].tick(l3);
                bnd[3][c] = l4;
                bnd[4][c] = h4;
            }
            double sum[2] = {0.0, 0.0}, eTot = 0.0, seTot = 0.0;
            for (int b = 0; b < kBands; ++b) {
                const double bg = bgS_[static_cast<std::size_t>(b)].next();
                bnd[b][0] *= bg;
                bnd[b][1] *= bg;
                sum[0] += bnd[b][0];
                sum[1] += bnd[b][1];
                auto& e = bandE_[static_cast<std::size_t>(b)];
                e += (bnd[b][0] * bnd[b][0] + bnd[b][1] * bnd[b][1] - e) * eC_;
                eTot += e;
                seTot += share[b] * e;
                const double ba = std::max(std::fabs(bnd[b][0]), std::fabs(bnd[b][1]));
                bandIn_[static_cast<std::size_t>(b)] = std::max(ba, bandIn_[static_cast<std::size_t>(b)] * mFall_);
            }
            const double pk = std::max(std::fabs(sum[0]), std::fabs(sum[1]));
            const double reqDb = pk > ceil ? 20.0 * std::log10(pk / ceil) : 0.0;
            if (mode == kAdvanced) {
                // band-weighted detector, broadband audio
                const double g = mainLa_.tick(dbToLin(-reqDb), relCoef(mainLa_, mRel));
                for (int c = 0; c < 2; ++c) {
                    mainDl_[static_cast<std::size_t>(c)].push(static_cast<float>(v[c]));
                    y[c] = mainDl_[static_cast<std::size_t>(c)].tap(D_) * g;
                }
                for (int b = 0; b < kBands; ++b) bandG_[static_cast<std::size_t>(b)] = g;
            } else {
                for (int b = 0; b < kBands; ++b) {
                    const auto s = static_cast<std::size_t>(b);
                    double k = seTot > 1e-20 ? share[b] * eTot / seTot : 1.0;
                    k = std::min(k, 4.0);
                    k = 1.0 + iso * (k - 1.0);
                    const double g = bandLa_[s].tick(dbToLin(-k * reqDb), relCoef(bandLa_[s], rel[b]));
                    bandG_[s] = g;
                    for (int c = 0; c < 2; ++c) {
                        bandDl_[s][static_cast<std::size_t>(c)].push(static_cast<float>(bnd[b][c]));
                        const double o = bandDl_[s][static_cast<std::size_t>(c)].tap(D_) * g;
                        y[c] += o;
                        bandOut_[s] = std::max(std::fabs(o), bandOut_[s] * mFall_);
                    }
                }
            }
        }
        for (int b = 0; b < kBands; ++b) {
            const auto s = static_cast<std::size_t>(b);
            bandHold_[s] = std::max(bandHold_[s] * holdFall_, -20.0 * std::log10(std::max(1e-9, bandG_[s])));
        }
        // ---------------- stage 2: safety limiter (ANALOG knee, TRUE PEAK detector)
        if (dom == kAnalog) for (double& s : y) s = softTo(s, ceil, ceil * 0.708);
        double pk2 = 0.0;
        for (int c = 0; c < 2; ++c) {
            auto& h = tpHist_[static_cast<std::size_t>(c)];
            for (int k = 7; k > 0; --k) h[static_cast<std::size_t>(k)] = h[static_cast<std::size_t>(k - 1)];
            h[0] = y[c];
            pk2 = std::max(pk2, std::fabs(h[4]));
            if (dom == kTruePeak)
                for (int p = 0; p < 3; ++p) {
                    double s = 0.0;
                    for (int k = 0; k < 8; ++k) s += tpH_[static_cast<std::size_t>(p)][static_cast<std::size_t>(k)] * h[static_cast<std::size_t>(k)];
                    pk2 = std::max(pk2, std::fabs(s));
                }
            finDl_[static_cast<std::size_t>(c)].push(static_cast<float>(y[c]));
        }
        const double g2 = fin_.tick(pk2 > ceil ? ceil / pk2 : 1.0, coefFor(40.0, fs_));
        double o[2];
        for (int c = 0; c < 2; ++c) o[c] = finDl_[static_cast<std::size_t>(c)].tap(Af_ + 4) * g2;
        // ---------------- dither + quantize + noise shaping
        for (int c = 0; c < 2; ++c) {
            auto& e = err_[static_cast<std::size_t>(c)];
            const double fb = kShapeH[shape][0] * e[0] + kShapeH[shape][1] * e[1] + kShapeH[shape][2] * e[2];
            const double u = o[c] - fb;
            double d = 0.0;
            if (dith != kDitherNone) {
                rng_ = rng_ * 1664525u + 1013904223u;
                const double r1 = static_cast<double>(rng_ >> 8) / 16777216.0 - 0.5;
                if (dith == kTypeA) {
                    rng_ = rng_ * 1664525u + 1013904223u;
                    d = r1 + static_cast<double>(rng_ >> 8) / 16777216.0 - 0.5;
                } else {
                    d = r1 - prevU_[c];
                    prevU_[c] = r1;
                }
            }
            const double yq = std::round(u * invQ + d) * q;
            e[2] = e[1];
            e[1] = e[0];
            e[0] = yq - u;
            o[c] = yq;
        }
        if (bypass) {
            o[0] = dry_[0].tap(lat_);
            o[1] = dry_[1].tap(lat_);
        }
        out[0][i] = static_cast<float>(o[0]);
        if (nch > 1) out[1][i] = static_cast<float>(o[1]);
        const double oa = std::max(std::fabs(o[0]), std::fabs(o[1]));
        outPk_ = std::max(oa, outPk_ * mFall_);
        outHold_ = std::max(outHold_, oa);
    }
}

void PeakCitadelEngine::publish(hem::rack::Telemetry& t) {
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
    auto db = [](double v) { return static_cast<float>(20.0 * std::log10(std::max(v, 1e-9))); };
    for (int b = 0; b < kBands; ++b) {
        const auto s = static_cast<std::size_t>(b);
        t.set(kTBand + 4 * b, db(bandIn_[s]));
        t.set(kTBand + 4 * b + 1, static_cast<float>(bandGr(b)));
        t.set(kTBand + 4 * b + 2, db(bandOut_[s]));
        t.set(kTBand + 4 * b + 3, static_cast<float>(bandHold_[s]));
    }
    t.set(kTFinalGr, static_cast<float>(finalGr()));
    t.set(kTIn, db(inPk_));
    t.set(kTOut, db(outPk_));
    t.set(kTInHold, db(inHold_));
    t.set(kTOutHold, db(outHold_));
}

} // namespace hem::peakcitadel
