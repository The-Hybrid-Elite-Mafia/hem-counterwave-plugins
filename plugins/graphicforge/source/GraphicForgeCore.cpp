// HEM GraphicForge - ten-band graphic equalizer engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GraphicForgeCore.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::gforge {

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kChunk = 32;            // control-rate step: smoothing and re-solving happen every 32 samples
constexpr double kSmoothMs = 25.0;    // slider smoothing time constant
constexpr double kRampMs = 10.0;      // switch crossfades (EQ IN/OUT, ANALOG, POLARITY, BYPASS)
constexpr double kGainMs = 15.0;      // OUTPUT gain smoothing
constexpr double kLambda = 0.02;      // regularisation: keeps unreachable zig-zags from blowing the filters up
constexpr int kPasses = 3;
// ANALOG curve
constexpr double kDrive = 0.6, kBias = 0.1;

double logCosh(double u) noexcept {
    const double a = std::abs(u);
    return a + std::log1p(std::exp(-2.0 * a)) - std::numbers::ln2;
}
const double kTb = std::tanh(kDrive * kBias);
const double kSlope = kDrive * (1.0 - kTb * kTb);
} // namespace

// ---------------------------------------------------------------------------------------------------------- filters
double Biquad::magnitudeDb(double f, double fs) const noexcept {
    const double w = 2.0 * kPi * f / fs;
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2.0 * w), s2 = std::sin(2.0 * w);
    const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2);
    const double dr = 1.0 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
    return 10.0 * std::log10(std::max((nr * nr + ni * ni) / std::max(dr * dr + di * di, 1e-300), 1e-300));
}

Biquad designPeak(double centreHz, double fs, double q, double gainDb) noexcept {
    Biquad out;
    if (std::abs(gainDb) < 1e-12) return out; // identity
    if (gainDb < 0.0) {
        // exact inverse of the matching boost: swap numerator and denominator (the boost's zeros are minimum phase)
        const Biquad b = designPeak(centreHz, fs, q, -gainDb);
        out.b0 = 1.0 / b.b0;
        out.b1 = b.a1 / b.b0;
        out.b2 = b.a2 / b.b0;
        out.a1 = b.b1 / b.b0;
        out.a2 = b.b2 / b.b0;
        return out;
    }
    const double g = std::pow(10.0, gainDb / 20.0);
    const double w0 = 2.0 * kPi * std::min(centreHz, 0.49 * fs) / fs;
    const double zeta = 1.0 / (2.0 * q);
    // poles by impulse invariance
    const double a1 = zeta <= 1.0 ? -2.0 * std::exp(-zeta * w0) * std::cos(std::sqrt(1.0 - zeta * zeta) * w0)
                                  : -2.0 * std::exp(-zeta * w0) * std::cosh(std::sqrt(zeta * zeta - 1.0) * w0);
    const double a2 = std::exp(-2.0 * zeta * w0);
    const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
    const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
    const double A2 = -4.0 * a2;
    const auto analog2 = [&](double W) { // |H(jW)|^2 of the analog bell, W relative to the centre
        const double re = 1.0 - W * W;
        return (re * re + (W * g / q) * (W * g / q)) / (re * re + (W / q) * (W / q));
    };
    const double p1 = std::sin(w0 / 2.0) * std::sin(w0 / 2.0), p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    // numerator |N|^2 = B0*phi0 + B1*phi1 + B2*phi2 matched at DC, Nyquist and the centre
    const double B0 = A0;
    const double B1 = A1 * analog2(kPi / w0);
    const double Aw0 = A0 * p0 + A1 * p1 + A2 * p2;
    const double B2 = (g * g * Aw0 - B0 * p0 - B1 * p1) / p2;
    const double W = 0.5 * (std::sqrt(B0) + std::sqrt(B1));
    out.b1 = 0.5 * (std::sqrt(B0) - std::sqrt(B1));
    out.b0 = 0.5 * (W + std::sqrt(std::max(W * W + B2, 0.0)));
    out.b2 = W - out.b0;
    out.a1 = a1;
    out.a2 = a2;
    return out;
}

double cascadeDb(const std::array<double, kBands>& filterDb, double f, double fs) noexcept {
    double t = 0.0;
    for (int j = 0; j < kBands; ++j)
        if (filterDb[static_cast<std::size_t>(j)] != 0.0)
            t += designPeak(kCentreHz[static_cast<std::size_t>(j)], fs, kBandQ, filterDb[static_cast<std::size_t>(j)]).magnitudeDb(f, fs);
    return t;
}

namespace {
// Solves A x = b in place (n <= kBands), Gaussian elimination with partial pivoting.
void solveLinear(std::array<std::array<double, kBands>, kBands>& A, std::array<double, kBands>& b, int n) noexcept {
    for (int c = 0; c < n; ++c) {
        int piv = c;
        for (int r = c + 1; r < n; ++r)
            if (std::abs(A[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)]) > std::abs(A[static_cast<std::size_t>(piv)][static_cast<std::size_t>(c)])) piv = r;
        std::swap(A[static_cast<std::size_t>(c)], A[static_cast<std::size_t>(piv)]);
        std::swap(b[static_cast<std::size_t>(c)], b[static_cast<std::size_t>(piv)]);
        const double d = A[static_cast<std::size_t>(c)][static_cast<std::size_t>(c)];
        if (std::abs(d) < 1e-300) continue;
        for (int r = c + 1; r < n; ++r) {
            const double k = A[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)] / d;
            if (k == 0.0) continue;
            for (int cc = c; cc < n; ++cc) A[static_cast<std::size_t>(r)][static_cast<std::size_t>(cc)] -= k * A[static_cast<std::size_t>(c)][static_cast<std::size_t>(cc)];
            b[static_cast<std::size_t>(r)] -= k * b[static_cast<std::size_t>(c)];
        }
    }
    for (int r = n - 1; r >= 0; --r) {
        double s = b[static_cast<std::size_t>(r)];
        for (int cc = r + 1; cc < n; ++cc) s -= A[static_cast<std::size_t>(r)][static_cast<std::size_t>(cc)] * b[static_cast<std::size_t>(cc)];
        const double d = A[static_cast<std::size_t>(r)][static_cast<std::size_t>(r)];
        b[static_cast<std::size_t>(r)] = std::abs(d) < 1e-300 ? 0.0 : s / d;
    }
}
} // namespace

std::array<double, kBands> solveBandGains(const std::array<double, kBands>& target, double fs) noexcept {
    std::array<double, kBands> g{};
    bool any = false;
    for (double t : target) any = any || t != 0.0;
    if (!any) return g;
    std::array<double, kBands> proto{};
    proto.fill(17.0);
    for (int pass = 0; pass < kPasses; ++pass) {
        // M[i][j]: response of bell j (at its current size) at centre i, per dB of that bell
        std::array<std::array<double, kBands>, kBands> M{};
        for (int j = 0; j < kBands; ++j) {
            const double p = std::max(std::abs(proto[static_cast<std::size_t>(j)]), 1.0);
            const Biquad b = designPeak(kCentreHz[static_cast<std::size_t>(j)], fs, kBandQ, p);
            for (int i = 0; i < kBands; ++i)
                M[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] = b.magnitudeDb(kCentreHz[static_cast<std::size_t>(i)], fs) / p;
        }
        // regularised least squares with an active set for the +-kFilterLimitDb limits
        std::array<bool, kBands> fixed{};
        std::array<double, kBands> sol{};
        for (int round = 0; round < kBands; ++round) {
            std::array<int, kBands> freeIdx{};
            int nf = 0;
            for (int j = 0; j < kBands; ++j)
                if (!fixed[static_cast<std::size_t>(j)]) freeIdx[static_cast<std::size_t>(nf++)] = j;
            if (nf == 0) break;
            std::array<double, kBands> r{};
            for (int i = 0; i < kBands; ++i) {
                double v = target[static_cast<std::size_t>(i)];
                for (int j = 0; j < kBands; ++j)
                    if (fixed[static_cast<std::size_t>(j)]) v -= M[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] * sol[static_cast<std::size_t>(j)];
                r[static_cast<std::size_t>(i)] = v;
            }
            std::array<std::array<double, kBands>, kBands> A{};
            std::array<double, kBands> rhs{};
            for (int a = 0; a < nf; ++a) {
                const int ja = freeIdx[static_cast<std::size_t>(a)];
                for (int b = 0; b < nf; ++b) {
                    const int jb = freeIdx[static_cast<std::size_t>(b)];
                    double s = 0.0;
                    for (int i = 0; i < kBands; ++i) s += M[static_cast<std::size_t>(i)][static_cast<std::size_t>(ja)] * M[static_cast<std::size_t>(i)][static_cast<std::size_t>(jb)];
                    A[static_cast<std::size_t>(a)][static_cast<std::size_t>(b)] = s + (a == b ? kLambda : 0.0);
                }
                double s = 0.0;
                for (int i = 0; i < kBands; ++i) s += M[static_cast<std::size_t>(i)][static_cast<std::size_t>(ja)] * r[static_cast<std::size_t>(i)];
                rhs[static_cast<std::size_t>(a)] = s + kLambda * target[static_cast<std::size_t>(ja)];
            }
            solveLinear(A, rhs, nf);
            bool over = false;
            for (int a = 0; a < nf; ++a) {
                const int j = freeIdx[static_cast<std::size_t>(a)];
                sol[static_cast<std::size_t>(j)] = rhs[static_cast<std::size_t>(a)];
                if (std::abs(rhs[static_cast<std::size_t>(a)]) > kFilterLimitDb) {
                    sol[static_cast<std::size_t>(j)] = std::clamp(rhs[static_cast<std::size_t>(a)], -kFilterLimitDb, kFilterLimitDb);
                    fixed[static_cast<std::size_t>(j)] = true;
                    over = true;
                }
            }
            if (!over) break;
        }
        g = sol;
        proto = sol;
    }
    return g;
}

// ---------------------------------------------------------------------------------------------------------- analog
double analogCurve(double x) noexcept { return (std::tanh(kDrive * (x + kBias)) - kTb) / kSlope; }
double analogAntiderivative(double x) noexcept { return (logCosh(kDrive * (x + kBias)) / kDrive - kTb * x) / kSlope; }

// ---------------------------------------------------------------------------------------------------------- engine
void GraphicForgeCore::prepare(double sampleRate, int channels) noexcept {
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    channels_ = std::clamp(channels, 1, kMaxChannels);
    rampStep_ = 1.0 / (kRampMs * 0.001 * fs_);
    smoothCoef_ = 1.0 - std::exp(-static_cast<double>(kChunk) / (kSmoothMs * 0.001 * fs_));
    gainCoef_ = 1.0 - std::exp(-1.0 / (kGainMs * 0.001 * fs_));
    dcR_ = std::exp(-2.0 * kPi * 5.0 / fs_);
    reset();
}

void GraphicForgeCore::reset() noexcept {
    for (auto& z : z_) z = {0.0, 0.0};
    anPrev_.fill(0.0);
    dcX_.fill(0.0);
    dcY_.fill(0.0);
    primed_ = false;
    sinceSolve_ = 0;
    for (auto& p : blockPeak_) p.store(0.0f, std::memory_order_relaxed);
}

void GraphicForgeCore::updateFilters() noexcept {
    bool changed = false;
    for (std::size_t j = 0; j < kBands; ++j)
        if (smoothDb_[j] != solvedFor_[j]) changed = true;
    if (!changed) return;
    solvedFor_ = smoothDb_;
    filterDb_ = solveBandGains(smoothDb_, fs_);
    bool flat = true;
    for (std::size_t j = 0; j < kBands; ++j) {
        bq_[j] = designPeak(kCentreHz[j], fs_, kBandQ, filterDb_[j]);
        flat = flat && filterDb_[j] == 0.0;
    }
    if (flat && !filtersFlat_)
        for (auto& z : z_) z = {0.0, 0.0};
    filtersFlat_ = flat;
}

void GraphicForgeCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s) noexcept {
    const int ch = std::clamp(std::min(channels, channels_), 1, kMaxChannels);
    std::array<double, kBands> target{};
    for (std::size_t j = 0; j < kBands; ++j) target[j] = std::clamp(s.bandDb[j], -kBandRangeDb, kBandRangeDb);
    const double eqT = s.eqIn ? 1.0 : 0.0, anT = s.analog ? 1.0 : 0.0, byT = s.bypass ? 1.0 : 0.0;
    const double gainT = std::pow(10.0, std::clamp(s.outputDb, kOutMinDb, kOutMaxDb) / 20.0);
    std::array<double, kMaxChannels> polT{s.invert[0] ? -1.0 : 1.0, s.invert[1] ? -1.0 : 1.0};
    if (!primed_) { // first block after reset: start where the settings are (no fade-in from the defaults)
        smoothDb_ = target;
        eqMix_ = eqT;
        anMix_ = anT;
        byMix_ = byT;
        outGain_ = gainT;
        pol_ = polT;
        primed_ = true;
    }
    const auto ramp = [](double& v, double t, double step) {
        if (v < t) v = std::min(t, v + step);
        else if (v > t) v = std::max(t, v - step);
    };
    const double polStep = 2.0 * rampStep_; // polarity travels +1 -> -1 in the same 10 ms
    std::array<float, kMaxChannels> peak{};
    for (int p0 = 0; p0 < frames; p0 += kChunk) {
        const int n = std::min(kChunk, frames - p0);
        for (std::size_t j = 0; j < kBands; ++j) {
            const double d = target[j] - smoothDb_[j];
            smoothDb_[j] = std::abs(d) < 1e-3 ? target[j] : smoothDb_[j] + smoothCoef_ * d;
        }
        updateFilters();
        // per-sample ramps are shared by the channels: remember the start, rerun per channel
        const double eq0 = eqMix_, an0 = anMix_, by0 = byMix_, g0 = outGain_;
        const std::array<double, kMaxChannels> pol0 = pol_;
        for (int c = 0; c < ch; ++c) {
            eqMix_ = eq0;
            anMix_ = an0;
            byMix_ = by0;
            outGain_ = g0;
            double pol = pol0[static_cast<std::size_t>(c)];
            const float* x = in[c] + p0;
            float* y = out[c] + p0;
            auto& zc = z_;
            const std::size_t zb = static_cast<std::size_t>(c) * kBands;
            double& anPrev = anPrev_[static_cast<std::size_t>(c)];
            double& dcX = dcX_[static_cast<std::size_t>(c)];
            double& dcY = dcY_[static_cast<std::size_t>(c)];
            float pk = peak[static_cast<std::size_t>(c)];
            for (int i = 0; i < n; ++i) {
                const double dry = static_cast<double>(x[i]);
                ramp(pol, polT[static_cast<std::size_t>(c)], polStep);
                ramp(eqMix_, eqT, rampStep_);
                ramp(anMix_, anT, rampStep_);
                ramp(byMix_, byT, rampStep_);
                if (outGain_ != gainT) {
                    outGain_ += gainCoef_ * (gainT - outGain_);
                    if (std::abs(outGain_ - gainT) < 1e-9 * gainT) outGain_ = gainT;
                }
                double v = pol == 1.0 ? dry : dry * pol;
                if (!filtersFlat_ && eqMix_ > 0.0) {
                    double e = v;
                    for (std::size_t j = 0; j < kBands; ++j) {
                        if (filterDb_[j] == 0.0) continue;
                        const Biquad& b = bq_[j];
                        auto& z = zc[zb + j];
                        const double o = b.b0 * e + z[0];
                        z[0] = b.b1 * e - b.a1 * o + z[1];
                        z[1] = b.b2 * e - b.a2 * o;
                        e = o;
                    }
                    v = eqMix_ == 1.0 ? e : v + eqMix_ * (e - v);
                }
                if (anMix_ > 0.0) {
                    const double dx = v - anPrev;
                    const double sat = std::abs(dx) > 1e-6 ? (analogAntiderivative(v) - analogAntiderivative(anPrev)) / dx
                                                           : analogCurve(0.5 * (v + anPrev));
                    const double hp = sat - dcX + dcR_ * dcY; // DC blocker (the bias makes a little DC)
                    dcX = sat;
                    dcY = hp;
                    anPrev = v;
                    v = anMix_ == 1.0 ? hp : v + anMix_ * (hp - v);
                } else {
                    anPrev = v;
                    // keep the DC blocker primed as if it had been running on a DC-free signal, so ANALOG ON starts
                    // at the signal itself instead of a step that decays (a thump)
                    dcX = analogCurve(v);
                    dcY = dcX;
                }
                if (outGain_ != 1.0) v *= outGain_;
                const double o = byMix_ == 0.0 ? v : byMix_ == 1.0 ? dry : v + byMix_ * (dry - v);
                const float of = static_cast<float>(o);
                y[i] = of;
                pk = std::max(pk, std::abs(of));
            }
            pol_[static_cast<std::size_t>(c)] = pol;
            peak[static_cast<std::size_t>(c)] = pk;
        }
        // channels beyond the first share the ramps; a mono instance still has to move the second polarity ramp
        for (int c = ch; c < kMaxChannels; ++c) pol_[static_cast<std::size_t>(c)] = polT[static_cast<std::size_t>(c)];
    }
    float held = held_.load(std::memory_order_relaxed);
    for (int c = 0; c < ch; ++c) {
        const float pk = peak[static_cast<std::size_t>(c)];
        auto& bp = blockPeak_[static_cast<std::size_t>(c)];
        if (pk > bp.load(std::memory_order_relaxed)) bp.store(pk, std::memory_order_relaxed);
        if (pk > 1.0f) clip_[static_cast<std::size_t>(c)].store(true, std::memory_order_relaxed);
        held = std::max(held, pk);
    }
    held_.store(held, std::memory_order_relaxed);
}

float GraphicForgeCore::takeBlockPeak(int ch) noexcept {
    return blockPeak_[static_cast<std::size_t>(std::clamp(ch, 0, kMaxChannels - 1))].exchange(0.0f, std::memory_order_relaxed);
}
float GraphicForgeCore::heldPeakDb() const noexcept {
    const float h = held_.load(std::memory_order_relaxed);
    return h > 1e-6f ? 20.0f * std::log10(h) : -120.0f;
}
bool GraphicForgeCore::clipped(int ch) const noexcept {
    return clip_[static_cast<std::size_t>(std::clamp(ch, 0, kMaxChannels - 1))].load(std::memory_order_relaxed);
}
void GraphicForgeCore::resetHold() noexcept { held_.store(0.0f, std::memory_order_relaxed); }
void GraphicForgeCore::resetClip() noexcept {
    for (auto& c : clip_) c.store(false, std::memory_order_relaxed);
}

} // namespace hem::gforge
