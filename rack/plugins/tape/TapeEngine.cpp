// HEM Tape Saturator - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "TapeEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::tape {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
// Langevin function and its derivative (series near 0 to stay exact)
inline double langevin(double x) {
    if (std::fabs(x) < 1e-3) return x / 3.0;
    return 1.0 / std::tanh(x) - 1.0 / x;
}
inline double langevinD(double x) {
    if (std::fabs(x) < 1e-3) return 1.0 / 3.0 - x * x / 15.0;
    const double s = std::sinh(x);
    return 1.0 / (x * x) - 1.0 / (s * s);
}
// tape stock: pinning (loop width), reversible fraction, mean-field coupling, headroom (dB less field per input)
struct Stock { double k, c, alpha, headroomDb; };
constexpr Stock kStocks[3] = {
    {0.42, 0.12, 0.10, 0.0},   // A 456: classic, wide loop, saturates early and warm
    {0.30, 0.20, 0.08, 4.0},   // GP9: high output, 4 dB more headroom, tighter loop
    {0.58, 0.08, 0.12, -5.0},  // QTR: quarter-track consumer stock, 5 dB less headroom, wide loop
};
constexpr double kFormulaDb[3] = {-4.0, 0.0, 4.0}; // CLEAN / WARM / THICK: how hard the formula hits the tape
inline double fieldScale(double drive, int type, int formula) {
    const double db = (drive - 50.0) * 0.36 + kFormulaDb[formula] - kStocks[type].headroomDb;
    return 2.0 * std::pow(10.0, db / 20.0);
}
} // namespace

double Hysteresis::slope(double h, double mm, double delta) const {
    const double q = h + alpha * mm;
    const double man = langevin(q), dman = langevinD(q);
    const double diff = man - mm;
    double a = 0.0;
    if (delta * diff > 0.0) { // irreversible part only moves towards the anhysteretic curve
        double den = delta * k - alpha * diff;
        if (std::fabs(den) < 1e-4) den = delta * 1e-4;
        a = diff / den / (1.0 + c);
    }
    const double b = c / (1.0 + c) * dman;
    return (a + b) / std::max(1e-3, 1.0 - alpha * b);
}

double Hysteresis::step(double h) {
    const double dh = h - hPrev;
    if (dh != 0.0) {
        const double delta = dh > 0.0 ? 1.0 : -1.0;
        const double k1 = slope(hPrev, m, delta);
        const double k2 = slope(hPrev + 0.5 * dh, m + 0.5 * dh * k1, delta);
        m += dh * k2;
        if (!std::isfinite(m)) m = 0.0;
        m = std::clamp(m, -1.0, 1.0);
    }
    hPrev = h;
    return m;
}

double tapeMag(Hysteresis& j, double h, double hyst) {
    const double m = j.step(h);
    return hyst * m + (1.0 - hyst) * langevin(h);
}

double tapeGain(double k, double c, double alpha, double hyst, double hScale) {
    // a -18 dBFS sine, 64 points a cycle (the model is rate independent), 4 cycles: measure the fundamental of the
    // last two (the first ones climb the initial magnetisation curve)
    Hysteresis j;
    j.k = k;
    j.c = c;
    j.alpha = alpha;
    const double a = std::pow(10.0, -18.0 / 20.0);
    const int N = 64;
    double re = 0.0, im = 0.0;
    for (int n = 0; n < 4 * N; ++n) {
        const double ph = 2.0 * kPi * n / N;
        const double y = tapeMag(j, hScale * a * std::sin(ph), hyst);
        if (n >= 2 * N) {
            re += y * std::sin(ph);
            im += y * std::cos(ph);
        }
    }
    const double amp = 2.0 * std::sqrt(re * re + im * im) / (2 * N);
    return std::max(1e-6, amp / a);
}

void TapeEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& o : os_) o.setFactorLog2(1);
    baseD_ = static_cast<int>(std::ceil(0.002 * fs)); // wow & flutter swing around a 2 ms tape path
    latency_ = os_[0].latency() + baseD_;
    wlen_ = baseD_ * 2 + 8;
    dlen_ = latency_ + 4;
    for (int c = 0; c < 2; ++c) {
        wbuf_[c].assign(static_cast<std::size_t>(wlen_), 0.0);
        dbuf_[c].assign(static_cast<std::size_t>(dlen_), 0.0);
    }
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    vuCoef_ = coefFor(300.0, fs);
    envCoef_ = coefFor(150.0, fs);
    dcR_ = std::exp(-2.0 * kPi * 3.0 / fs);
    driftCoef_ = 1.0 - std::exp(-2.0 * kPi * 1.2 / fs);
    dirty_ = true;
    configure();
    reset();
}

void TapeEngine::reset() {
    for (auto& j : ja_) j.reset();
    for (auto& o : os_) o.reset();
    for (auto& ch : f_)
        for (auto& b : ch) b.reset();
    dcX_ = {0.0, 0.0};
    dcY_ = {0.0, 0.0};
    for (int c = 0; c < 2; ++c) {
        std::fill(wbuf_[c].begin(), wbuf_[c].end(), 0.0);
        std::fill(dbuf_[c].begin(), dbuf_[c].end(), 0.0);
    }
    wpos_ = dpos_ = 0;
    phW_ = phF_ = drift_ = driftT_ = 0.0;
    driftCount_ = 0;
    inMs_ = outMs_ = envIn_ = envOut_ = envSat_ = 0.0;
    activeLeft_ = 0;
}

void TapeEngine::setParam(int i, double v) {
    switch (i) {
    case kDrive: drive_ = v; break;
    case kBias: bias_ = v; break;
    case kOutput: outDb_ = v; break;
    case kMix: mix_ = v / 100.0; break;
    case kTapeType: type_ = std::clamp(static_cast<int>(std::lround(v)), 0, 2); break;
    case kSpeed: speed_ = std::clamp(static_cast<int>(std::lround(v)), 0, 1); break;
    case kFormula: formula_ = std::clamp(static_cast<int>(std::lround(v)), 0, 2); break;
    case kHfRolloff: hfHz_ = v; break;
    case kWow: wow_ = v / 100.0; break;
    case kTapeIn: tapeIn_ = v >= 0.5; break;
    default: return;
    }
    dirty_ = true;
}

void TapeEngine::configure() {
    const Stock& s = kStocks[type_];
    // BIAS: under-bias (-) = narrower reversible share + wider loop (grittier, brighter); over-bias (+) = cleaner and duller
    const double c = std::clamp(s.c * std::pow(2.0, bias_ / 8.0), 0.01, 0.9);
    const double k = std::clamp(s.k * std::pow(2.0, -bias_ / 12.0), 0.05, 2.0);
    for (auto& j : ja_) {
        j.k = k;
        j.c = c;
        j.alpha = s.alpha;
    }
    // BIAS also sets how much of the raw hysteresis loop survives: 25 % at 0, 70 % fully under-biased, 5 % over-biased
    hyst_ = bias_ <= 0.0 ? 0.25 + (0.70 - 0.25) * (-bias_ / 12.0) : 0.25 - (0.25 - 0.05) * (bias_ / 12.0);
    hScale_ = fieldScale(drive_, type_, formula_);
    norm_ = 1.0 / tapeGain(k, c, s.alpha, hyst_, hScale_);
    outG_ = dbToLin(outDb_);
    const double w = 2.0 * kPi / fs_;
    const bool fast = speed_ == kIps15;
    // record pre-emphasis / playback de-emphasis (NAB-style: the highs hit the tape harder, so they saturate first)
    const double emDb = fast ? 5.0 : 8.0, emHz = fast ? 4000.0 : 2500.0;
    const Coefs pre = bilinear(proto::highShelf(emDb, 0.707), w * emHz), de = bilinear(proto::highShelf(-emDb, 0.707), w * emHz);
    const Coefs biasSh = bilinear(proto::highShelf(-0.35 * bias_, 0.707), w * 8000.0);
    const Coefs bump = bilinear(proto::peak(fast ? 2.2 : 3.0, fast ? 1.4 : 1.2), w * (fast ? 52.0 : 32.0));
    const Coefs dip = bilinear(proto::peak(fast ? -1.0 : -1.2, 1.4), w * (fast ? 105.0 : 70.0));
    const Coefs lf = bilinear(proto::highPass(0.707), w * (fast ? 15.0 : 10.0));
    // playback gap loss: 15 IPS is flat to 20 kHz, 7.5 IPS rolls off from about 12 kHz
    gapOn_ = !fast;
    const Coefs gap = bilinear(proto::lowPass(0.6), w * std::min(12000.0, 0.45 * fs_));
    rollOn_ = hfHz_ < 19999.0; // the knob's top (20K) = open
    const Coefs roll = bilinear(proto::lowPass(0.70710678118654752), w * std::min(hfHz_, 0.45 * fs_));
    Coefs f1 = bilinear(proto::peak(0.0, 1.0), w * 1000.0), f2 = f1;
    if (formula_ == kWarm) {
        f1 = bilinear(proto::lowShelf(1.2, 0.707), w * 180.0);
        f2 = bilinear(proto::highShelf(-1.0, 0.707), w * 9000.0);
    } else if (formula_ == kThick) {
        f1 = bilinear(proto::peak(2.5, 0.8), w * 120.0);
        f2 = bilinear(proto::highShelf(-2.0, 0.707), w * 7000.0);
    }
    for (auto& ch : f_) {
        ch[kPre].c = pre;
        ch[kDe].c = de;
        ch[kBiasSh].c = biasSh;
        ch[kBump].c = bump;
        ch[kDip].c = dip;
        ch[kLfCut].c = lf;
        ch[kGap].c = gap;
        ch[kRoll].c = roll;
        ch[kForm1].c = f1;
        ch[kForm2].c = f2;
    }
    dirty_ = false;
}

double TapeEngine::readHermite(int ch, double d) const {
    const int i = static_cast<int>(d);
    const double t = d - i;
    const auto& b = wbuf_[ch];
    auto at = [&](int k) {
        int p = wpos_ - 1 - k;
        while (p < 0) p += wlen_;
        return b[static_cast<std::size_t>(p)];
    };
    const double x0 = at(i), x1 = at(i + 1);
    if (t == 0.0) return x0;
    const double xm = at(i - 1), x2 = at(i + 2);
    // 4-point Hermite between x0 (delay i) and x1 (delay i + 1)
    const double c1 = 0.5 * (x1 - xm), c2 = xm - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm) + 1.5 * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}

void TapeEngine::process(const float* const* in, float* const* out, int channels, int frames, const float*const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const double wowDepth = wow_ * 0.0008 * fs_;          // up to 0.8 ms of slow wow
    const double flutDepth = wow_ * 0.000035 * fs_;       // up to 35 us of 6.5 Hz flutter
    const double dW = 2.0 * kPi * 0.55 / fs_, dF = 2.0 * kPi * 6.5 / fs_;
    for (int i = 0; i < frames; ++i) {
        // modulation (shared by both channels: one tape)
        double d = baseD_;
        if (wow_ > 0.0) {
            if (--driftCount_ <= 0) { // new random drift target ~ every 0.4 s
                rng_ = rng_ * 1664525u + 1013904223u;
                driftT_ = (static_cast<double>(rng_ >> 8) / 16777216.0) * 2.0 - 1.0;
                driftCount_ = static_cast<int>(0.4 * fs_);
            }
            drift_ += (driftT_ - drift_) * driftCoef_;
            phW_ += dW;
            phF_ += dF;
            if (phW_ > 2.0 * kPi) phW_ -= 2.0 * kPi;
            if (phF_ > 2.0 * kPi) phF_ -= 2.0 * kPi;
            d += wowDepth * (0.7 * std::sin(phW_) + 0.3 * drift_) + flutDepth * std::sin(phF_);
        }
        double xin[2] = {in[0][i], nch > 1 ? in[1][i] : in[0][i]};
        double y[2];
        bool loud = false;
        for (int c = 0; c < nch; ++c) {
            const double x = xin[c];
            inM_[static_cast<std::size_t>(c)].push(static_cast<float>(x));
            loud = loud || std::fabs(x) > 1e-4;
            // dry, aligned with the tape path's latency
            auto& db = dbuf_[c];
            db[static_cast<std::size_t>(dpos_)] = x;
            int rp = dpos_ - latency_;
            if (rp < 0) rp += dlen_;
            const double dry = db[static_cast<std::size_t>(rp)];
            if (tapeIn_) {
                auto& F = f_[static_cast<std::size_t>(c)];
                double v = F[kPre].tick(x);
                auto& j = ja_[static_cast<std::size_t>(c)];
                const double hs = hScale_, hy = hyst_;
                const double pe = v;
                v = os_[static_cast<std::size_t>(c)].tick(v, [&j, hs, hy](double s) { return tapeMag(j, hs * s, hy); }) * norm_;
                if (c == 0) { // TAPE HIT readout: how far the tape squeezes the (pre-emphasised) signal
                    envIn_ += (std::fabs(pe) - envIn_) * envCoef_;
                    envOut_ += (std::fabs(v) - envOut_) * envCoef_;
                }
                // DC blocker (asymmetric magnetisation after loud passages)
                const double dc = v - dcX_[c] + dcR_ * dcY_[c];
                dcX_[c] = v;
                dcY_[c] = dc;
                v = F[kDe].tick(dc);
                v = F[kBiasSh].tick(v);
                v = F[kBump].tick(v);
                v = F[kDip].tick(v);
                v = F[kLfCut].tick(v);
                if (gapOn_) v = F[kGap].tick(v);
                if (rollOn_) v = F[kRoll].tick(v);
                v = F[kForm1].tick(v);
                v = F[kForm2].tick(v);
                // the tape path: oversampler latency is already in v; the 2 ms tape delay (with wow) comes next
                wbuf_[c][static_cast<std::size_t>(wpos_)] = v; // read back below, once the write pointer has moved
                y[c] = v;
            } else {
                y[c] = dry;
            }
            xin[c] = dry; // keep the aligned dry for the mix
        }
        if (nch == 1) xin[1] = xin[0];
        // advance the tape delay and read it
        if (tapeIn_) {
            wpos_ = wpos_ + 1 >= wlen_ ? 0 : wpos_ + 1;
            for (int c = 0; c < nch; ++c) y[c] = readHermite(c, d); // delay 0 = the sample just written
        }
        dpos_ = dpos_ + 1 >= dlen_ ? 0 : dpos_ + 1;
        for (int c = 0; c < nch; ++c) {
            double o = tapeIn_ ? xin[c] + mix_ * (y[c] - xin[c]) : xin[c];
            o *= outG_;
            out[c][i] = static_cast<float>(o);
            outM_[static_cast<std::size_t>(c)].push(static_cast<float>(o));
        }
        const double mi = 0.5 * (in[0][i] + (nch > 1 ? in[1][i] : in[0][i]));
        const double mo = 0.5 * (out[0][i] + out[nch > 1 ? 1 : 0][i]);
        inMs_ += (mi * mi - inMs_) * vuCoef_;
        outMs_ += (mo * mo - outMs_) * vuCoef_;
        if (loud) activeLeft_ = static_cast<int>(0.5 * fs_);
    }
    if (activeLeft_ > 0 && tapeIn_) {
        reel_ += 360.0 * (speed_ == kIps15 ? 0.9 : 0.45) * frames / fs_;
        if (reel_ >= 360.0) reel_ -= 360.0;
    }
    activeLeft_ = std::max(0, activeLeft_ - frames);
    envSat_ = envIn_ > 1e-5 && tapeIn_ ? std::max(0.0, 20.0 * std::log10(envIn_ / std::max(envOut_, 1e-9))) : 0.0;
}

void TapeEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHold, std::max(inM_[0].holdDb(), inM_[1].holdDb()));
    t.set(kTOutHold, std::max(outM_[0].holdDb(), outM_[1].holdDb()));
    t.set(kTInVu, static_cast<float>(10.0 * std::log10(2.0 * inMs_ + 1e-14) + 18.0));
    t.set(kTOutVu, static_cast<float>(10.0 * std::log10(2.0 * outMs_ + 1e-14) + 18.0));
    t.set(kTReel, static_cast<float>(reel_));
    t.set(kTSat, static_cast<float>(envSat_));
    t.set(kTRunning, activeLeft_ > 0 && tapeIn_ ? 1.0f : 0.0f);
}

} // namespace hem::tape
