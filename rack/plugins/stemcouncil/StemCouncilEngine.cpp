// HEM StemCouncil - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StemCouncilEngine.h"

#include <algorithm>
#include <numbers>

namespace hem::stemcouncil {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
inline double softClip(double v, double knee) {
    const double a = std::fabs(v);
    if (a <= knee) return v;
    const double y = knee + (1.0 - knee) * std::tanh((a - knee) / (1.0 - knee));
    return v < 0.0 ? -y : y;
}
inline double faderGain(double db) { return db <= -60.0 + 1e-9 ? 0.0 : dbToLin(db); }
} // namespace

StemCouncilEngine::~StemCouncilEngine() { Registry::get().release(slot_, this); }

void StemCouncilEngine::prepare(double fs, int, int) {
    fs_ = fs;
    if (slot_ < 0) slot_ = Registry::get().claim(this);
    for (auto& w : col_) w.prepare(fs);
    for (auto& c : comp_) c.fs = fs;
    envC_ = std::exp(-1.0 / (0.005 * fs));
    vuC_ = coefFor(300.0, fs);
    mFall_ = std::exp(-1.0 / (0.3 * fs));
    insC1_ = coefFor(1.0, fs);
    insC2_ = coefFor(60.0, fs);
    for (auto* s : {&faderS_, &panS_, &outLS_, &outRS_, &widthS_, &muteS_}) s->setTime(15.0, fs);
    muteS_.target = on(kMute) ? 0.0 : 1.0;
    dirty_ = true;
    design();
    for (auto* s : {&faderS_, &panS_, &outLS_, &outRS_, &widthS_, &muteS_}) s->snap(s->target);
    reset();
}

void StemCouncilEngine::reset() {
    for (auto* a : {&hp_, &lp_, &scComp_, &scGateHp_, &scGateLp_, &insHp_, &insLp_})
        for (auto& f : *a) f.reset();
    for (auto& c : hum_) for (auto& f : c) f.reset();
    for (auto& c : eq_) for (auto& f : c) f.reset();
    for (auto& w : col_) w.reset();
    for (auto& c : comp_) c.reset();
    protLp_.reset();
    protLp2_.reset();
    for (auto& f : ds_) f.reset();
    dsGr_.fill(0.0);
    gateEnv_.fill(0.0);
    gateG_.fill(0.0);
    gateHold_.fill(0);
    insEnv_.fill(0.0);
    insFast_.fill(0.0);
    insSlow_.fill(0.0);
    inPk_[0] = inPk_[1] = outPk_[0] = outPk_[1] = vu_ = 0.0;
    lamp_ = false;
}

void StemCouncilEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    switch (i) {
    case kFader: faderS_.target = faderGain(v); break;
    case kPan: panS_.target = v / 100.0; break;
    case kOutL: outLS_.target = faderGain(v); break;
    case kOutR: outRS_.target = faderGain(v); break;
    case kWidth: case kWidthMode: widthS_.target = I(kWidthMode) == 1 ? std::min(2.0, 1.5 * P(kWidth) / 100.0) : P(kWidth) / 100.0; break;
    default: dirty_ = true; break;
    }
}

void StemCouncilEngine::push(int i, double v) {
    if (qn_ < static_cast<int>(q_.size())) q_[static_cast<std::size_t>(qn_++)] = {i, v};
    setParam(i, v);
}

bool StemCouncilEngine::outputParam(int& index, double& plain) {
    if (qr_ >= qn_) {
        qn_ = qr_ = 0;
        return false;
    }
    index = q_[static_cast<std::size_t>(qr_)].first;
    plain = q_[static_cast<std::size_t>(qr_)].second;
    ++qr_;
    return true;
}

void StemCouncilEngine::action(int id) {
    auto& R = Registry::get();
    const int sel = std::clamp(I(kGroupSel), 0, kGroups - 1) + 1;
    const int ch = I(kChannel) + 1;
    switch (id) {
    case 1: push(kGroup, sel); break;                                     // ASSIGN this channel to the selected group
    case 2:                                                               // CLEAR the selected group
        for (int s = 0; s < Registry::kSlots; ++s) {
            auto& S = R.slots[static_cast<std::size_t>(s)];
            if (!S.active() || S.group.load() != sel) continue;
            if (s == slot_) push(kGroup, 0);
            else S.reqGroup.post(0.0f);
        }
        R.groups[static_cast<std::size_t>(sel)].lock.store(0);
        break;
    case 3: {                                                             // RENAME: next group name
        auto& G = R.groups[static_cast<std::size_t>(sel)];
        const int cur = G.name.load();
        G.name.store(((cur < 0 ? sel - 1 : cur) + 1) % kGroups);
        break;
    }
    case 4: case 5: {                                                     // TRACK ORDER up / down: swap with the neighbour
        const int to = ch + (id == 4 ? -1 : 1);
        if (to < 1 || to > kMaxChannels) break;
        const int other = R.slotOfChannel(to);
        if (other >= 0 && other != slot_) R.slots[static_cast<std::size_t>(other)].reqChannel.post(static_cast<float>(ch - 1));
        push(kChannel, to - 1);
        break;
    }
    case 6: lamp_ = false; inPk_[0] = inPk_[1] = outPk_[0] = outPk_[1] = 0.0; break; // CLR
    default: break;
    }
}

void StemCouncilEngine::design() {
    dirty_ = false;
    const double w = 2.0 * kPi / fs_, nyq = 0.45 * fs_;
    hpOn_ = P(kHpf) > 20.0 + 1e-6;
    lpOn_ = P(kLpf) < 20000.0 - 1e-6;
    const Coefs hc = bilinear(proto::highPass(0.70710678), w * std::min(P(kHpf), nyq));
    const Coefs lc = bilinear(proto::lowPass(0.70710678), w * std::min(P(kLpf), nyq));
    const double hum = I(kHumHz) == 0 ? 50.0 : 60.0;
    for (int c = 0; c < 2; ++c) {
        hp_[static_cast<std::size_t>(c)].c = hc;
        lp_[static_cast<std::size_t>(c)].c = lc;
        for (int h = 0; h < 3; ++h) hum_[static_cast<std::size_t>(c)][static_cast<std::size_t>(h)].c = bilinear(proto::notch(10.0), w * hum * (h + 1));
        auto& W = col_[static_cast<std::size_t>(c)];
        W.drive = I(kInType) == kMic ? 0.35 : I(kInType) == kAnalog ? 0.9 : 0.0;
        W.bias = I(kInType) == kMic ? 0.05 : 0.14;
    }
    // EQ
    const double gains[4] = {P(kLfGain), P(kLmfGain), P(kHmfGain), P(kHfGain)};
    const double fr[4] = {P(kLfFreq), P(kLmfFreq), P(kHmfFreq), P(kHfFreq)}, qs[4] = {P(kLfQ), P(kLmfQ), P(kHmfQ), P(kHfQ)};
    for (int k = 0; k < 4; ++k) {
        eqOn_[static_cast<std::size_t>(k)] = std::fabs(gains[k]) > 1e-6;
        Proto pr = proto::peak(gains[k], qs[k]);
        if (k == 0 && I(kLfType) == kShelf) pr = proto::lowShelf(gains[k], qs[k]);
        if (k == 3 && I(kHfType) == kShelf) pr = proto::highShelf(gains[k], qs[k]);
        const Coefs c = matched(pr, w * std::min(fr[k], nyq));
        for (auto& e : eq_) e[static_cast<std::size_t>(k)].c = c;
    }
    // dynamics
    const int ct = I(kCompType);
    for (auto& c : comp_) {
        c.model = ct == kConsole ? CompModel::VariMu : ct == kFast ? CompModel::Fet : CompModel::Vca;
        c.thrDb = P(kCompThr);
        c.ratio = P(kCompRatio);
        c.kneeDb = ct == kConsole ? 10.0 : ct == kFast ? 2.0 : 6.0;
        c.attackMs = on(kFastAttack) ? 0.1 : ct == kConsole ? 25.0 : ct == kFast ? 1.0 : 10.0;
        c.releaseMs = P(kCompRel);
        c.configure();
    }
    for (auto& f : scComp_) f.c = bilinear(proto::highPass(0.70710678), w * 100.0);
    for (auto& f : scGateHp_) f.c = bilinear(proto::highPass(0.70710678), w * 100.0);
    for (auto& f : scGateLp_) f.c = bilinear(proto::lowPass(0.70710678), w * 8000.0);
    gAtt_ = coefFor(P(kGateAtt), fs_);
    gRel_ = coefFor(P(kGateRel), fs_);
    // insert
    const double t = P(kInsTone) / 100.0;
    const int ins = I(kIns);
    const double hpF = ins == kInsDeEss ? 6000.0 * std::pow(2.0, t * 0.6) : 3000.0 * std::pow(2.0, 1.5 * t);
    const double lpF = std::min(nyq, 12000.0 * std::pow(2.0, 1.5 * t));
    for (auto& f : insHp_) f.c = bilinear(proto::highPass(0.70710678), w * std::min(hpF, nyq));
    for (auto& f : insLp_) f.c = bilinear(proto::lowPass(0.70710678), w * lpF);
    dsF_ = std::min(hpF, nyq);
    insC3_ = coefFor(20.0 * std::pow(10.0, (t + 1.0) * 0.5), fs_); // TRANSIENT slow envelope 20 .. 200 ms
    protLp_.c = protLp2_.c = bilinear(proto::highPass(0.70710678), w * P(kProtectFreq)); // LR4 high pass on the side
    widthS_.target = I(kWidthMode) == 1 ? std::min(2.0, 1.5 * P(kWidth) / 100.0) : P(kWidth) / 100.0;
}

double StemCouncilEngine::insert(int c, double x) {
    const double a = P(kInsAmount) / 100.0;
    if (a <= 0.0) return x;
    const auto ci = static_cast<std::size_t>(c);
    switch (I(kIns)) {
    case kInsTape: {
        const double d = 1.0 + 3.0 * a;
        return x + a * (insLp_[ci].tick(std::tanh(d * x) / d) - x);
    }
    case kInsTube: {
        const double d = 1.0 + 3.0 * a, b = 0.2 + 0.1 * P(kInsTone) / 100.0, tb = std::tanh(b);
        const double y = (std::tanh(d * x + b) - tb) / (d * (1.0 - tb * tb));
        insEnv_[ci] += (y - x - insEnv_[ci]) * coefFor(50.0, fs_); // DC of the even harmonics, removed
        return x + a * (y - x - insEnv_[ci]);
    }
    case kInsClip: {
        const double g = dbToLin(12.0 * a), knee = 0.9 + 0.08 * P(kInsTone) / 100.0;
        return x + std::min(1.0, 4.0 * a) * (softClip(x * g, knee) / g - x);
    }
    case kInsExciter: {
        const double h = insHp_[ci].tick(x);
        return x + a * 0.5 * std::tanh(3.0 * h);
    }
    case kInsDeEss: {
        // detector: the high band; action: a high shelf at the same frequency pulled down by the reduction
        const double h = insHp_[ci].tick(x), e = std::fabs(h);
        insEnv_[ci] += (e - insEnv_[ci]) * (e > insEnv_[ci] ? insC1_ : insC2_);
        const double thr = -10.0 - 30.0 * a, lvl = 20.0 * std::log10(std::max(insEnv_[ci], 1e-9));
        const double gr = std::min(12.0 * a, std::max(0.0, lvl - thr) * 0.75);
        if (c == 0) insGr_ = gr;
        if (std::fabs(gr - dsGr_[ci]) > 0.05 || (gr == 0.0 && dsGr_[ci] != 0.0)) {
            dsGr_[ci] = gr;
            ds_[ci].c = bilinear(proto::highShelf(-gr, 0.7071), 2.0 * kPi * dsF_ / fs_);
        }
        return dsGr_[ci] > 0.0 ? ds_[ci].tick(x) : x;
    }
    case kInsTransient: {
        const double e = std::fabs(x);
        insFast_[ci] += (e - insFast_[ci]) * insC1_;
        insSlow_[ci] += (e - insSlow_[ci]) * insC3_;
        const double diff = std::clamp(20.0 * std::log10(std::max(insFast_[ci], 1e-9) / std::max(insSlow_[ci], 1e-9)), 0.0, 12.0);
        if (c == 0) insGr_ = -a * 0.5 * diff;
        return x * dbToLin(a * 0.5 * diff);
    }
    default: return x;
    }
}

void StemCouncilEngine::sync() {
    if (slot_ < 0) return;
    auto& R = Registry::get();
    auto& S = R.slots[static_cast<std::size_t>(slot_)];
    float v;
    if (S.reqFader.take(v)) push(kFader, std::clamp(static_cast<double>(v), -60.0, 12.0));
    if (S.reqPan.take(v)) push(kPan, std::clamp(static_cast<double>(v), -100.0, 100.0));
    if (S.reqMute.take(v)) push(kMute, v > 0.5f ? 1.0 : 0.0);
    if (S.reqSolo.take(v)) push(kSolo, v > 0.5f ? 1.0 : 0.0);
    if (S.reqGroup.take(v)) push(kGroup, std::clamp(std::lround(v), 0L, static_cast<long>(kGroups)));
    if (S.reqChannel.take(v)) push(kChannel, std::clamp(std::lround(v), 0L, static_cast<long>(kMaxChannels - 1)));
    // shared group LOCK / NAME: a change made here goes to the table, a change in the table comes here
    const int g = std::clamp(I(kGroup), 0, kGroups);
    if (g > 0) {
        auto& G = R.groups[static_cast<std::size_t>(g)];
        if (g != groupSeen_) {
            int expect = -1;
            G.name.compare_exchange_strong(expect, I(kGroupName));
            if (G.name.load() != I(kGroupName)) push(kGroupName, G.name.load());
            if (G.lock.load() != I(kGroupLock)) push(kGroupLock, G.lock.load());
            lockSeen_ = G.lock.load();
            nameSeen_ = G.name.load();
        } else {
            const int rl = G.lock.load(), rn = G.name.load();
            if (I(kGroupLock) != rl) {
                if (rl == lockSeen_) G.lock.store(I(kGroupLock));
                else push(kGroupLock, rl);
            }
            if (I(kGroupName) != rn) {
                if (rn == nameSeen_) G.name.store(I(kGroupName));
                else push(kGroupName, rn);
            }
            lockSeen_ = G.lock.load();
            nameSeen_ = G.name.load();
        }
    }
    groupSeen_ = g;
    S.channel.store(I(kChannel) + 1);
    S.name.store(I(kName));
    S.group.store(g);
    S.fader.store(static_cast<float>(P(kFader)));
    S.pan.store(static_cast<float>(P(kPan)));
    S.mute.store(on(kMute) ? 1 : 0);
    S.solo.store(on(kSolo) ? 1 : 0);
    S.chanLink.store(on(kChanLink) ? 1 : 0);
    S.chips.store((on(kInOn) ? 1 : 0) | (on(kEqOn) ? 2 : 0) | (on(kDynOn) ? 4 : 0) | (on(kInsOn) ? 8 : 0) | (on(kOutOn) ? 16 : 0));
    S.outL.store(static_cast<float>(20.0 * std::log10(std::max(outPk_[0], 1e-6))));
    S.outR.store(static_cast<float>(20.0 * std::log10(std::max(outPk_[1], 1e-6))));
}

void StemCouncilEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    sync();
    if (dirty_) design();
    const int nch = std::clamp(channels, 1, 2);
    if (on(kBypass)) {
        for (int i = 0; i < frames; ++i) {
            out[0][i] = in[0][i];
            if (nch > 1) out[1][i] = in[1][i];
        }
        return;
    }
    const bool inOn = on(kInOn), eqOn = on(kEqOn), dynOn = on(kDynOn), insOn = on(kInsOn), outOn = on(kOutOn);
    const double trim = dbToLin(P(kTrim) - (on(kPad) ? 20.0 : 0.0)) * (on(kPolarity) ? -1.0 : 1.0);
    const bool hum = on(kNoise), eqSolo = on(kEqSolo);
    const int st = I(kStereo), gt = I(kGateType);
    const bool gateOn = P(kGateThr) > -80.0 + 1e-6, compOn = P(kCompThr) < -0.05;
    const bool ext = on(kExtSc) && side != nullptr && sideCh > 0, scEq = on(kScEq);
    const bool gList = on(kGateListen), cList = on(kCompListen);
    const double gThr = P(kGateThr), range = P(kGateRange), mix = P(kCompMix) / 100.0;
    const int holdN = static_cast<int>(P(kGateHold) * 0.001 * fs_);
    const bool protect = on(kProtect) || I(kWidthMode) == 1, rev = on(kReverse);
    const int mon = I(kMonitor), monSel = I(kMonSel), vuSrc = I(kVuSource);
    const bool soloMuted = Registry::get().anySolo() && !on(kSolo);
    muteS_.target = on(kMute) || soloMuted ? 0.0 : 1.0;
    for (int i = 0; i < frames; ++i) {
        double x[2] = {in[0][i], in[nch > 1 ? 1 : 0][i]};
        // ---------------- INPUT
        if (inOn) {
            for (int c = 0; c < 2; ++c) {
                double y = x[c] * trim;
                const auto ci = static_cast<std::size_t>(c);
                y = col_[ci].tick(y);
                if (hum)
                    for (auto& f : hum_[ci]) y = f.tick(y);
                if (hpOn_) y = hp_[ci].tick(y);
                if (lpOn_) y = lp_[ci].tick(y);
                x[c] = y;
            }
        }
        inPk_[0] = std::max(std::fabs(x[0]), inPk_[0] * mFall_);
        inPk_[1] = std::max(std::fabs(x[1]), inPk_[1] * mFall_);
        const double vuIn = 0.5 * (x[0] * x[0] + x[1] * x[1]);
        // ---------------- EQ
        if (eqOn) {
            for (int c = 0; c < 2; ++c) {
                const double pre = x[c];
                double y = pre;
                for (int k = 0; k < 4; ++k)
                    if (eqOn_[static_cast<std::size_t>(k)]) y = eq_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)].tick(y);
                x[c] = eqSolo ? y - pre : y;
            }
        }
        // ---------------- DYNAMICS
        double listen[2] = {0.0, 0.0};
        bool listening = false;
        if (dynOn && !eqSolo) {
            double v[2] = {x[0], x[1]};
            if (st == kMidSide) {
                v[0] = 0.5 * (x[0] + x[1]);
                v[1] = 0.5 * (x[0] - x[1]);
            }
            double key[2] = {v[0], v[1]};
            if (ext) {
                key[0] = side[0][i];
                key[1] = side[sideCh > 1 ? 1 : 0][i];
            }
            const int dets = st == kStereoLinked ? 1 : 2;
            double gk[2], ck[2];
            for (int c = 0; c < 2; ++c) {
                const auto ci = static_cast<std::size_t>(c);
                gk[c] = scEq ? scGateLp_[ci].tick(scGateHp_[ci].tick(key[c])) : key[c];
                ck[c] = scEq ? scComp_[ci].tick(key[c]) : key[c];
            }
            if (gList || cList) {
                listening = true;
                listen[0] = gList ? gk[0] : ck[0];
                listen[1] = gList ? gk[1] : ck[1];
            }
            double gg[2] = {1.0, 1.0}, cg[2] = {1.0, 1.0};
            for (int d = 0; d < dets; ++d) {
                const auto di = static_cast<std::size_t>(d);
                const double gin = dets == 1 ? std::max(std::fabs(gk[0]), std::fabs(gk[1])) : std::fabs(gk[d]);
                const double cin = dets == 1 ? std::max(std::fabs(ck[0]), std::fabs(ck[1])) : std::fabs(ck[d]);
                if (gateOn) {
                    gateEnv_[di] = std::max(gin, gateEnv_[di] * envC_);
                    const double lvl = 20.0 * std::log10(std::max(gateEnv_[di], 1e-9));
                    double tgt = 0.0; // dB
                    if (gt == kGate) {
                        const bool open = lvl > gThr || (gateG_[di] > -3.0 && lvl > gThr - 3.0);
                        if (open) gateHold_[di] = holdN;
                        tgt = open || gateHold_[di]-- > 0 ? 0.0 : -range;
                    } else if (gt == kExpand) {
                        if (lvl > gThr) gateHold_[di] = holdN;
                        tgt = lvl >= gThr || gateHold_[di]-- > 0 ? 0.0 : std::max(-range, lvl - gThr);
                    } else {
                        const bool key = lvl > gThr;
                        if (key) gateHold_[di] = holdN;
                        tgt = key || gateHold_[di]-- > 0 ? -range : 0.0;
                    }
                    gateHold_[di] = std::max(gateHold_[di], 0);
                    // the gain moves in dB: opening at ATTACK, closing at RELEASE (DUCK: the dip is the "closing")
                    const bool opening = gt == kDuck ? tgt < gateG_[di] : tgt > gateG_[di];
                    gateG_[di] += (tgt - gateG_[di]) * (opening ? gAtt_ : gRel_);
                    gg[d] = dbToLin(gateG_[di]);
                }
                if (compOn) {
                    const double grDb = comp_[di].tick(cin * gg[d]);
                    cg[d] = 1.0 + (dbToLin(-grDb) - 1.0) * mix;
                }
            }
            if (dets == 1) {
                gg[1] = gg[0];
                cg[1] = cg[0];
            }
            for (int c = 0; c < 2; ++c) v[c] *= gg[c] * cg[c];
            if (st == kMidSide) {
                x[0] = v[0] + v[1];
                x[1] = v[0] - v[1];
            } else {
                x[0] = v[0];
                x[1] = v[1];
            }
        }
        // ---------------- INSERT
        if (insOn && !eqSolo)
            for (int c = 0; c < 2; ++c) x[c] = insert(c, x[c]);
        if (listening) {
            x[0] = listen[0];
            x[1] = listen[1];
        }
        // ---------------- OUTPUT
        double l = x[0], r = x[1];
        if (outOn) {
            const double wd = widthS_.next();
            if (std::fabs(wd - 1.0) > 1e-9 || protect) {
                const double m = 0.5 * (l + r);
                double s = 0.5 * (l - r);
                if (protect) s = protLp2_.tick(protLp_.tick(s));
                s *= wd;
                l = m + s;
                r = m - s;
            }
            if (rev) std::swap(l, r);
            const double p = panS_.next();
            l *= std::min(1.0, 1.0 - p) * outLS_.next();
            r *= std::min(1.0, 1.0 + p) * outRS_.next();
        }
        const double f = faderS_.next() * muteS_.next();
        l *= f;
        r *= f;
        if (mon == 1 || monSel == kMonM) l = r = 0.5 * (l + r);
        else if (monSel == kMonL) r = l;
        else if (monSel == kMonR) l = r;
        else if (monSel == kMonS) l = r = 0.5 * (l - r);
        outPk_[0] = std::max(std::fabs(l), outPk_[0] * mFall_);
        outPk_[1] = std::max(std::fabs(r), outPk_[1] * mFall_);
        if (std::fabs(l) > 1.0 || std::fabs(r) > 1.0) lamp_ = true;
        const double vuv = vuSrc == 0 ? vuIn : 0.5 * (l * l + r * r);
        vu_ += (vuv - vu_) * vuC_;
        out[0][i] = static_cast<float>(l);
        if (nch > 1) out[1][i] = static_cast<float>(r);
    }
}

void StemCouncilEngine::publish(hem::rack::Telemetry& t) {
    auto db = [](double v) { return static_cast<float>(20.0 * std::log10(std::max(v, 1e-9))); };
    t.set(kTInL, db(inPk_[0]));
    t.set(kTInR, db(inPk_[1]));
    t.set(kTOutL, db(outPk_[0]));
    t.set(kTOutR, db(outPk_[1]));
    t.set(kTVu, static_cast<float>((I(kVuSource) == 2 ? -comp_[0].gr : 10.0 * std::log10(std::max(2.0 * vu_, 1e-18)) + 18.0) + P(kCal)));
    t.set(kTPeakLamp, lamp_ ? 1.0f : 0.0f);
    t.set(kTCompGr, static_cast<float>(comp_[0].gr));
    t.set(kTGateGr, static_cast<float>(gateGrDb()));
    t.set(kTSlot, static_cast<float>(slot_));
    t.set(kTInsGr, static_cast<float>(insGr_));
}

} // namespace hem::stemcouncil
