// HEM V.P.R.A - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VpraEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::vpra {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
inline double w(double hz, double fs) { return 2.0 * kPi * std::clamp(hz, 5.0, 0.45 * fs) / fs; }
constexpr double kScale[3] = {1.0, 1.25, 1.5};
constexpr double kRelMs[3] = {200.0, 100.0, 50.0};
constexpr int kCtrl = 32;

// band layout of the EQ chain
std::array<hem::eqs::BandSpec, 6> toneSpecs(const std::array<double, kNumParams>& v) {
    const auto P = [&](int k) { return v[static_cast<std::size_t>(k)]; };
    const double custom[5] = {P(kBodyF), P(kMudF), P(kPresF), P(kBrightF), P(kAirF)};
    double f[5];
    focusFreqs(static_cast<int>(std::lround(P(kFocus))), custom, f);
    const double sc = kScale[std::clamp(static_cast<int>(std::lround(P(kProcMode))), 0, 2)];
    std::array<hem::eqs::BandSpec, 6> s{};
    s[0].shape = hem::eqs::kLowCut;
    s[0].f = P(kLowCut);
    s[0].order = 3;
    s[0].on = P(kLowCut) > kLowCutOff + 0.5;
    s[0].g = 0.0;
    s[0].q = 0.7071;
    const auto bell = [&](hem::eqs::BandSpec& b, int shape, double fr, double g, double q) {
        b.shape = shape;
        b.f = fr;
        b.g = std::clamp(g * sc, -18.0, 18.0);
        b.q = q;
        b.order = 2;
        b.on = std::fabs(b.g) > 1e-9;
    };
    bell(s[1], hem::eqs::kBell, f[0], P(kBody), 0.9);
    bell(s[2], hem::eqs::kBell, f[1], -10.0 * P(kMud) / 100.0, 1.2);
    bell(s[3], hem::eqs::kBell, f[2], P(kPresence), 0.9);
    bell(s[4], hem::eqs::kHighShelf, f[3], P(kBrightness), 0.7071);
    bell(s[5], hem::eqs::kHighShelf, f[4], P(kAir), 0.7071);
    return s;
}
hem::eqs::BandCoefs designOrOff(const hem::eqs::BandSpec& s, double fs) { return s.on ? hem::eqs::design(s, fs) : hem::eqs::BandCoefs{}; }
} // namespace

double VpraEngine::toneDb(const std::array<double, kNumParams>& v, double f, double fs) {
    double db = 0.0;
    for (const auto& s : toneSpecs(v))
        if (s.on) db += hem::eqs::bandDb(hem::eqs::design(s, fs), f, fs);
    return db;
}

void VpraEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& o : ovs_) o.setFactorLog2(1);
    for (auto& wm : warm_) wm.prepare(2.0 * fs);
    for (auto& d : satDry_) d.prepare(kLatency + 2);
    for (auto& d : byp_) d.prepare(kLatency + 2);
    wideTap_ = static_cast<int>(0.010 * fs);
    wideLine_.prepare(wideTap_ + 2);
    envK_ = coefFor(20.0, fs);
    for (auto* s : {&satMix_, &width_, &center_, &wideAmt_, &outG_}) s->setTime(20.0, fs);
    for (auto& p : pk_) p.prepare(fs);
    an_.prepare(fs);
    peakSpec_.fill(-120.0f);
    dirty_ = true;
    configure();
    for (auto* s : {&satMix_, &width_, &center_, &wideAmt_, &outG_}) s->snap(s->target);
    reset();
}

void VpraEngine::reset() {
    for (auto& e : eq_) e.reset();
    resDet_.reset();
    for (auto& d : det_) d.reset();
    detEnv_.fill(0.0);
    prom_.fill(0.0);
    resEnv_ = broadEnv_ = 0.0;
    resCut_ = resTarget_ = deresCut_ = 0.0;
    deresF_ = P(kDeresFreq);
    bodyBp_.reset();
    presBp_.reset();
    airHp_.reset();
    bodyEnv_ = presEnv_ = airEnv_ = 0.0;
    for (auto& o : ovs_) o.reset();
    for (auto& wm : warm_) wm.reset();
    for (auto& d : satDry_) d.reset();
    for (auto& d : byp_) d.reset();
    centerBp_.reset();
    wideLine_.reset();
    ctrl_ = 0;
    satWasOn_ = false;
}

void VpraEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    dirty_ = true;
}

void VpraEngine::configure() {
    dirty_ = false;
    const auto ts = toneSpecs(v_);
    for (int k = 0; k < 6; ++k) {
        const auto c = designOrOff(ts[static_cast<std::size_t>(k)], fs_);
        for (auto& e : eq_) e.set(k, c);
    }
    const int pm = std::clamp(static_cast<int>(std::lround(P(kProcMode))), 0, 2);
    atk_ = coefFor(5.0, fs_ / kCtrl);
    rel_ = coefFor(kRelMs[pm], fs_ / kCtrl);
    // RESONANCE CONTROL detector: band-pass at FREQ / Q
    resDet_.c = bilinear(proto::bandPass(P(kResQ)), w(P(kResFreq), fs_));
    // DE-RESONATE bank: 1/12 octave steps, -1 .. +1 octave around FREQ (Q ~ 17)
    for (int k = 0; k < kDetN; ++k) {
        const double hz = P(kDeresFreq) * std::pow(2.0, (k - kDetN / 2) / 12.0);
        detHz_[static_cast<std::size_t>(k)] = hz;
        det_[static_cast<std::size_t>(k)].c = bilinear(proto::bandPass(17.0), w(hz, fs_));
    }
    bodyBp_.c = bilinear(proto::bandPass(0.7), w(250.0, fs_));
    presBp_.c = bilinear(proto::bandPass(0.7), w(3500.0, fs_));
    airHp_.c = bilinear(proto::highPass(0.7071), w(10000.0, fs_));
    // saturation: drive up to +24 dB into the curve, output trimmed so a -12 dBFS peak keeps its level
    const int sm = static_cast<int>(std::lround(P(kSatMode)));
    const double g = dbToLin(24.0 * P(kSatDrive) / 100.0), bias = sm == kWarm ? 0.2 : sm == kRich ? 0.4 : 0.0;
    for (auto& wm : warm_) {
        wm.drive = g;
        wm.bias = bias;
    }
    satTrim_ = 1.0;
    if (P(kSatDrive) > 0.0) {
        constexpr double A = 0.25;
        constexpr int N = 64;
        const double tb = std::tanh(bias);
        double a1 = 0.0;
        for (int n = 0; n < N; ++n) {
            const double s = std::sin(2.0 * kPi * n / N);
            a1 += (std::tanh(g * A * s + bias) - tb) / (g * (1.0 - tb * tb)) * s;
        }
        a1 *= 2.0 / N;
        satTrim_ = a1 > 1e-9 ? A / a1 : 1.0;
    }
    satMix_.target = P(kSatMix) / 100.0;
    const int im = static_cast<int>(std::lround(P(kImageMode)));
    width_.target = im == kMonoImg ? 0.0 : P(kWidth) / 100.0;
    wideAmt_.target = im == kWideImg ? 0.5 : 0.0;
    center_.target = P(kCenter) / 100.0;
    centerBp_.c = bilinear(proto::bandPass(0.45), w(1000.0, fs_));
    outG_.target = dbToLin(P(kOutput));
}

// every kCtrl samples: dynamic cuts and their filters
void VpraEngine::control() {
    const int rm = static_cast<int>(std::lround(P(kResMode)));
    const double amt = P(kResAmount) / 100.0;
    if (rm == kDynamicRes) {
        // how far the band sits above (broadband - 12 dB), mapped over 12 dB to 0..1 of the full cut
        const double over = 10.0 * std::log10((resEnv_ + 1e-14) / (broadEnv_ + 1e-14)) + 12.0;
        resTarget_ = -18.0 * amt * std::clamp(over / 12.0, 0.0, 1.0);
    } else {
        resTarget_ = -18.0 * amt;
    }
    resCut_ += (resTarget_ - resCut_) * (resTarget_ < resCut_ ? atk_ : rel_);
    {
        hem::eqs::BandSpec s;
        s.shape = hem::eqs::kBell;
        s.f = P(kResFreq);
        s.q = rm == kNarrow ? P(kResQ) * 2.0 : rm == kBroad ? P(kResQ) * 0.5 : P(kResQ);
        s.g = resCut_;
        s.on = resCut_ < -0.01;
        const auto c = designOrOff(s, fs_);
        for (auto& e : eq_) e.set(6, c);
    }
    // DE-RESONATE: the most prominent detector (level over the mean of its neighbours 3..6 steps away)
    const int dm = static_cast<int>(std::lround(P(kDeresMode)));
    double target = 0.0;
    int best = -1;
    double bestP = 0.0;
    for (int k = 0; k < kDetN; ++k) {
        double sum = 0.0;
        int n = 0;
        for (int d = 3; d <= 6; ++d)
            for (int sgn : {-1, 1}) {
                const int j = k + sgn * d;
                if (j >= 0 && j < kDetN) { sum += detEnv_[static_cast<std::size_t>(j)]; ++n; }
            }
        const double pr = 10.0 * std::log10((detEnv_[static_cast<std::size_t>(k)] + 1e-14) / (sum / std::max(1, n) + 1e-14));
        prom_[static_cast<std::size_t>(k)] = pr;
        if (pr > bestP) { bestP = pr; best = k; }
    }
    if (dm != kDeresOff && best >= 0) {
        const double thr = dm == kAggressive ? 3.0 : 6.0, maxCut = dm == kAggressive ? 18.0 : 9.0;
        if (bestP > thr) {
            target = -std::min(maxCut, (bestP - thr) * 3.0) * P(kDeresAmount) / 100.0;
            deresF_ += (detHz_[static_cast<std::size_t>(best)] - deresF_) * 0.3;
        }
    }
    const double dAtk = dm == kAggressive ? atk_ * 2.0 : atk_;
    deresCut_ += (target - deresCut_) * (target < deresCut_ ? std::min(1.0, dAtk) : rel_);
    {
        hem::eqs::BandSpec s;
        s.shape = hem::eqs::kBell;
        s.f = deresF_;
        s.q = P(kDeresQ);
        s.g = deresCut_;
        s.on = deresCut_ < -0.01;
        const auto c = designOrOff(s, fs_);
        for (auto& e : eq_) e.set(7, c);
    }
    // presence history (~30 per second)
    if (++histCount_ >= static_cast<int>(fs_ / kCtrl / 30.0)) {
        histCount_ = 0;
        presHist_[static_cast<std::size_t>(histPos_)] = static_cast<float>(10.0 * std::log10((presEnv_ + 1e-14) / (bodyEnv_ + 1e-14)));
        histPos_ = (histPos_ + 1) % kHistN;
    }
}

void VpraEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool satOn = P(kSatDrive) > 0.0;
    const bool deres = std::lround(P(kDeresMode)) != kDeresOff;
    const bool resDyn = std::lround(P(kResMode)) == kDynamicRes && P(kResAmount) > 0.0;
    if (satOn && !satWasOn_) {
        for (auto& o : ovs_) o.reset();
        for (auto& wm : warm_) wm.reset();
    }
    satWasOn_ = satOn;
    for (int i = 0; i < frames; ++i) {
        const double il = in[0][i], ir = nch > 1 ? in[1][i] : in[0][i];
        pk_[0].push(static_cast<float>(il));
        pk_[1].push(static_cast<float>(ir));
        byp_[0].push(static_cast<float>(il));
        byp_[1].push(static_cast<float>(ir));
        if (bypass) {
            const float bl = byp_[0].tap(kLatency), br = byp_[1].tap(kLatency);
            out[0][i] = bl;
            if (nch > 1) out[1][i] = br;
            pk_[2].push(bl);
            pk_[3].push(br);
            an_.push(0.5f * (bl + br));
            continue;
        }
        // ---- EQ chain (low cut, tone, resonance, de-resonate)
        double l = eq_[0].tick(il, 8);
        double r = nch > 1 ? eq_[1].tick(ir, 8) : l;
        // ---- detectors (on the EQ output: they see what the cuts leave)
        const double mono = 0.5 * (l + r);
        broadEnv_ += (mono * mono - broadEnv_) * envK_;
        if (resDyn) {
            const double d = resDet_.tick(mono);
            resEnv_ += (d * d - resEnv_) * envK_;
        }
        if (deres)
            for (int k = 0; k < kDetN; ++k) {
                const double d = det_[static_cast<std::size_t>(k)].tick(mono);
                detEnv_[static_cast<std::size_t>(k)] += (d * d - detEnv_[static_cast<std::size_t>(k)]) * envK_;
            }
        {
            const double b = bodyBp_.tick(mono), p = presBp_.tick(mono), a = airHp_.tick(mono);
            bodyEnv_ += (b * b - bodyEnv_) * envK_;
            presEnv_ += (p * p - presEnv_) * envK_;
            airEnv_ += (a * a - airEnv_) * envK_;
        }
        if (++ctrl_ >= kCtrl) {
            ctrl_ = 0;
            control();
        }
        // ---- SATURATION (2x oversampled; the clean path waits the same 32 samples)
        satDry_[0].push(static_cast<float>(l));
        satDry_[1].push(static_cast<float>(r));
        const double dl = satDry_[0].tap(kLatency), dr = satDry_[1].tap(kLatency);
        const double mx = satMix_.next();
        if (satOn) {
            const double sl = ovs_[0].tick(l, [this](double u) { return warm_[0].tick(u); }) * satTrim_;
            const double sr = nch > 1 ? ovs_[1].tick(r, [this](double u) { return warm_[1].tick(u); }) * satTrim_ : sl;
            l = dl + (sl - dl) * mx;
            r = dr + (sr - dr) * mx;
        } else {
            l = dl;
            r = dr;
        }
        // ---- STEREO IMAGE
        double m = 0.5 * (l + r), s = 0.5 * (l - r);
        const double ce = center_.next();
        if (ce > 1e-6) s -= ce * centerBp_.tick(s);
        wideLine_.push(static_cast<float>(s));
        const double wa = wideAmt_.next();
        if (wa > 1e-6) s += wa * wideLine_.tap(wideTap_);
        s *= width_.next();
        const double g = outG_.next();
        l = (m + s) * g;
        r = (m - s) * g;
        if (nch == 1) l = m * g;
        out[0][i] = static_cast<float>(l);
        if (nch > 1) out[1][i] = static_cast<float>(r);
        pk_[2].push(static_cast<float>(l));
        pk_[3].push(static_cast<float>(nch > 1 ? r : l));
        an_.push(static_cast<float>(nch > 1 ? 0.5 * (l + r) : l));
    }
}

void VpraEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    for (int k = 0; k < 4; ++k) t.set(kTInL + k, pk_[static_cast<std::size_t>(k)].db());
    t.set(kTOutLevel, std::max(pk_[2].db(), pk_[3].db()));
    t.set(kTResCut, static_cast<float>(-resCut_));
    t.set(kTDeresF, static_cast<float>(deresF_));
    t.set(kTDeresCut, static_cast<float>(-deresCut_));
    t.set(kTPresence, static_cast<float>(10.0 * std::log10((presEnv_ + 1e-14) / (bodyEnv_ + 1e-14))));
    t.set(kTBodyDb, static_cast<float>(10.0 * std::log10(2.0 * bodyEnv_ + 1e-14)));
    t.set(kTPresDb, static_cast<float>(10.0 * std::log10(2.0 * presEnv_ + 1e-14)));
    t.set(kTAirDb, static_cast<float>(10.0 * std::log10(2.0 * airEnv_ + 1e-14)));
    for (int k = 0; k < kDetN; ++k) t.set(kTDet0 + k, static_cast<float>(prom_[static_cast<std::size_t>(k)]));
    for (int k = 0; k < kHistN; ++k) t.set(kTPresHist + k, presHist_[static_cast<std::size_t>((histPos_ + k) % kHistN)]);
    const int view = static_cast<int>(std::lround(P(kAnalyzerView)));
    an_.setSmoothing(view == kAvg ? 0.95 : 0.5);
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) {
        const float d = an_.db(i);
        peakSpec_[static_cast<std::size_t>(i)] = std::max(d, peakSpec_[static_cast<std::size_t>(i)] - 0.4f);
        t.set(kTSpec + i, view == kPeak ? peakSpec_[static_cast<std::size_t>(i)] : d);
    }
}

} // namespace hem::vpra
