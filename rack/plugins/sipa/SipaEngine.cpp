// HEM S.I.P.A - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "SipaEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::sipa {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
inline double w(double hz, double fs) { return 2.0 * kPi * std::clamp(hz, 5.0, 0.45 * fs) / fs; }
} // namespace

void SipaEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto* s : {&width_, &midG_, &sideG_, &outG_, &rot_, &focus_, &depth_, &harm_, &rotMix_}) s->setTime(20.0, fs);
    hl_.init();
    hr_.init();
    depthTap_ = static_cast<int>(0.012 * fs);
    depthLine_.prepare(depthTap_ + 4);
    envK_ = coefFor(50.0, fs);
    dynK_ = coefFor(150.0, fs);
    corr_.prepare(fs);
    for (auto& p : pk_) p.prepare(fs);
    midRms_.prepare(fs);
    sideRms_.prepare(fs);
    gon_.step = std::max(1, static_cast<int>(fs / 12000.0));
    dirty_ = true;
    configure();
    for (auto* s : {&width_, &midG_, &sideG_, &outG_, &rot_, &focus_, &depth_, &harm_, &rotMix_}) s->snap(s->target);
    reset();
}

void SipaEngine::reset() {
    hl_.reset();
    hr_.reset();
    monoBass_.reset();
    for (auto* b : {&focusBp_, &harmHp_, &sideHpf_, &sideLpf_, &airS_, &airM_}) b->reset();
    harmSat_.reset();
    depthLine_.reset();
    corr_.reset();
    sideEnv_ = midEnv_ = 0.0;
    dynG_ = 1.0;
}

void SipaEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    dirty_ = true;
}

void SipaEngine::configure() {
    dirty_ = false;
    const double wd = P(kWidth) / 100.0;
    width_.target = wd;
    // PAN LAW: dB per 100 % of width away from 100 %
    midG_.target = dbToLin(P(kPanLaw) * (wd - 1.0));
    // MID / SIDE BALANCE
    const double bal = P(kMsBalance) / 100.0;
    sideG_.target = bal < 0.0 ? 1.0 + bal : 1.0;
    midG_.target *= bal > 0.0 ? 1.0 - bal : 1.0;
    outG_.target = dbToLin(P(kOutput) + P(kOutTrim));
    rot_.target = P(kPhaseRotate) * kPi / 180.0;
    rotMix_.target = std::fabs(P(kPhaseRotate)) > 0.01 ? 1.0 : 0.0;
    focus_.target = P(kCenterFocus) / 100.0;
    depth_.target = P(kDepth) / 100.0 * 0.7;
    harm_.target = P(kHarmonicWidth) / 100.0;
    mbOn_ = P(kMonoBass) >= kMonoBassOff;
    if (mbOn_) monoBass_.set(P(kMonoBass), fs_);
    focusBp_.c = bilinear(proto::bandPass(0.45), w(1000.0, fs_));
    harmHp_.c = bilinear(proto::highPass(0.7071), w(1500.0, fs_));
    hpfOn_ = P(kHpfSide) > kHpfOff + 0.5;
    lpfOn_ = P(kLpfSide) < kLpfOff - 1.0;
    sideHpf_.c = bilinear(proto::highPass(0.7071), w(P(kHpfSide), fs_));
    sideLpf_.c = bilinear(proto::lowPass(0.7071), w(P(kLpfSide), fs_));
    airOn_ = P(kAir) > 0.0;
    airS_.c = bilinear(proto::highShelf(6.0 * P(kAir) / 100.0, 0.7071), w(10000.0, fs_));
    airM_.c = bilinear(proto::highShelf(3.0 * P(kAir) / 100.0, 0.7071), w(10000.0, fs_));
}

void SipaEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const int phase = static_cast<int>(std::lround(P(kPhaseMode)));
    const int mode = static_cast<int>(std::lround(P(kStereoMode)));
    const bool monoCheck = P(kMonoCheck) > 0.5;
    const double dyn = P(kDynWidth) / 100.0;
    for (int i = 0; i < frames; ++i) {
        const double il = in[0][i], ir = nch > 1 ? in[1][i] : in[0][i];
        pk_[0].push(static_cast<float>(il));
        pk_[1].push(static_cast<float>(ir));
        if (bypass) {
            out[0][i] = in[0][i];
            if (nch > 1) out[1][i] = in[1][i];
            pk_[2].push(in[0][i]);
            pk_[3].push(static_cast<float>(ir));
            corr_.push(il, ir);
            gon_.push(il, ir);
            continue;
        }
        double l = il, r = ir;
        // ---- PHASE CONTROL
        if (phase == kInvertL) l = -l;
        else if (phase == kInvertR) r = -r;
        else if (phase == kSwap) std::swap(l, r);
        // ---- PHASE ROTATE (the network runs whenever it is engaged or fading)
        const double rm = rotMix_.next(), th = rot_.next();
        if (rm > 1e-6) {
            double lre, lim, rre, rim;
            hl_.tick(l, lre, lim);
            hr_.tick(r, rre, rim);
            const double nr = std::cos(th) * rre - std::sin(th) * rim;
            l = l + (lre - l) * rm;
            r = r + (nr - r) * rm;
        }
        // ---- M / S
        double m = 0.5 * (l + r), s = 0.5 * (l - r);
        // side filters, mono bass
        if (hpfOn_) s = sideHpf_.tick(s);
        if (lpfOn_) s = sideLpf_.tick(s);
        if (mbOn_) s = monoBass_.tick(s);
        // CENTER FOCUS
        const double fc = focus_.next();
        if (fc > 1e-6 || focus_.y > 1e-6) s -= fc * focusBp_.tick(s);
        // HARMONIC WIDTH: the distortion part of the mid's top end, into the side
        const double hw = harm_.next();
        if (hw > 1e-6) {
            const double hp = harmHp_.tick(m);
            const double d = harmSat_.tick(4.0 * hp) / 4.0 - hp;
            s += hw * 2.0 * d;
        }
        // DYNAMIC WIDTH
        sideEnv_ += (s * s - sideEnv_) * envK_;
        midEnv_ += (m * m - midEnv_) * envK_;
        if (dyn > 0.0) {
            double tgt = 1.0;
            if (midEnv_ > 1e-12 && sideEnv_ > 1e-14) {
                const double ratioDb = 10.0 * std::log10(sideEnv_ / midEnv_);
                tgt = dbToLin(std::clamp((-10.0 - ratioDb) * dyn, -6.0 * dyn, 6.0 * dyn));
            }
            dynG_ += (tgt - dynG_) * dynK_;
            s *= dynG_;
        } else {
            dynG_ = 1.0;
        }
        // DEPTH: side echo
        depthLine_.push(static_cast<float>(s));
        const double dp = depth_.next();
        if (dp > 1e-6) s += dp * depthLine_.tap(depthTap_);
        // WIDTH, AIR, PAN LAW, M/S BALANCE
        s *= width_.next();
        if (airOn_) { s = airS_.tick(s); m = airM_.tick(m); }
        m *= midG_.next();
        s *= sideG_.next();
        midRms_.push(m);
        sideRms_.push(s);
        // ---- STEREO MODES
        double ol, orr;
        switch (mode) {
        case kMidSide: ol = m; orr = s; break;
        case kSideOnly: ol = s; orr = -s; break;
        case kMonoMode: ol = orr = m; break;
        default: ol = m + s; orr = m - s; break;
        }
        if (monoCheck) ol = orr = 0.5 * (ol + orr);
        const double g = outG_.next();
        ol *= g;
        orr *= g;
        if (nch == 1) ol = 0.5 * (ol + orr);
        out[0][i] = static_cast<float>(ol);
        if (nch > 1) out[1][i] = static_cast<float>(orr);
        pk_[2].push(static_cast<float>(ol));
        pk_[3].push(static_cast<float>(nch > 1 ? orr : ol));
        corr_.push(ol, nch > 1 ? orr : ol);
        gon_.push(ol, nch > 1 ? orr : ol);
    }
}

void SipaEngine::publish(hem::rack::Telemetry& t) {
    for (int k = 0; k < 4; ++k) t.set(kTInPkL + k, pk_[static_cast<std::size_t>(k)].db());
    const double c = corr_.value();
    t.set(kTCorr, static_cast<float>(c));
    t.set(kTPhaseDeg, static_cast<float>(std::acos(std::clamp(c, -1.0, 1.0)) * 180.0 / kPi));
    t.set(kTWidthNow, static_cast<float>(P(kWidth) * dynG_));
    t.set(kTSideDb, static_cast<float>(sideRms_.db()));
    t.set(kTMidDb, static_cast<float>(midRms_.db()));
    for (int k = 0; k < kGonN; ++k) {
        const std::size_t s = static_cast<std::size_t>((gon_.pos + k) % kGonN);
        t.set(kTGonL + k, gon_.l[s]);
        t.set(kTGonR + k, gon_.r[s]);
    }
}

} // namespace hem::sipa
