// HEM Hum Null - streaming port of the CounterWave hum engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "HumCore.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::hum {

namespace {
constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr int kWhine = HumCore::kMaxHarmonics + 1; // slot 17
constexpr double kShortSec = 0.1;                  // short phasor average for the steadiness measure
constexpr double kProbeSec = 2.0;                  // AUTO probes' long average

double wrap(double p) noexcept {
    if (p >= kTwoPi || p < 0.0) p -= kTwoPi * std::floor(p / kTwoPi);
    return p;
}
// Magnitude of a bounded audio phasor. std::abs(complex) is an overflow-safe hypot that MSVC's
// 32-bit runtime makes very slow on some CPUs (the per-sample loop calls it ~44 times per sample);
// these values never come near overflow, so the plain form is exact enough and much cheaper.
inline double mag(const std::complex<double>& z) noexcept {
    return std::sqrt(z.real() * z.real() + z.imag() * z.imag());
}
double smoothstep(double x, double a, double b) noexcept {
    const double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
} // namespace

void HumCore::prepare(double sampleRate, int channels) {
    fs_ = sampleRate;
    ch_ = std::clamp(channels, 1, kMaxChannels);
    const std::size_t n = static_cast<std::size_t>(ch_) * (kMaxHarmonics + 2);
    model_.assign(n, {});
    longAvg_.assign(n, {});
    shortAvg_.assign(n, {});
    magAvg_.assign(n, 0.0);
    guard_[0].prepare(fs_);
    guard_[1].prepare(fs_);
    guard_[0].setBase(50.0);
    guard_[1].setBase(60.0);
    ctlEvery_ = std::max(1, static_cast<int>(std::lround(fs_ / 100.0))); // control step every 10 ms
    scopeIn_ = std::vector<std::atomic<float>>(kSpecPoints);
    scopeOut_ = std::vector<std::atomic<float>>(kSpecPoints);
    reset();
}

void HumCore::reset() noexcept {
    std::fill(model_.begin(), model_.end(), std::complex<double>{});
    std::fill(longAvg_.begin(), longAvg_.end(), std::complex<double>{});
    std::fill(shortAvg_.begin(), shortAvg_.end(), std::complex<double>{});
    std::fill(magAvg_.begin(), magAvg_.end(), 0.0);
    gate_.fill(0.0);
    gateCur_.fill(0.0);
    steady_.fill(0.0);
    allow_.fill(0.0);
    allowCur_.fill(0.0);
    for (auto& q : guard_) q.reset();
    familyOn_ = false;
    prevPh_.fill({});
    probe_ = {};
    fam_ = {};
    whine_ = {};
    nominal_ = 0.0;
    lastBase_ = Base::Auto;
    lastWhineKnob_ = -1.0;
    autoTime_ = 0.0;
    autoChoice_ = -1;
    ctlCounter_ = 0;
    inEnergy_ = remEnergy_ = 0.0;
    peakHold_ = -120.0f;
    for (auto& v : scopeIn_) v.store(0.0f, std::memory_order_relaxed);
    for (auto& v : scopeOut_) v.store(0.0f, std::memory_order_relaxed);
    scopePos_.store(0);
    for (auto& v : harmDb_) v.store(-120.0f);
    for (auto& v : harmOn_) v.store(false);
    f0Out_.store(0.0f);
    whineDb_.store(-120.0f);
    whineHzOut_.store(0.0f);
    locked_.store(0);
    low_.store(0);
    reductionDb_.store(-120.0f);
}

// AUTO: which mains family (50 or 60 Hz) is steadily present. Probes run on the mono input at the nominal
// frequencies; score = sum over harmonics 1-4 of |long phasor| x steadiness.
void HumCore::updateAuto(double dtSec) noexcept {
    autoTime_ += dtSec;
    double score[2] = {0.0, 0.0}, best[2] = {0.0, 0.0};
    for (int fam = 0; fam < 2; ++fam)
        for (int h = 1; h <= 4; ++h) {
            const auto& p = probe_[static_cast<std::size_t>(fam)];
            const double st = p.mag[static_cast<std::size_t>(h)] > 1e-12 ? std::abs(p.lg[static_cast<std::size_t>(h)]) / p.mag[static_cast<std::size_t>(h)] : 0.0;
            score[fam] += std::abs(p.lg[static_cast<std::size_t>(h)]) * st;
            if (h <= 3) best[fam] = std::max(best[fam], st); // mains hum always carries a steady low member
        }
    if (autoTime_ < 1.5) return;
    for (int fam = 0; fam < 2; ++fam) {
        const int other = 1 - fam;
        const double need = autoChoice_ < 0 ? 2.0 : 4.0; // hysteresis once a family is chosen
        if (fam != autoChoice_ && best[fam] >= 0.6 && score[fam] > need * score[other] + 1e-9) {
            autoChoice_ = fam;
            nominal_ = fam == 0 ? 50.0 : 60.0;
            fam_.freq = nominal_;
            std::fill(model_.begin(), model_.end(), std::complex<double>{});
            std::fill(longAvg_.begin(), longAvg_.end(), std::complex<double>{});
            std::fill(shortAvg_.begin(), shortAvg_.end(), std::complex<double>{});
            std::fill(magAvg_.begin(), magAvg_.end(), 0.0);
            gate_.fill(0.0);
            gateCur_.fill(0.0);
        }
    }
}

// Every 10 ms: steadiness gates, frequency lock, meters.
void HumCore::updateLock(const Settings& s, double dtSec) noexcept {
    const int H = std::clamp(s.harmonics, 1, kMaxHarmonics);
    const std::size_t K = kMaxHarmonics + 2;
    int locked = 0;
    // The family is present only while one of its three lowest members is steady (app: a hum family is found from its
    // 40-70 Hz fundamental region; members without a clear line of their own need a steadier phase, 0.9).
    for (int h = 1; h <= kWhine; ++h) {
        double lg = 0.0, mg = 0.0;
        for (int c = 0; c < ch_; ++c) {
            const std::size_t i = static_cast<std::size_t>(c) * K + static_cast<std::size_t>(h);
            lg += std::abs(longAvg_[i]);
            mg += magAvg_[i];
        }
        steady_[static_cast<std::size_t>(h)] = mg > 1e-15 ? lg / mg : 0.0;
    }
    double low = 0.0;
    for (int h = 1; h <= std::min(3, H); ++h) low = std::max(low, steady_[static_cast<std::size_t>(h)]);
    const auto& guard = guard_[nominal_ == 50.0 ? 0 : 1];
    familyOn_ = familyOn_ ? low >= s.minSteadiness - 0.1 : low >= s.minSteadiness;
    for (int h = 1; h <= kWhine; ++h) {
        const bool active = h == kWhine ? s.whineHz > 0.0 : (nominal_ > 0.0 && familyOn_ && h <= H && h * fam_.freq < 0.45 * fs_);
        std::complex<double> L{};
        for (int c = 0; c < ch_; ++c) L += longAvg_[static_cast<std::size_t>(c) * K + static_cast<std::size_t>(h)];
        const double need = (h <= 3 || h == kWhine) ? s.minSteadiness : s.memberSteadiness;
        const double target = active ? smoothstep(steady_[static_cast<std::size_t>(h)], need - 0.1, need + 0.1) : 0.0;
        if (!s.nullLock) {
            gate_[static_cast<std::size_t>(h)] = target; // per-sample ramp is applied in process()
            allow_[static_cast<std::size_t>(h)] = h == kWhine || (nominal_ > 0.0 && guard.allows(h)) ? 1.0 : 0.0;
        }
        const bool taken = active && target > 0.5 && allow_[static_cast<std::size_t>(h)] > 0.5;
        const double amp = std::abs(L) / ch_ / std::sqrt(2.0);
        if (h <= kMaxHarmonics) {
            harmDb_[static_cast<std::size_t>(h)].store(static_cast<float>(20.0 * std::log10(amp + 1e-9)), std::memory_order_relaxed);
            harmOn_[static_cast<std::size_t>(h)].store(taken, std::memory_order_relaxed);
            locked += taken;
        } else {
            whineDb_.store(static_cast<float>(active && target > 0.5 ? 20.0 * std::log10(amp + 1e-9) : -120.0), std::memory_order_relaxed);
        }
    }
    locked_.store(locked, std::memory_order_relaxed);
    low_.store(static_cast<int>(locked > 0 ? Low::Hum : nominal_ > 0.0 && familyOn_ && guard.played() ? Low::Bass : Low::Listening), std::memory_order_relaxed);
    // frequency lock (phase-locked loop): the long phasors rotate at the frequency error
    if (!s.nullLock) {
        auto pll = [&](Osc& o, int hFrom, int hTo, double centre, double range) {
            double num = 0.0, den = 0.0, maxGate = 0.0; // the loop only steers on members that are really locked
            for (int h = hFrom; h <= hTo; ++h) {
                maxGate = std::max(maxGate, gate_[static_cast<std::size_t>(h)]);
                std::complex<double> L{};
                for (int c = 0; c < ch_; ++c) L += longAvg_[static_cast<std::size_t>(c) * K + static_cast<std::size_t>(h)];
                const auto& prev = prevPh_[static_cast<std::size_t>(h)];
                if (std::abs(L) > 1e-12 && std::abs(prev) > 1e-12) {
                    const double dphi = std::arg(L * std::conj(prev));
                    const double w = std::abs(L) * gate_[static_cast<std::size_t>(h)];
                    const double hh = h == kWhine ? 1.0 : static_cast<double>(h);
                    num += w * dphi / hh;
                    den += w;
                }
                prevPh_[static_cast<std::size_t>(h)] = L;
            }
            if (s.tracking && den > 0.0 && maxGate > 0.5 && s.adaptation > 0.0) {
                const double errHz = num / den / (kTwoPi * dtSec);
                o.freq = std::clamp(o.freq + 0.5 * s.adaptation * errHz, centre - range, centre + range);
            } else if (!s.tracking) {
                o.freq = centre;
            }
        };
        if (nominal_ > 0.0) pll(fam_, 1, std::min(3, H), nominal_, std::clamp(s.rangeHz, 0.0, 2.0));
        if (s.whineHz > 0.0) pll(whine_, kWhine, kWhine, s.whineHz, std::clamp(s.rangeHz, 0.0, 2.0) * s.whineHz / 50.0);
    }
    f0Out_.store(static_cast<float>(nominal_ > 0.0 ? fam_.freq : 0.0), std::memory_order_relaxed);
    whineHzOut_.store(static_cast<float>(s.whineHz > 0.0 ? whine_.freq : 0.0), std::memory_order_relaxed);
}

void HumCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, bool listen,
                      bool bypass) noexcept {
    const int ch = std::min(channels, ch_);
    // base frequency / whine knob changes
    if (s.base != lastBase_) {
        lastBase_ = s.base;
        autoChoice_ = -1;
        autoTime_ = 0.0;
        nominal_ = s.base == Base::Hz50 ? 50.0 : s.base == Base::Hz60 ? 60.0 : 0.0;
        fam_.freq = nominal_;
        std::fill(model_.begin(), model_.end(), std::complex<double>{});
        std::fill(longAvg_.begin(), longAvg_.end(), std::complex<double>{});
        std::fill(shortAvg_.begin(), shortAvg_.end(), std::complex<double>{});
        std::fill(magAvg_.begin(), magAvg_.end(), 0.0);
        gate_.fill(0.0);
        gateCur_.fill(0.0);
        prevPh_.fill({});
    }
    if (std::abs(s.whineHz - lastWhineKnob_) > 1e-6) {
        lastWhineKnob_ = s.whineHz;
        whine_.freq = s.whineHz;
        for (int c = 0; c < ch_; ++c) {
            const std::size_t i = static_cast<std::size_t>(c) * (kMaxHarmonics + 2) + kWhine;
            model_[i] = longAvg_[i] = shortAvg_[i] = {};
            magAvg_[i] = 0.0;
        }
        prevPh_[kWhine] = {};
    }
    const int H = std::clamp(s.harmonics, 1, kMaxHarmonics);
    const std::size_t K = kMaxHarmonics + 2;
    const double mu = 1.0 / (std::clamp(s.smoothSec, 0.05, 30.0) * fs_);
    const double aL = mu, aS = 1.0 / (kShortSec * fs_), aP = 1.0 / (kProbeSec * fs_);
    const double aE = 1.0 / (0.3 * fs_);
    const double gateStep = 1.0 / static_cast<double>(ctlEvery_);
    const bool freeze = s.nullLock;
    const double openStep = 1.0 / fs_, closeStep = 1.0 / (0.03 * fs_); // in over 1 s, out within 30 ms
    const double range = std::clamp(s.rangeHz, 0.0, 2.0);
    const bool useWhine = s.whineHz > 0.0 && s.whineHz < 0.45 * fs_;
    std::array<std::complex<double>, kMaxHarmonics + 2> z{};
    std::array<double, kMaxHarmonics + 2> g{};
    int hMax = 0;
    if (nominal_ > 0.0)
        for (int h = 1; h <= H; ++h)
            if (h * fam_.freq < 0.45 * fs_) hMax = h;
    float blockPeak = 0.0f;
    std::uint32_t sp = scopePos_.load(std::memory_order_relaxed);
    for (int i = 0; i < frames; ++i) {
        // oscillators
        fam_.phase = wrap(fam_.phase + kTwoPi * fam_.freq / fs_);
        const std::complex<double> z1(std::cos(fam_.phase), std::sin(fam_.phase));
        z[1] = z1;
        for (int h = 2; h <= hMax; ++h) z[static_cast<std::size_t>(h)] = z[static_cast<std::size_t>(h - 1)] * z1;
        if (useWhine) {
            whine_.phase = wrap(whine_.phase + kTwoPi * whine_.freq / fs_);
            z[kWhine] = {std::cos(whine_.phase), std::sin(whine_.phase)};
        }
        // gates ramp toward their control-step targets (no clicks)
        for (int h = 1; h <= kWhine; ++h) {
            double& gc = gateCur_[static_cast<std::size_t>(h)];
            gc += std::clamp(gate_[static_cast<std::size_t>(h)] - gc, -gateStep, gateStep);
            double& ac = allowCur_[static_cast<std::size_t>(h)];
            ac += std::clamp(allow_[static_cast<std::size_t>(h)] - ac, -closeStep, openStep);
            g[static_cast<std::size_t>(h)] = gc * ac;
        }
        // AUTO probes on the mono input
        double mono = 0.0;
        for (int c = 0; c < ch; ++c) mono += static_cast<double>(in[c][i]);
        mono /= ch;
        const std::complex<double> both(static_cast<double>(in[0][i]), ch > 1 ? static_cast<double>(in[1][i]) : 0.0);
        if (s.base != Base::Hz60) guard_[0].push(both, range);
        if (s.base != Base::Hz50) guard_[1].push(both, range);
        if (s.base == Base::Auto) {
            for (int fam = 0; fam < 2; ++fam) {
                auto& p = probe_[static_cast<std::size_t>(fam)];
                p.phase = wrap(p.phase + kTwoPi * (fam == 0 ? 50.0 : 60.0) / fs_);
                const std::complex<double> q1(std::cos(p.phase), -std::sin(p.phase));
                std::complex<double> q = q1;
                for (int h = 1; h <= 4; ++h) {
                    const std::complex<double> d = 2.0 * mono * q;
                    auto& lg = p.lg[static_cast<std::size_t>(h)];
                    auto& sh = p.sh[static_cast<std::size_t>(h)];
                    lg += aP * (d - lg);
                    sh += aS * (d - sh);
                    p.mag[static_cast<std::size_t>(h)] += aP * (mag(sh) - p.mag[static_cast<std::size_t>(h)]);
                    q *= q1;
                }
            }
        }
        float monoOut = 0.0f;
        for (int c = 0; c < ch; ++c) {
            const float xf = in[c][i];
            const double x = static_cast<double>(xf);
            blockPeak = std::max(blockPeak, std::abs(xf));
            const std::size_t base = static_cast<std::size_t>(c) * K;
            double est = 0.0, rem = 0.0;
            std::array<double, kMaxHarmonics + 2> e{};
            for (int h = 1; h <= hMax; ++h) {
                const auto hh = static_cast<std::size_t>(h);
                e[hh] = (model_[base + hh] * z[hh]).real();
                est += e[hh];
            }
            if (useWhine) {
                e[kWhine] = (model_[base + kWhine] * z[kWhine]).real();
                est += e[kWhine];
            }
            const double resid = x - est;
            auto learn = [&](std::size_t hh) {
                const std::complex<double> zc = std::conj(z[hh]);
                if (!freeze) model_[base + hh] += 2.0 * mu * resid * zc;
                const std::complex<double> d = 2.0 * x * zc;
                longAvg_[base + hh] += aL * (d - longAvg_[base + hh]);
                shortAvg_[base + hh] += aS * (d - shortAvg_[base + hh]);
                magAvg_[base + hh] += aL * (mag(shortAvg_[base + hh]) - magAvg_[base + hh]);
            };
            for (int h = 1; h <= hMax; ++h) {
                learn(static_cast<std::size_t>(h));
                rem += g[static_cast<std::size_t>(h)] * e[static_cast<std::size_t>(h)];
            }
            if (useWhine) {
                learn(kWhine);
                rem += g[kWhine] * e[kWhine];
            }
            const double r = s.depth * rem;
            float y;
            if (bypass) y = xf;
            else if (listen) y = static_cast<float>(r);
            else y = r == 0.0 ? xf : static_cast<float>(x - r);
            out[c][i] = y;
            monoOut += y;
            inEnergy_ += aE * (x * x - inEnergy_);
            remEnergy_ += aE * (r * r - remEnergy_);
        }
        for (int c = ch; c < channels; ++c) out[c][i] = 0.0f;
        scopeIn_[sp % kSpecPoints].store(static_cast<float>(mono), std::memory_order_relaxed);
        scopeOut_[sp % kSpecPoints].store(monoOut / static_cast<float>(ch), std::memory_order_relaxed);
        ++sp;
        if (++ctlCounter_ >= ctlEvery_) {
            ctlCounter_ = 0;
            const double dt = static_cast<double>(ctlEvery_) / fs_;
            if (s.base == Base::Auto) updateAuto(dt);
            updateLock(s, dt);
            if (nominal_ > 0.0)
                for (int h = 1; h <= H; ++h)
                    if (h * fam_.freq < 0.45 * fs_) hMax = h;
        }
    }
    scopePos_.store(sp, std::memory_order_release);
    const float pdb = blockPeak > 0.0f ? 20.0f * std::log10(blockPeak) : -120.0f;
    peakHold_ = std::max(pdb, peakHold_ - 20.0f * static_cast<float>(frames) / static_cast<float>(fs_));
    inPeakDb_.store(peakHold_, std::memory_order_relaxed);
    reductionDb_.store(static_cast<float>(inEnergy_ > 1e-20 ? std::max(-120.0, 10.0 * std::log10(remEnergy_ / inEnergy_ + 1e-12)) : -120.0),
                       std::memory_order_relaxed);
}

void HumCore::readScope(std::vector<float>& in, std::vector<float>& out) const {
    in.resize(kSpecPoints);
    out.resize(kSpecPoints);
    const std::uint32_t end = scopePos_.load(std::memory_order_acquire);
    for (int k = 0; k < kSpecPoints; ++k) {
        const std::uint32_t idx = (end + static_cast<std::uint32_t>(k)) % kSpecPoints; // oldest first
        in[static_cast<std::size_t>(k)] = scopeIn_[idx].load(std::memory_order_relaxed);
        out[static_cast<std::size_t>(k)] = scopeOut_[idx].load(std::memory_order_relaxed);
    }
}

} // namespace hem::hum
