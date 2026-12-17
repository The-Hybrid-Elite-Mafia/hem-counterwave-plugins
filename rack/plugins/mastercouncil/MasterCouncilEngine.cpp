// HEM MasterCouncil - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MasterCouncilEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::mastercouncil {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
inline double toDb(double a) { return 20.0 * std::log10(std::max(a, 1e-12)); }
constexpr std::array<double, 4> kHilA{0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737};
constexpr std::array<double, 4> kHilB{0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278};
} // namespace

void MasterCouncilEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& e : en_) e.setTime(20.0, fs);
    for (auto* s : {&inGain_, &balance_, &makeup_, &dynMix_, &width_, &outA_, &outB_}) s->setTime(20.0, fs);
    for (auto& w : warm_) w.prepare(fs);
    for (auto& c : comp_) c.fs = fs;
    for (int k = 0; k < 4; ++k) { // the sections use the squared coefficients
        hilA_.c[static_cast<std::size_t>(k)] = kHilA[static_cast<std::size_t>(k)] * kHilA[static_cast<std::size_t>(k)];
        hilB_.c[static_cast<std::size_t>(k)] = kHilB[static_cast<std::size_t>(k)] * kHilB[static_cast<std::size_t>(k)];
    }
    hilA_.delay = true; // the first path is the one a sample later
    pkFall_ = std::exp(-std::log(10.0) * 20.0 / 20.0 / (1.7 * fs)); // 20 dB in 1.7 s
    cVu_ = coefFor(300.0, fs);
    dirty_ = true;
    configure();
    for (int m = 0; m < kNumMods; ++m) en_[static_cast<std::size_t>(m)].snap(B(hdr(m, kEnable)) ? 1.0 : 0.0);
    inGain_.snap(dbToLin(P(kInGain)));
    balance_.snap(P(kBalance) / 100.0);
    makeup_.snap(dbToLin(P(kDynMakeup)));
    dynMix_.snap(P(kDynMix) / 100.0);
    width_.snap(P(kWidth) / 100.0);
    outA_.snap(dbToLin(P(kOutL)));
    outB_.snap(dbToLin(P(kOutR)));
    reset();
}

void MasterCouncilEngine::reset() {
    for (auto& t : tapeHf_) t.reset();
    for (auto& t : tapeLf_) t.reset();
    hilA_.reset();
    hilB_.reset();
    for (auto& b : band_) for (auto& q : b) q.reset();
    for (auto& b : solo_) for (auto& q : b) q.reset();
    for (auto& c : comp_) c.reset();
    for (auto& s : sc_) s.reset();
    for (auto& w : warm_) w.reset();
    for (auto& b : hp_) for (auto& q : b) q.reset();
    for (auto& b : lp_) for (auto& q : b) q.reset();
    for (auto& q : pres_) q.reset();
    pkInA_ = pkInB_ = pkOutA_ = pkOutB_ = msInA_ = msInB_ = msOutA_ = msOutB_ = 0.0;
    mPkInA_ = mPkInB_ = mPkOutA_ = mPkOutB_ = mMsInA_ = mMsInB_ = mMsOutA_ = mMsOutB_ = 0.0;
    cLR_ = cLL_ = cRR_ = holdIn_ = holdOut_ = 0.0;
}

void MasterCouncilEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    switch (i) {
    case kInGain: inGain_.target = dbToLin(v); break;
    case kBalance: balance_.target = v / 100.0; break;
    case kDynMakeup: makeup_.target = dbToLin(v); break;
    case kDynMix: dynMix_.target = v / 100.0; break;
    case kWidth: width_.target = v / 100.0; break;
    case kOutL: outA_.target = dbToLin(v); break;
    case kOutR: outB_.target = dbToLin(v); break;
    default:
        if (i >= kHdr && i < kTap && (i - kHdr) % kHdrFields == kEnable) en_[static_cast<std::size_t>((i - kHdr) / kHdrFields)].target = v > 0.5 ? 1.0 : 0.0;
        else dirty_ = true;
    }
}

void MasterCouncilEngine::action(int id) {
    if (id == 1) holdIn_ = holdOut_ = 0.0;
}

void MasterCouncilEngine::configure() {
    dirty_ = false;
    const auto w = [&](double f) { return 2.0 * kPi * std::min(f, 0.45 * fs_) / fs_; };
    for (int m = 0; m < kNumMods; ++m) {
        power_[static_cast<std::size_t>(m)] = B(hdr(m, kPower));
        mode_[static_cast<std::size_t>(m)] = I(hdr(m, kProcMode));
        link_[static_cast<std::size_t>(m)] = B(hdr(m, kLink));
    }
    // INPUT: tape EQ
    const int te = I(kTapeEq);
    tapeOn_ = te != kTapeFlat;
    if (tapeOn_) {
        const double tNab = 50e-6, tIec = I(kTapeSpeed) == 0 ? 70e-6 : 35e-6, tLf = 3180e-6;
        for (int c = 0; c < 2; ++c) {
            if (te == kNabToIec) {
                tapeHf_[static_cast<std::size_t>(c)].design(tNab, 1.0, tIec, 1.0, fs_);  // recorded with NAB, played with IEC
                tapeLf_[static_cast<std::size_t>(c)].design(tLf, 0.25, tLf, 1.0, fs_);   // the missing bass boost: -12 dB shelf
            } else {
                tapeHf_[static_cast<std::size_t>(c)].design(tIec, 1.0, tNab, 1.0, fs_);
                tapeLf_[static_cast<std::size_t>(c)].design(tLf, 1.0, tLf, 0.25, fs_);   // an extra bass boost: +12 dB shelf
            }
        }
    }
    // TONE
    anySolo_ = false;
    for (int b = 0; b < 4; ++b) {
        const double f = P(bandParam(b, kBFreq)), g = P(bandParam(b, kBGain));
        const int sh = I(bandParam(b, kBShape));
        bandOn_[static_cast<std::size_t>(b)] = B(bandParam(b, kBOn)) && g != 0.0;
        soloOn_[static_cast<std::size_t>(b)] = B(bandParam(b, kBSolo));
        anySolo_ = anySolo_ || soloOn_[static_cast<std::size_t>(b)];
        Coefs c;
        if (sh == kShLowShelf) c = bilinear(proto::lowShelf(g, 0.7071), w(f));
        else if (sh == kShHighShelf) c = bilinear(proto::highShelf(g, 0.7071), w(f));
        else c = matched(proto::peak(g, shapeQ(sh)), w(f));
        const Coefs s = bilinear(proto::bandPass(sh == kShLowShelf || sh == kShHighShelf ? 0.7071 : shapeQ(sh)), w(f));
        for (int ch = 0; ch < 2; ++ch) {
            band_[static_cast<std::size_t>(b)][static_cast<std::size_t>(ch)].c = c;
            solo_[static_cast<std::size_t>(b)][static_cast<std::size_t>(ch)].c = s;
        }
    }
    // DYNAMICS
    const int ch = I(kDynCharacter);
    compOn_ = P(kDynAmount) > 0.0;
    for (int c = 0; c < 2; ++c) {
        auto& k = comp_[static_cast<std::size_t>(c)];
        k.model = ch == kCharB ? CompModel::Opto : CompModel::Vca;
        k.feedback = ch == kCharB;
        k.thrDb = -0.3 * P(kDynAmount);
        k.ratio = ch == kCharLimit ? 1000.0 : P(kDynRatio);
        k.kneeDb = ch == kCharLimit ? 3.0 : 6.0;
        k.attackMs = ch == kCharLimit ? 0.5 : ch == kCharB ? 20.0 : 10.0;
        k.releaseMs = kReleaseMs[static_cast<std::size_t>(std::clamp(I(kDynRelease), 0, 5))];
        k.configure();
        warm_[static_cast<std::size_t>(c)].drive = ch == kCharB ? 0.6 : 0.0;
        const int st = I(kScType);
        const double f = P(kScFreq);
        sc_[static_cast<std::size_t>(c)].c = st == kScHp ? (f > 20.5 ? bilinear(proto::highPass(P(kScQ)), w(f)) : Coefs{})
                                           : st == kScLp ? bilinear(proto::lowPass(P(kScQ)), w(f))
                                                         : matched(proto::peak(P(kScGain), P(kScQ)), w(f));
    }
    // FILTER
    hpOn_ = P(kHighPass) > 10.0 + 1e-6;
    lpOn_ = P(kLowPass) < kLpOff - 1.0;
    presOn_ = P(kPresGain) != 0.0;
    for (int c = 0; c < 2; ++c) {
        const auto cc = static_cast<std::size_t>(c);
        hp_[0][cc].c = bilinear(proto::highPass(0.5411961), w(P(kHighPass)));
        hp_[1][cc].c = bilinear(proto::highPass(1.3065630), w(P(kHighPass)));
        lp_[0][cc].c = bilinear(proto::lowPass(0.5411961), w(P(kLowPass)));
        lp_[1][cc].c = bilinear(proto::lowPass(1.3065630), w(P(kLowPass)));
        pres_[cc].c = matched(proto::peak(P(kPresGain), 0.9), w(P(kPresFreq)));
    }
}

// a module's channel pair: STEREO / DUAL in L / R, M/S in mid / side; which of the two the module works on
struct Pair {
    double a, b;
    bool ms, doA, doB;
    Pair(double l, double r, int mode, bool link) : ms(mode == kMidSide) {
        a = ms ? 0.5 * (l + r) : l;
        b = ms ? 0.5 * (l - r) : r;
        doA = true;
        doB = mode == kStereo || link;
    }
    void back(double& l, double& r) const {
        l = ms ? a + b : a;
        r = ms ? a - b : b;
    }
};

void MasterCouncilEngine::modInput(double& l, double& r) {
    Pair p(l, r, mode_[kModIn], link_[kModIn]);
    const double g = inGain_.next(), bal = balance_.next();
    if (p.doA) p.a *= g;
    if (p.doB) p.b *= g;
    if (tapeOn_) {
        if (p.doA) p.a = tapeLf_[0].tick(tapeHf_[0].tick(p.a));
        if (p.doB) p.b = tapeLf_[1].tick(tapeHf_[1].tick(p.b));
    }
    // BALANCE: turning right lowers the left (or the mid) side, and the other way round
    if (bal > 0.0) p.a *= 1.0 - bal;
    else if (bal < 0.0) p.b *= 1.0 + bal;
    p.back(l, r);
    const int pol = I(kPolarity);
    if (pol == kPolL || pol == kPolBoth) l = -l;
    if (pol == kPolR || pol == kPolBoth) r = -r;
    if (B(kSwap)) std::swap(l, r);
    const int ph = I(kPhase);
    if (ph == kPhL90) {
        l = hilB_.tick(l);
        r = hilA_.tick(r);
    } else if (ph == kPhR90) {
        l = hilA_.tick(l);
        r = hilB_.tick(r);
    }
}

void MasterCouncilEngine::modTone(double& l, double& r) {
    Pair p(l, r, mode_[kModTone], link_[kModTone]);
    double v[2] = {p.a, p.b};
    const bool doIt[2] = {p.doA, p.doB};
    for (int c = 0; c < 2; ++c) {
        if (!doIt[c]) continue;
        const auto cc = static_cast<std::size_t>(c);
        if (anySolo_) {
            double s = 0.0;
            for (int b = 0; b < 4; ++b)
                if (soloOn_[static_cast<std::size_t>(b)]) s += solo_[static_cast<std::size_t>(b)][cc].tick(v[c]);
            v[c] = s;
        } else {
            for (int b = 0; b < 4; ++b)
                if (bandOn_[static_cast<std::size_t>(b)]) v[c] = band_[static_cast<std::size_t>(b)][cc].tick(v[c]);
        }
    }
    p.a = v[0];
    p.b = v[1];
    p.back(l, r);
}

void MasterCouncilEngine::modDyn(double& l, double& r) {
    Pair p(l, r, mode_[kModDyn], link_[kModDyn]);
    double v[2] = {p.a, p.b};
    const bool doIt[2] = {p.doA, p.doB};
    double d[2] = {0.0, 0.0};
    for (int c = 0; c < 2; ++c)
        if (doIt[c]) d[c] = sc_[static_cast<std::size_t>(c)].tick(v[c]);
    const double mk = makeup_.next(), mix = dynMix_.next();
    if (B(kScListen)) {
        for (int c = 0; c < 2; ++c)
            if (doIt[c]) v[c] = d[c];
    } else {
        double g[2] = {1.0, 1.0};
        if (compOn_) {
            if (mode_[kModDyn] == kStereo && link_[kModDyn]) {
                g[0] = g[1] = dbToLin(-comp_[0].tick(std::max(std::fabs(d[0]), std::fabs(d[1]))));
                comp_[1].gr = comp_[0].gr;
            } else {
                for (int c = 0; c < 2; ++c)
                    if (doIt[c]) g[c] = dbToLin(-comp_[static_cast<std::size_t>(c)].tick(d[c]));
            }
        } else {
            comp_[0].gr = comp_[1].gr = 0.0;
        }
        for (int c = 0; c < 2; ++c) {
            if (!doIt[c]) continue;
            const double wet = warm_[static_cast<std::size_t>(c)].tick(v[c] * g[c]) * mk;
            v[c] = v[c] + (wet - v[c]) * mix;
        }
    }
    p.a = v[0];
    p.b = v[1];
    p.back(l, r);
}

void MasterCouncilEngine::modFilter(double& l, double& r) {
    Pair p(l, r, mode_[kModFilter], link_[kModFilter]);
    double v[2] = {p.a, p.b};
    const bool doIt[2] = {p.doA, p.doB};
    for (int c = 0; c < 2; ++c) {
        if (!doIt[c]) continue;
        const auto cc = static_cast<std::size_t>(c);
        if (hpOn_) v[c] = hp_[1][cc].tick(hp_[0][cc].tick(v[c]));
        if (presOn_) v[c] = pres_[cc].tick(v[c]);
        if (lpOn_) v[c] = lp_[1][cc].tick(lp_[0][cc].tick(v[c]));
    }
    p.a = v[0];
    p.b = v[1];
    p.back(l, r);
}

void MasterCouncilEngine::modOutput(double& l, double& r) {
    // WIDTH always works on the side signal
    const double wd = width_.next();
    if (wd != 1.0) {
        const double m = 0.5 * (l + r), s = 0.5 * (l - r) * wd;
        l = m + s;
        r = m - s;
    }
    // faders: L / R, or M / S in M/S mode
    Pair p(l, r, mode_[kModOut] == kMidSide ? kMidSide : kStereo, true);
    p.a *= outA_.next();
    p.b *= outB_.next();
    p.back(l, r);
    switch (I(kMonitor)) {
    case kMonL: r = l; break;
    case kMonR: l = r; break;
    case kMonM: l = r = 0.5 * (l + r); break;
    case kMonMono: l = r = 0.70710678118654752 * (l + r); break;
    case kMonS: { const double s = 0.5 * (l - r); l = s; r = -s; } break;
    default: break;
    }
}

void MasterCouncilEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = B(kBypass);
    const int tap = std::clamp(I(kTap), 0, kNumMods);
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        double l = x0, r = x1;
        nodeL_[0] = l;
        nodeR_[0] = r;
        for (int m = 0; m < kNumMods; ++m) {
            auto& en = en_[static_cast<std::size_t>(m)];
            const double e = en.next();
            if (power_[static_cast<std::size_t>(m)]) {
                const double dl = l, dr = r;
                switch (m) {
                case kModIn: modInput(l, r); break;
                case kModTone: modTone(l, r); break;
                case kModDyn: modDyn(l, r); break;
                case kModFilter: modFilter(l, r); break;
                default: modOutput(l, r); break;
                }
                if (e < 1.0) {
                    l = dl + (l - dl) * e;
                    r = dr + (r - dr) * e;
                }
            } else if (m == kModDyn) {
                comp_[0].gr = comp_[1].gr = 0.0;
            }
            nodeL_[static_cast<std::size_t>(m + 1)] = l;
            nodeR_[static_cast<std::size_t>(m + 1)] = r;
        }
        if (nch < 2) l = 0.5 * (l + r);
        if (bypass) { l = x0; r = x1; }
        out[0][i] = static_cast<float>(l);
        if (nch > 1) out[1][i] = static_cast<float>(r);
        // meter bridge: plugin in / out, or the EXPANDed module's in / out; L / R and M / S
        const std::size_t ni = tap > 0 ? static_cast<std::size_t>(tap - 1) : 0, no = tap > 0 ? static_cast<std::size_t>(tap) : static_cast<std::size_t>(kNumMods);
        const double il = bypass ? x0 : nodeL_[ni], ir = bypass ? x1 : nodeR_[ni];
        const double ol = nch > 1 ? l : l, orr = nch > 1 ? r : l;
        const double oL = tap > 0 && !bypass ? nodeL_[no] : ol, oR = tap > 0 && !bypass ? nodeR_[no] : orr;
        const auto pk = [&](double& h, double v) { h = v > h ? v : h * pkFall_; };
        const auto ms = [&](double& h, double v) { h += (v * v - h) * cVu_; };
        pk(pkInA_, std::fabs(il)); pk(pkInB_, std::fabs(ir)); pk(pkOutA_, std::fabs(oL)); pk(pkOutB_, std::fabs(oR));
        ms(msInA_, il); ms(msInB_, ir); ms(msOutA_, oL); ms(msOutB_, oR);
        const double imA = 0.5 * (il + ir), isB = 0.5 * (il - ir), omA = 0.5 * (oL + oR), osB = 0.5 * (oL - oR);
        pk(mPkInA_, std::fabs(imA)); pk(mPkInB_, std::fabs(isB)); pk(mPkOutA_, std::fabs(omA)); pk(mPkOutB_, std::fabs(osB));
        ms(mMsInA_, imA); ms(mMsInB_, isB); ms(mMsOutA_, omA); ms(mMsOutB_, osB);
        cLR_ += (ol * orr - cLR_) * cVu_;
        cLL_ += (ol * ol - cLL_) * cVu_;
        cRR_ += (orr * orr - cRR_) * cVu_;
        holdIn_ = std::max({holdIn_, std::fabs(x0), std::fabs(x1)});
        holdOut_ = std::max({holdOut_, std::fabs(ol), std::fabs(orr)});
    }
}

void MasterCouncilEngine::publish(hem::rack::Telemetry& t) {
    const int type = I(kMeterType);
    const auto rmsDb = [](double ms) { return 10.0 * std::log10(2.0 * ms + 1e-20); }; // a sine reads its peak
    double a, b, c, d;
    if (type == kVu) { a = rmsDb(msInA_); b = rmsDb(msInB_); c = rmsDb(msOutA_); d = rmsDb(msOutB_); }
    else if (type == kCorrelation) { a = toDb(mPkInA_); b = toDb(mPkInB_); c = toDb(mPkOutA_); d = toDb(mPkOutB_); }
    else { a = toDb(pkInA_); b = toDb(pkInB_); c = toDb(pkOutA_); d = toDb(pkOutB_); }
    t.set(kTInA, static_cast<float>(a));
    t.set(kTInB, static_cast<float>(b));
    t.set(kTOutA, static_cast<float>(c));
    t.set(kTOutB, static_cast<float>(d));
    t.set(kTGr, static_cast<float>(gr()));
    const double den = std::sqrt(cLL_ * cRR_);
    t.set(kTCorr, static_cast<float>(den > 1e-12 ? std::clamp(cLR_ / den, -1.0, 1.0) : 0.0));
    t.set(kTInPk, static_cast<float>(toDb(holdIn_)));
    t.set(kTOutPk, static_cast<float>(toDb(holdOut_)));
}

} // namespace hem::mastercouncil
