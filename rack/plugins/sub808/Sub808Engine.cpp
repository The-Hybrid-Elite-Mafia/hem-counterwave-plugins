// HEM Sub-Bass & 808 Architect - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "Sub808Engine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::sub808 {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kHops[4] = {256, 128, 64, 32}; // tracker hop (decimated samples) per PROCESS QUALITY
constexpr double kCeil = 0.966;      // SOFT CLIP ceiling: -0.3 dBFS
constexpr double kKnee = 0.708 * kCeil;
constexpr double kHardCeil = 0.912;  // HARD CLIP ceiling: -0.8 dBFS (a hard-clipped edge overshoots ~9 % after the
                                     // down-sampler; this keeps it under 0 dBFS without a second, aliasing clip)
constexpr double kButterQ = 0.70710678118654752;
constexpr double kQ4a = 0.54119610014619698, kQ4b = 1.3065629648763766; // 4th-order Butterworth sections
inline Coefs lp(double fc, double rate, double Q) { return bilinear(proto::lowPass(Q), 2.0 * kPi * fc / rate); }
inline Coefs hp(double fc, double rate, double Q) { return bilinear(proto::highPass(Q), 2.0 * kPi * fc / rate); }
// second-order allpass = LR4 low-pass + LR4 high-pass (same poles as the Butterworth sections)
inline Coefs ap2(double fc, double rate) { return bilinear(Proto{1, -1 / kButterQ, 1, 1, 1 / kButterQ, 1}, 2.0 * kPi * fc / rate); }
inline double attackCoef(double ms, double rate) { return coefFor(ms, rate); }
inline double env(double e, double x, double a, double r) { return e + (x - e) * (x > e ? a : r); }
inline double db(double x) { return 20.0 * std::log10(std::max(x, 1e-9)); }
} // namespace

// the four drive curves (input already multiplied by the drive gain)
double Sub808Engine::curveStatic(int character, double x) {
    switch (character) {
    case kAnalogWeight: return std::tanh(x + 0.3) - std::tanh(0.3);                 // asymmetric: even harmonics
    case kChestPunch: return x / std::pow(1.0 + std::pow(std::fabs(x), 2.5), 0.4); // harder knee
    default: return std::tanh(x);
    }
}

inline double Sub808Engine::curve(Ch& c, double x) {
    const bool adaa = quality_ != kEco;
    switch (character_) {
    case kAnalogWeight: return (adaa ? c.sat.tick(x + 0.3) : std::tanh(x + 0.3)) - std::tanh(0.3);
    case kChestPunch: return curveStatic(kChestPunch, x);
    default: return adaa ? c.sat.tick(x) : std::tanh(x);
    }
}

void Sub808Engine::prepare(double fs, int maxBlock, int channels) {
    fs_ = fs;
    maxBlock_ = maxBlock;
    channels_ = std::clamp(channels, 1, 2);
    D_ = std::max(1, static_cast<int>(std::lround(fs / 6000.0)));
    fd_ = fs / D_;
    dIn_.assign(kRing, 0.0f);
    dOut_.assign(kRing, 0.0f);
    yinBuf_.assign(kRing, 0.0);
    yinD_.assign(kRing, 0.0);
    pitchHist_.assign(kPitchPoints, 0.0f);
    fft_.prepare(kFft);
    win_ = hem::rt::hannPeriodic(kFft);
    fbuf_.assign(kFft, {});
    specOut_.assign(kSpecPoints, -120.0f);
    specIn_.assign(kSpecPoints, -120.0f);
    wave_.assign(kWavePoints, 0.0f);
    harmBars_.assign(kHarmBars, -120.0f);
    for (auto& b : trkLp_) b.c = lp(400.0, fs, kButterQ);
    for (auto& b : anaLp_) b.c = lp(400.0, fs, kButterQ);
    for (auto& b : subLp_) b.c = lp(150.0, fs, kButterQ);
    for (auto& b : corrLp_) b.c = lp(150.0, fs, kButterQ);
    for (auto& b : corrLpR_) b.c = lp(150.0, fs, kButterQ);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    subM_.prepare(fs);
    msCoef_ = coefFor(300.0, fs);
    corrCoef_ = coefFor(300.0, fs);
    osActive_ = -1;
    dirty_ = true;
    configure();
    reset();
}

void Sub808Engine::reset() {
    for (auto& c : ch_) {
        for (auto* arr : {&c.lc, &c.split, &c.splitHp, &c.harmHp, &c.octLp, &c.eq})
            for (auto& b : *arr) b.reset();
        c.dc.reset();
        c.dryAp.reset();
        c.ap = 0.0;
        c.sat.reset();
        c.hEnv = c.oEnv = 0.0;
        c.flip = 1.0;
        c.armed = true;
    }
    for (auto& o : os_) o.reset();
    mm_.reset();
    ml_.reset();
    eF_ = eS_ = tF_ = tS_ = pk_ = 0.0;
    gain_ = 1.0;
    gp_ = gt_ = 0.0;
    keyBp_.reset();
    keyEnv_ = 0.0;
    duckDb_ = 0.0;
    for (auto* arr : {&trkLp_, &anaLp_, &subLp_, &corrLp_, &corrLpR_})
        for (auto& b : *arr) b.reset();
    std::fill(dIn_.begin(), dIn_.end(), 0.0f);
    std::fill(dOut_.begin(), dOut_.end(), 0.0f);
    dPos_ = hopCount_ = anaCount_ = dcount_ = 0;
    have_ = false;
    silentHops_ = 0;
    inMs_ = outMs_ = harmMs_ = subMs_ = 0.0;
    cLR_ = cLL_ = cRR_ = 0.0;
}

void Sub808Engine::setParam(int i, double v) {
    switch (i) {
    case kView: view_ = static_cast<int>(v); return; // display only
    case kDrive: drive_ = v; break;
    case kPunch: punch_ = v / 100.0; break;
    case kTight: tight_ = v / 100.0; break;
    case kTrim: trim_ = dbToLin(v); break;
    case kClip: clip_ = static_cast<int>(v); break;
    case kCharacter: character_ = static_cast<int>(v); break;
    case kMonoLock: monoLock_ = v >= 0.5; break;
    case kDuckOn: duckOn_ = v >= 0.5; break;
    case kDuckAmount: duckAmt_ = v; break;
    case kDuckAttack: duckAtt_ = v; break;
    case kDuckRelease: duckRel_ = v; break;
    case kDuckFreq: duckFreq_ = v; break;
    case kPhaseOn: phaseOn_ = v >= 0.5; break;
    case kInvert: invert_ = v >= 0.5; break;
    case kLinkLR: link_ = v >= 0.5; break;
    case kPhaseAngle: angle_ = v; break;
    case kTrackOn: trackOn_ = v >= 0.5; break;
    case kTrackMode: trackMode_ = static_cast<int>(v); break;
    case kSensitivity: sens_ = v; break;
    case kManualNote: manual_ = v; break;
    case kLowCutOn: lowCutOn_ = v >= 0.5; break;
    case kLowCut: lowCut_ = v; break;
    case kHarm2: harm2_ = v / 100.0; break;
    case kHarmWeight: harmW_ = v / 100.0; break;
    case kMixOn: mixOn_ = v >= 0.5; break;
    case kMix: mix_ = v / 100.0; break;
    case kMonoMaker: monoMaker_ = v / 100.0; break;
    case kMonoCutoff: monoCut_ = v; break;
    case kOversampling: osLog2_ = static_cast<int>(v); break;
    case kQuality: quality_ = static_cast<int>(v); break;
    default: return;
    }
    dirty_ = true;
}

void Sub808Engine::designSplit() {
    // the sub band follows the 808's note: up to ~2.5x the fundamental (keeps the 2nd harmonic in the sub band so the
    // drive and the exciter work on the body of the note, not on the click)
    split_ = trackOn_ ? std::clamp(2.5 * fUse_, 90.0, 250.0) : 150.0;
    if (splitDesigned_ > 0.0 && std::fabs(split_ / splitDesigned_ - 1.0) < 0.02 && !dirty_) return;
    splitDesigned_ = split_;
    const Coefs s = lp(split_, rate_, kButterQ);
    const Coefs h1 = hp(split_, rate_, kButterQ);
    const Coefs a = ap2(split_, rate_);
    for (auto& c : ch_) {
        c.split[0].c = c.split[1].c = s;          // Linkwitz-Riley 4th order: sub band
        c.splitHp[0].c = c.splitHp[1].c = h1;     // ... and the rest (sum = allpass, flat magnitude)
        c.harmHp[0].c = c.harmHp[1].c = h1;       // generated harmonics live above the sub band
        c.dryAp.c = a;
        // CLEAN 808 takes the mud out between the note and its 2nd harmonic: -2 dB at 2.2x the tracked note (CUSTOM
        // stays flat)
        if (character_ == kClean808) c.eq[1].c = matched(proto::peak(-2.0, 1.2), 2.0 * kPi * std::min(2.2 * fUse_, 0.45 * rate_) / rate_);
    }
    // phase rotation: first-order allpass whose phase lag at the note is the PHASE ANGLE
    const double phi = std::clamp(angle_, 0.0, 179.9) * kPi / 180.0;
    if (phi < 1e-4) apA_ = 1.0;
    else {
        const double t0 = std::tan(kPi * std::min(fUse_, 0.45 * rate_) / rate_);
        const double tc = t0 / std::tan(phi / 2.0);
        apA_ = (tc - 1.0) / (tc + 1.0);
    }
}

void Sub808Engine::configure() {
    if (osLog2_ != osActive_) {
        for (auto& o : os_) { o.setFactorLog2(osLog2_); o.reset(); }
        osActive_ = osLog2_;
    }
    F_ = 1 << osLog2_;
    rate_ = fs_ * F_;
    const double lcQ[2] = {kQ4a, kQ4b};
    for (auto& c : ch_) {
        for (int k = 0; k < 2; ++k) {
            c.lc[static_cast<std::size_t>(k)].c = hp(lowCut_, rate_, lcQ[k]);
            c.octLp[static_cast<std::size_t>(k)].c = lp(90.0, rate_, kButterQ);
        }
        c.dc.c = onePole(true, 2.0 * kPi * 5.0 / rate_);
        // character EQ on the sub band
        Coefs e0, e1;
        switch (character_) {
        case kSubBoom: e0 = matched(proto::lowShelf(3.0, kButterQ), 2.0 * kPi * 60.0 / rate_); break;
        case kAnalogWeight: e0 = matched(proto::peak(2.0, 0.8), 2.0 * kPi * 90.0 / rate_); break;
        case kChestPunch: e0 = matched(proto::peak(3.0, 1.0), 2.0 * kPi * 110.0 / rate_); break;
        default: break;
        }
        c.eq[0].c = e0;
        c.eq[1].c = e1;   // CLEAN 808's mud dip is set in designSplit() (it follows the note)
    }
    for (int k = 0; k < 2; ++k) {
        mm_.lp[static_cast<std::size_t>(k)].c = lp(monoCut_, rate_, kButterQ);
        mm_.hp[static_cast<std::size_t>(k)].c = hp(monoCut_, rate_, kButterQ);
        ml_.lp[static_cast<std::size_t>(k)].c = lp(120.0, rate_, kButterQ);
        ml_.hp[static_cast<std::size_t>(k)].c = hp(120.0, rate_, kButterQ);
    }
    mm_.apM.c = ap2(monoCut_, rate_);
    ml_.apM.c = ap2(120.0, rate_);
    // drive: gain into the curve, then a make-up that keeps a -12 dBFS note at the same level (peaks get denser)
    g_ = dbToLin(drive_);
    const double up = curveStatic(character_, 0.25 * g_), dn = curveStatic(character_, -0.25 * g_);
    k_ = 0.5 / std::max(1e-9, up - dn);
    // envelopes at the oversampled rate
    pkFall_ = std::exp(-1.0 / (0.025 * rate_));
    eFa_ = attackCoef(1.0, rate_);
    eFr_ = attackCoef(60.0, rate_);
    eSa_ = attackCoef(40.0, rate_);
    eSr_ = attackCoef(60.0, rate_);
    tFa_ = attackCoef(1.0, rate_);
    tFr_ = attackCoef(40.0, rate_);
    tSr_ = attackCoef(1000.0, rate_);
    hA_ = attackCoef(0.2, rate_);
    hR_ = attackCoef(40.0, rate_);
    // kick duck key (base rate)
    keyBp_.c = bilinear(proto::bandPass(1.2), 2.0 * kPi * duckFreq_ / fs_);
    dA_ = attackCoef(duckAtt_, fs_);
    dR_ = attackCoef(duckRel_, fs_);
    designSplit();
    dirty_ = false;
}

void Sub808Engine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    // is anything on the side-chain input? (hosts pass silence when it is not connected)
    if (side && sideCh > 0) {
        double e = 0.0;
        for (int i = 0; i < frames; ++i) e += static_cast<double>(side[0][i]) * side[0][i];
        if (e > 1e-9 * frames) sideHold_ = static_cast<int>(fs_ * 0.5);
    }
    sideActive_ = sideHold_ > 0;
    sideHold_ = std::max(0, sideHold_ - frames);

    const double harmAmt = harm2_ * 0.8;
    const bool phase = phaseOn_ && apA_ < 1.0;
    const bool perOsGain = quality_ == kUltra;
    double a[2][8], d[2][8];
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = nch > 1 ? in[1][i] : xl;
        // ---- meters, tracker and duck key at the base rate
        inM_[0].push(static_cast<float>(xl));
        inM_[1].push(static_cast<float>(xr));
        const double mono = 0.5 * (xl + xr);
        inMs_ += (mono * mono - inMs_) * msCoef_;
        const double tk = trkLp_[1].tick(trkLp_[0].tick(mono));
        double key;
        if (sideActive_ && side) key = 0.5 * (side[0][i] + side[sideCh > 1 ? 1 : 0][i]);
        else key = mono;
        const double kb = std::fabs(keyBp_.tick(key));
        keyEnv_ = env(keyEnv_, kb, dA_, dR_);
        duckDb_ = duckOn_ ? -duckAmt_ * std::clamp(keyEnv_ / 0.25, 0.0, 1.0) : 0.0; // full duck from -12 dBFS of key

        // ---- oversampled path
        os_[0].up(xl, a[0]);
        os_[1].up(xr, a[1]);
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < F_; ++j) d[c][j] = a[c][j];
        double harmPow = 0.0, subPow = 0.0;
        for (int j = 0; j < F_; ++j) {
            double s[2], r[2];
            for (int c = 0; c < 2; ++c) {
                Ch& C = ch_[static_cast<std::size_t>(c)];
                double x = a[c][j];
                if (lowCutOn_) x = C.lc[1].tick(C.lc[0].tick(x));
                if (phase && (link_ || c == 1)) { // first-order allpass: y = a x + z; z = x - a y
                    const double y = apA_ * x + C.ap;
                    C.ap = x - apA_ * y;
                    x = y;
                }
                if (phaseOn_ && invert_) x = -x;
                const double lo = C.split[1].tick(C.split[0].tick(x));
                r[c] = C.splitHp[1].tick(C.splitHp[0].tick(x)); // Linkwitz-Riley: sub + rest = allpass of the input
                double v = C.eq[1].tick(C.eq[0].tick(lo));
                // octave-down (SUB BOOM): flip-flop on each rising zero crossing of the sub band, shaped by its envelope
                if (character_ == kSubBoom) {
                    C.oEnv = env(C.oEnv, std::fabs(v), hA_, hR_);
                    if (C.armed && v > 0.05 * C.oEnv) { C.flip = -C.flip; C.armed = false; }
                    else if (v < -0.05 * C.oEnv) C.armed = true;
                    const double oct = C.octLp[1].tick(C.octLp[0].tick(C.flip * C.oEnv));
                    v += 0.35 * oct;
                }
                v = k_ * curve(C, g_ * v);
                if (character_ == kAnalogWeight) v = C.dc.tick(v);
                s[c] = v;
            }
            // ---- 808 punch / sustain tightness / duck: one gain for both sides (keeps the image)
            // the level of a 30-100 Hz note: instant peak with a 25 ms fall (rides over the half-cycles), then
            // punch = fast-attack vs slow-attack of that level (the hit's front), tightness = how far the note has
            // fallen below its long hold (the tail); both read 0 on a steady note
            const double m = std::max(std::fabs(s[0]), std::fabs(s[1]));
            pk_ = std::max(m, pk_ * pkFall_);
            eF_ = env(eF_, pk_, eFa_, eFr_);
            eS_ = env(eS_, pk_, eSa_, eSr_);
            tF_ = env(tF_, pk_, tFa_, tFr_);
            tS_ = env(tS_, pk_, tFa_, tSr_);
            if (j == 0 || perOsGain) {
                gp_ = eS_ > 1e-5 ? punch_ * 0.75 * std::clamp(db(eF_) - db(eS_), 0.0, 12.0) : 0.0;
                gt_ = tS_ > 1e-5 ? -tight_ * 1.5 * std::clamp(db(tS_) - db(tF_), 0.0, 16.0) : 0.0;
                gain_ = dbToLin(gp_ + gt_ + duckDb_);
            }
            for (int c = 0; c < 2; ++c) {
                Ch& C = ch_[static_cast<std::size_t>(c)];
                double v = s[c] * gain_;
                subPow += v * v;
                double y = r[c] + v;
                // harmonic exciter: Chebyshev polynomials of the normalised sub band -> 2nd..5th harmonics of the note
                if (harmAmt > 0.0) {
                    C.hEnv = env(C.hEnv, std::fabs(v), hA_, hR_);
                    const double u = std::clamp(v / std::max(C.hEnv, 1e-6), -1.0, 1.0), u2 = u * u;
                    const double t2 = 2.0 * u2 - 1.0, t3 = u * (4.0 * u2 - 3.0), t4 = 8.0 * u2 * u2 - 8.0 * u2 + 1.0,
                                 t5 = u * (16.0 * u2 * u2 - 20.0 * u2 + 5.0);
                    double h = C.hEnv * (t2 + harmW_ * (0.7 * t3 + 0.5 * t4 + 0.35 * t5));
                    h = C.harmHp[0].tick(h);
                    if (quality_ != kEco) h = C.harmHp[1].tick(h);
                    h *= harmAmt;
                    harmPow += h * h;
                    y += h;
                }
                a[c][j] = y;
            }
            // dry / wet and the mono stages
            double L = a[0][j], R = a[1][j];
            if (mixOn_ && mix_ < 1.0) {
                const double dl = ch_[0].dryAp.tick(d[0][j]), dr = ch_[1].dryAp.tick(d[1][j]);
                L = dl + mix_ * (L - dl);
                R = dr + mix_ * (R - dr);
            }
            if (nch > 1) {
                const double M = 0.5 * (L + R);
                double S = 0.5 * (L - R);
                double M2 = M;
                // both stages always run (amount 0 = allpass) so switching them never clicks; the dry/wet section's
                // power switch turns the mono-maker off, MONO-LOCK has its own button
                mm_.tick(M2, S, mixOn_ ? monoMaker_ : 0.0);
                ml_.tick(M2, S, monoLock_ ? 1.0 : 0.0);
                L = M2 + S;
                R = M2 - S;
            }
            for (int c = 0; c < 2; ++c) {
                double y = (c == 0 ? L : R) * trim_;
                if (clip_ == kClipHard) y = std::clamp(y, -kHardCeil, kHardCeil);
                else if (clip_ == kClipSoft) {
                    const double ay = std::fabs(y);
                    if (ay > kKnee) y = std::copysign(kKnee + (kCeil - kKnee) * std::tanh((ay - kKnee) / (kCeil - kKnee)), y);
                }
                a[c][j] = y;
            }
        }
        harmMs_ += (harmPow / (2.0 * F_) - harmMs_) * msCoef_;
        subMs_ += (subPow / (2.0 * F_) - subMs_) * msCoef_;
        double yl = os_[0].down(a[0]), yr = os_[1].down(a[1]);
        if (clip_ != kClipOff) {
            yl = std::clamp(yl, -1.0, 1.0);
            yr = std::clamp(yr, -1.0, 1.0);
        }
        if (nch > 1) {
            out[0][i] = static_cast<float>(yl);
            out[1][i] = static_cast<float>(yr);
        } else {
            out[0][i] = static_cast<float>(0.5 * (yl + yr));
        }
        // ---- output meters / analysis (base rate)
        outM_[0].push(static_cast<float>(yl));
        outM_[1].push(static_cast<float>(nch > 1 ? yr : yl));
        const double om = 0.5 * (yl + yr);
        outMs_ += (om * om - outMs_) * msCoef_;
        subM_.push(static_cast<float>(subLp_[1].tick(subLp_[0].tick(om))));
        const double cl = corrLp_[1].tick(corrLp_[0].tick(yl)), cr = corrLpR_[1].tick(corrLpR_[0].tick(yr));
        cLR_ += (cl * cr - cLR_) * corrCoef_;
        cLL_ += (cl * cl - cLL_) * corrCoef_;
        cRR_ += (cr * cr - cRR_) * corrCoef_;
        const double ao = anaLp_[1].tick(anaLp_[0].tick(om));
        if (++dcount_ >= D_) {
            dcount_ = 0;
            dIn_[static_cast<std::size_t>(dPos_)] = static_cast<float>(tk);
            dOut_[static_cast<std::size_t>(dPos_)] = static_cast<float>(ao);
            dPos_ = (dPos_ + 1) & (kRing - 1);
            if (++hopCount_ >= kHops[quality_]) { hopCount_ = 0; runTracker(); }
            if (++anaCount_ >= 512) { anaCount_ = 0; runAnalyzer(); }
        }
        // the sub band follows the note (re-designed at most every 256 samples, only when it moved > 2 %)
        if (++splitTimer_ >= 256) {
            splitTimer_ = 0;
            const double want = !trackOn_ ? 55.0 : (trackMode_ == kManual ? manual_ : (have_ ? f0s_ : 55.0));
            if (std::fabs(want / fUse_ - 1.0) > 0.005) {
                fUse_ = want;
                designSplit();
            }
        }
    }
    corr_ = (cLL_ > 1e-12 && cRR_ > 1e-12) ? cLR_ / std::sqrt(cLL_ * cRR_) : 1.0;
}

// YIN (de Cheveigne & Kawahara 2002): cumulative-mean-normalised difference on the decimated low band
void Sub808Engine::runTracker() {
    const int W = static_cast<int>(0.045 * fd_);
    const int tauMax = std::min(static_cast<int>(fd_ / 25.0), kRing - W - 2);
    const int tauMin = std::max(2, static_cast<int>(fd_ / 320.0));
    const int N = W + tauMax + 1;
    double rms = 0.0;
    for (int k = 0; k < N; ++k) {
        const double v = dIn_[static_cast<std::size_t>((dPos_ - N + k + kRing) & (kRing - 1))];
        yinBuf_[static_cast<std::size_t>(k)] = v;
    }
    for (int k = 0; k < W; ++k) rms += yinBuf_[static_cast<std::size_t>(k)] * yinBuf_[static_cast<std::size_t>(k)];
    rms = std::sqrt(rms / W);
    const double s = sens_ / 100.0;
    const double thr = 0.05 + 0.30 * s;
    const double gate = dbToLin(-40.0 - 30.0 * s);
    bool valid = false;
    double f = 0.0, cm = 1.0;
    if (rms > gate) {
        double run = 0.0;
        yinD_[0] = 1.0;
        for (int tau = 1; tau <= tauMax; ++tau) {
            double dsum = 0.0;
            for (int k = 0; k < W; ++k) {
                const double e = yinBuf_[static_cast<std::size_t>(k)] - yinBuf_[static_cast<std::size_t>(k + tau)];
                dsum += e * e;
            }
            run += dsum;
            yinD_[static_cast<std::size_t>(tau)] = run > 0.0 ? dsum * tau / run : 1.0;
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau) {
            if (yinD_[static_cast<std::size_t>(tau)] < thr) {
                while (tau + 1 < tauMax && yinD_[static_cast<std::size_t>(tau + 1)] < yinD_[static_cast<std::size_t>(tau)]) ++tau;
                best = tau;
                break;
            }
        }
        if (best > 0) {
            const double y0 = yinD_[static_cast<std::size_t>(best - 1)], y1 = yinD_[static_cast<std::size_t>(best)],
                         y2 = yinD_[static_cast<std::size_t>(best + 1)];
            const double den = y0 - 2.0 * y1 + y2;
            const double t = best + (std::fabs(den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0);
            f = fd_ / t;
            cm = y1;
            valid = f >= 25.0 && f <= 320.0;
        }
    }
    if (valid) {
        if (have_ && std::fabs(std::log2(f / f0s_)) < 1.0 / 12.0) f0s_ += 0.3 * (f - f0s_);
        else f0s_ = f;
        have_ = true;
        conf_ = std::clamp(1.0 - cm, 0.0, 1.0);
        silentHops_ = 0;
    } else {
        conf_ *= 0.8;
        if (++silentHops_ * static_cast<double>(kHops[quality_]) > 2.0 * fd_) have_ = false; // 2 s of no note: forget it
    }
    pitchHist_[static_cast<std::size_t>(pitchPos_)] = valid ? static_cast<float>(f0s_) : 0.0f;
    pitchPos_ = (pitchPos_ + 1) % kPitchPoints;
}

void Sub808Engine::runAnalyzer() {
    const double binHz = fd_ / kFft;
    const auto spectrum = [&](const std::vector<float>& ring, std::vector<float>& outDb, bool harm) {
        for (int k = 0; k < kFft; ++k)
            fbuf_[static_cast<std::size_t>(k)] = {ring[static_cast<std::size_t>((dPos_ + k) & (kRing - 1))] * win_[static_cast<std::size_t>(k)], 0.0};
        fft_.forward(fbuf_.data());
        const double norm = 2.0 / (kFft * 0.5);
        const auto magDb = [&](int k) {
            k = std::clamp(k, 1, kFft / 2 - 1);
            return static_cast<float>(10.0 * std::log10(std::norm(fbuf_[static_cast<std::size_t>(k)]) * norm * norm + 1e-14));
        };
        for (int p = 0; p < kSpecPoints; ++p) {
            const double f0 = kSpecLo * std::pow(kSpecHi / kSpecLo, (p - 0.5) / (kSpecPoints - 1));
            const double f1 = kSpecLo * std::pow(kSpecHi / kSpecLo, (p + 0.5) / (kSpecPoints - 1));
            const int b0 = static_cast<int>(std::floor(f0 / binHz)), b1 = std::max(b0, static_cast<int>(std::ceil(f1 / binHz)));
            float m = -140.0f;
            for (int b = b0; b <= b1; ++b) m = std::max(m, magDb(b));
            float& o = outDb[static_cast<std::size_t>(p)];
            o = m > o ? m : 0.7f * o + 0.3f * m;
        }
        if (harm) {
            for (int h = 0; h < kHarmBars; ++h) {
                const double f = (h + 1) * fUse_;
                float m = -120.0f;
                if (f < 0.45 * fd_) {
                    const int b = static_cast<int>(std::lround(f / binHz));
                    for (int k = b - 1; k <= b + 1; ++k) m = std::max(m, magDb(k));
                }
                float& o = harmBars_[static_cast<std::size_t>(h)];
                o = m > o ? m : 0.7f * o + 0.3f * m;
            }
        }
    };
    spectrum(dOut_, specOut_, true);
    spectrum(dIn_, specIn_, false);
    // scope: start at a rising zero crossing so the waveform stands still
    int start = (dPos_ - kWavePoints - 1 + kRing) & (kRing - 1);
    for (int back = 0; back < 400; ++back) {
        const int i0 = (dPos_ - kWavePoints - 1 - back + kRing) & (kRing - 1), i1 = (i0 + 1) & (kRing - 1);
        if (dOut_[static_cast<std::size_t>(i0)] <= 0.0f && dOut_[static_cast<std::size_t>(i1)] > 0.0f) { start = i1; break; }
    }
    for (int k = 0; k < kWavePoints; ++k) wave_[static_cast<std::size_t>(k)] = dOut_[static_cast<std::size_t>((start + k) & (kRing - 1))];
}

void Sub808Engine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInHoldL, inM_[0].holdDb());
    t.set(kTInHoldR, inM_[1].holdDb());
    t.set(kTOutHoldL, outM_[0].holdDb());
    t.set(kTOutHoldR, outM_[1].holdDb());
    t.set(kTF0, have_ ? static_cast<float>(f0s_) : 0.0f);
    t.set(kTFUse, static_cast<float>(fUse_));
    t.set(kTConf, static_cast<float>(conf_));
    t.set(kTSubPeak, subM_.holdDb());
    const float outPk = std::max(outM_[0].holdDb(), outM_[1].holdDb());
    t.set(kTHeadroom, -outPk);
    t.set(kTCorr, static_cast<float>(corr_));
    t.set(kTDuck, static_cast<float>(-duckDb_));
    t.set(kTPunch, static_cast<float>(gp_));
    t.set(kTTight, static_cast<float>(-gt_));
    const float harmDb = static_cast<float>(10.0 * std::log10(harmMs_ + 1e-14));
    t.set(kTHarm, harmDb);
    const float subDb = static_cast<float>(10.0 * std::log10(subMs_ + 1e-14));
    t.set(kTSubLevel, subDb);
    t.set(kTInRms, static_cast<float>(10.0 * std::log10(inMs_ + 1e-14)));
    t.set(kTOutRms, static_cast<float>(10.0 * std::log10(outMs_ + 1e-14)));
    const bool harmOn = drive_ > 0.05 || harm2_ > 0.0 || character_ == kSubBoom;
    t.set(kTLampHarm, harmOn && subDb > -60.0f ? 1.0f : 0.0f);
    t.set(kTLampPhase, corr_ >= 0.9 && subDb > -60.0f ? 1.0f : 0.0f);
    t.set(kTLampMono, monoLock_ || (mixOn_ && monoMaker_ >= 0.99) ? 1.0f : 0.0f);
    t.set(kTLampClean, outPk < -0.1f ? 1.0f : 0.0f);
    t.set(kTSplit, static_cast<float>(split_));
    t.set(kTSideActive, sideActive_ ? 1.0f : 0.0f);
    for (int p = 0; p < kSpecPoints; ++p) {
        t.set(kTSpecOut + p, specOut_[static_cast<std::size_t>(p)]);
        t.set(kTSpecIn + p, specIn_[static_cast<std::size_t>(p)]);
    }
    for (int k = 0; k < kWavePoints; ++k) t.set(kTWave + k, wave_[static_cast<std::size_t>(k)]);
    for (int h = 0; h < kHarmBars; ++h) t.set(kTHarmBars + h, harmBars_[static_cast<std::size_t>(h)]);
    for (int k = 0; k < kPitchPoints; ++k) t.set(kTPitch + k, pitchHist_[static_cast<std::size_t>((pitchPos_ + k) % kPitchPoints)]);
}

} // namespace hem::sub808
