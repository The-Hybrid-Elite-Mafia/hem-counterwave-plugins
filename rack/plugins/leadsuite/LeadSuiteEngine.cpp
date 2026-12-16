// HEM LeadSuite - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "LeadSuiteEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::lead {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kGateFloorDb = -80.0, kGateHyst = 4.0;
constexpr double kSoftKneeDb = 8.0;
} // namespace

void LeadSuiteEngine::prepare(double fs, int, int) {
    fs_ = fs;
    comp_.fs = fs;
    inG_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    for (auto& w : warm_) w.prepare(2.0 * fs); // the saturation runs at 2x
    for (auto& o : ovs_) o.setFactorLog2(1);
    for (auto& d : satDry_) d.prepare(kLatency + 2);
    for (auto& d : byp_) d.prepare(kLatency + 2);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    an_.prepare(fs);
    gFall_ = std::exp(-1.0 / (0.005 * fs));
    dsEnvC_ = coefFor(2.0, fs);
    dsAtt_ = coefFor(1.0, fs);
    dsRel_ = coefFor(60.0, fs);
    dirty_ = true;
    configure();
    inG_.snap(dbToLin(P(kInput)));
    outG_.snap(dbToLin(P(kOutput)));
    reset();
}

void LeadSuiteEngine::reset() {
    comp_.reset();
    for (auto& e : eq_) e.reset();
    for (auto& b : dsHp_) b.reset();
    for (auto& s : dsShelf_) { s.set(0, hem::eqs::BandCoefs{}); s.reset(); }
    for (auto& w : warm_) w.reset();
    for (auto& c : cubic_) c.reset();
    for (auto& b : tapeLp_) b.reset();
    for (auto& o : ovs_) o.reset();
    for (auto& d : satDry_) d.reset();
    for (auto& d : byp_) d.reset();
    dsCut_ = dsShownCut_ = 0.0;
    dsCount_ = 0;
    gateEnv_ = 0.0;
    gateGain_ = P(kGateThr) <= kGateOff + 0.01 ? 1.0 : 0.0;
    gateOpen_ = false;
    gateHold_ = 0;
    dsEnv_ = 0.0;
}

void LeadSuiteEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    if (i == kInput) inG_.target = dbToLin(v);
    else if (i == kOutput) outG_.target = dbToLin(v);
    dirty_ = true;
}

void LeadSuiteEngine::configure() {
    dirty_ = false;
    gAtt_ = coefFor(P(kGateAttack), fs_);
    gRel_ = coefFor(P(kGateRelease), fs_);
    comp_.model = CompModel::Vca;
    comp_.thrDb = P(kCompThr);
    comp_.ratio = P(kCompRatio);
    comp_.kneeDb = std::lround(P(kCompKnee)) == kSoft ? kSoftKneeDb : 0.0;
    comp_.attackMs = P(kCompAttack);
    comp_.releaseMs = P(kCompRelease);
    comp_.configure();
    for (int b = 0; b < kBands; ++b) {
        hem::eqs::BandSpec s;
        s.shape = b == 0 ? hem::eqs::kLowShelf : b == kBands - 1 ? hem::eqs::kHighShelf : hem::eqs::kBell;
        s.f = P(bandFreq(b));
        s.g = P(bandOn(b)) > 0.5 ? P(bandGain(b)) : 0.0;
        s.q = P(bandQ(b));
        s.order = 2;
        // a shelf at 0 dB is a straight wire: skip it like the bells
        hem::eqs::BandCoefs c = std::fabs(s.g) < 1e-9 ? hem::eqs::BandCoefs{} : hem::eqs::design(s, fs_);
        for (auto& e : eq_) e.set(b, c);
    }
    const Coefs hp = bilinear(proto::highPass(0.7071), 2.0 * kPi * P(kDsFreq) / fs_);
    for (auto& b : dsHp_) b.c = hp;
    satG_ = dbToLin(24.0 * P(kSatDrive) / 100.0);
    const int mode = static_cast<int>(std::lround(P(kSatMode)));
    for (auto& w : warm_) {
        w.drive = satG_;
        w.bias = mode == kTube ? 0.3 : mode == kAnalog ? 0.12 : 0.0;
    }
    // output trim: the static curve's fundamental for a -12 dBFS peak sine (64-point Fourier probe), so DRIVE adds
    // harmonics and density without the level dropping away
    satTrim_ = 1.0;
    if (P(kSatDrive) > 0.0) {
        constexpr double A = 0.25;
        constexpr int N = 64;
        const double b = mode == kTube ? 0.3 : mode == kAnalog ? 0.12 : 0.0, tb = std::tanh(b);
        double a1 = 0.0;
        for (int n = 0; n < N; ++n) {
            const double s = std::sin(2.0 * kPi * n / N), x = A * s;
            const double y = mode == kSolid ? AdaaCubic::f(satG_ * x) / satG_ : (std::tanh(satG_ * x + b) - tb) / (satG_ * (1.0 - tb * tb));
            a1 += y * s;
        }
        a1 *= 2.0 / N;
        satTrim_ = a1 > 1e-9 ? A / a1 : 1.0;
    }
    // TAPE: the top end softens as it is driven (20 kHz at 0 % .. 9 kHz at 100 %)
    const double lpHz = 20000.0 * std::pow(9000.0 / 20000.0, P(kSatDrive) / 100.0);
    const Coefs lp = onePole(false, 2.0 * kPi * lpHz / (2.0 * fs_));
    for (auto& b : tapeLp_) b.c = lp;
}

double LeadSuiteEngine::saturate(int ch, double x) {
    const std::size_t c = static_cast<std::size_t>(ch);
    if (P(kSatDrive) <= 0.0) return x;
    const int mode = static_cast<int>(std::lround(P(kSatMode)));
    double y;
    switch (mode) {
    case kSolid: {
        // cubic knee: unity small-signal gain, ceiling 2/3 of the drive-scaled input; DC from asymmetry: none
        y = cubic_[c].tick(satG_ * x) / satG_;
        break;
    }
    case kTape: {
        y = tapeLp_[c].tick(warm_[c].tick(x));
        break;
    }
    default: // TUBE, ANALOG: biased tanh (Warmth removes the DC itself)
        y = warm_[c].tick(x);
        break;
    }
    return y * satTrim_;
}

void LeadSuiteEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool gateOn = P(kGateThr) > kGateOff + 0.01;
    const double gThr = P(kGateThr);
    const int holdLen = static_cast<int>(P(kGateHold) * 0.001 * fs_);
    const double floorLin = dbToLin(kGateFloorDb);
    const double amount = P(kDsAmount) / 100.0;
    const double dsThr = -6.0 - 36.0 * amount, dsMax = 20.0 * amount;
    const bool satOn = P(kSatDrive) > 0.0;
    for (int i = 0; i < frames; ++i) {
        const double xl0 = in[0][i], xr0 = nch > 1 ? in[1][i] : xl0;
        inM_[0].push(static_cast<float>(xl0));
        inM_[1].push(static_cast<float>(xr0));
        byp_[0].push(static_cast<float>(xl0));
        byp_[1].push(static_cast<float>(xr0));
        if (bypass) {
            const float bl = byp_[0].tap(kLatency), br = byp_[1].tap(kLatency);
            out[0][i] = bl;
            if (nch > 1) out[1][i] = br;
            outM_[0].push(bl);
            outM_[1].push(br);
            an_.push(0.5f * (bl + br));
            continue;
        }
        const double ig = inG_.next();
        double l = xl0 * ig, r = xr0 * ig;
        // ---- GATE
        const double a = std::max(std::fabs(l), std::fabs(r));
        gateEnv_ = std::max(a, gateEnv_ * gFall_);
        if (gateOn) {
            const double lvl = linToDb(gateEnv_);
            if (lvl > gThr) { gateOpen_ = true; gateHold_ = holdLen; }
            else if (lvl < gThr - kGateHyst) {
                if (gateHold_ > 0) --gateHold_;
                else gateOpen_ = false;
            }
            const double target = gateOpen_ ? 1.0 : floorLin;
            gateGain_ += (target - gateGain_) * (target > gateGain_ ? gAtt_ : gRel_);
        } else {
            gateGain_ = 1.0;
        }
        l *= gateGain_;
        r *= gateGain_;
        // ---- COMPRESSOR (stereo-linked)
        const double gr = comp_.tick(std::max(std::fabs(l), std::fabs(r)));
        const double cg = dbToLin(-gr);
        l *= cg;
        r *= cg;
        // ---- EQ
        l = eq_[0].tick(l, kBands);
        if (nch > 1) r = eq_[1].tick(r, kBands);
        else r = l;
        // ---- DE-ESSER
        if (amount > 0.0) {
            const double hl = dsHp_[0].tick(l), hr = nch > 1 ? dsHp_[1].tick(r) : hl;
            const double hp = std::max(hl * hl, hr * hr);
            dsEnv_ += (hp - dsEnv_) * dsEnvC_;
            const double lvl = 10.0 * std::log10(std::max(2.0 * dsEnv_, 1e-18));
            const double want = std::clamp((lvl - dsThr) * 0.75, 0.0, dsMax);
            dsCut_ += (want - dsCut_) * (want > dsCut_ ? dsAtt_ : dsRel_);
            if (++dsCount_ >= 16) {
                dsCount_ = 0;
                if (std::fabs(dsCut_ - dsShownCut_) > 0.05) {
                    dsShownCut_ = dsCut_;
                    hem::eqs::BandSpec sp;
                    sp.shape = hem::eqs::kHighShelf;
                    sp.f = P(kDsFreq) * 0.8;
                    sp.g = -dsShownCut_;
                    sp.q = 0.7071;
                    sp.order = 2;
                    const hem::eqs::BandCoefs bc = dsShownCut_ < 0.05 ? hem::eqs::BandCoefs{} : hem::eqs::design(sp, fs_);
                    for (auto& sh : dsShelf_) sh.set(0, bc);
                }
            }
            l = dsShelf_[0].tick(l, 1);
            r = nch > 1 ? dsShelf_[1].tick(r, 1) : l;
        } else if (dsShownCut_ != 0.0) {
            dsCut_ = dsShownCut_ = 0.0;
            for (auto& sh : dsShelf_) { sh.set(0, hem::eqs::BandCoefs{}); sh.reset(); }
        }
        // ---- SATURATION (2x oversampled; the clean path is delayed by the same 32 samples)
        satDry_[0].push(static_cast<float>(l));
        satDry_[1].push(static_cast<float>(r));
        if (satOn && !satWasOn_) {
            for (auto& o : ovs_) o.reset();
            for (auto& w : warm_) w.reset();
            for (auto& cb : cubic_) cb.reset();
            for (auto& lp : tapeLp_) lp.reset();
        }
        satWasOn_ = satOn;
        if (satOn) {
            const double dl = satDry_[0].tap(kLatency);
            const double sl = ovs_[0].tick(l, [this](double u) { return saturate(0, u); });
            satPk_ = std::max(satPk_, std::fabs(sl - dl));
            l = sl;
            r = nch > 1 ? ovs_[1].tick(r, [this](double u) { return saturate(1, u); }) : l;
        } else {
            l = satDry_[0].tap(kLatency);
            r = nch > 1 ? satDry_[1].tap(kLatency) : l;
        }
        // ---- OUTPUT
        const double og = outG_.next();
        l *= og;
        r *= og;
        out[0][i] = static_cast<float>(l);
        if (nch > 1) out[1][i] = static_cast<float>(r);
        outM_[0].push(static_cast<float>(l));
        outM_[1].push(static_cast<float>(r));
        an_.push(static_cast<float>(0.5 * (l + r)));
    }
    gateDb_ = linToDb(gateGain_);
    dsDb_ = -dsCut_;
}

void LeadSuiteEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTGr, static_cast<float>(comp_.gr));
    t.set(kTGate, static_cast<float>(gateDb_));
    t.set(kTDs, static_cast<float>(-dsDb_));
    t.set(kTSat, static_cast<float>(linToDb(satPk_)));
    satPk_ *= 0.7;
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
}

} // namespace hem::lead
