// HEM MotionField - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MotionFieldEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::motionfield {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr std::array<double, Fdn8::kN> kLineMs{29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.1, 73.3};
constexpr double kMaxDelaySec = 6.5;  // 1/1 at 40 BPM + offset + modulation
int idx(double v) { return static_cast<int>(std::lround(v)); }
} // namespace

// ============================================================ Fdn8
void Fdn8::prepare(double fs) {
    fs_ = fs;
    for (auto& l : line_) l.prepare(static_cast<int>(0.075 * 1.8 * fs) + 8);
    for (auto& a : ap_) a.prepare(static_cast<int>(0.014 * fs) + 4);
    type_ = -1;
    reset();
}
void Fdn8::reset() {
    for (auto& l : line_) l.reset();
    for (auto& a : ap_) a.reset();
    lp_ = {};
}
void Fdn8::set(int type, double rt60, double damp) {
    if (type != type_) {
        type_ = type;
        const double sc = type == kHuge ? 1.8 : 0.55;
        for (int i = 0; i < kN; ++i) len_[static_cast<std::size_t>(i)] = std::max(8, static_cast<int>(std::lround(kLineMs[static_cast<std::size_t>(i)] * 0.001 * sc * fs_)));
        static constexpr std::array<double, 4> kPlateAp{4.7, 3.6, 12.7, 9.3}, kHugeAp{8.3, 12.1, 0.0, 0.0};
        nAp_ = type == kHuge ? 2 : 4;
        for (int i = 0; i < 4; ++i) apLen_[static_cast<std::size_t>(i)] = std::max(1, static_cast<int>((type == kHuge ? kHugeAp : kPlateAp)[static_cast<std::size_t>(i)] * 0.001 * fs_));
        reset();
    }
    for (int i = 0; i < kN; ++i) g_[static_cast<std::size_t>(i)] = std::pow(10.0, -3.0 * len_[static_cast<std::size_t>(i)] / (std::max(0.05, rt60) * fs_));
    const double fc = 18000.0 * std::pow(1500.0 / 18000.0, std::clamp(damp, 0.0, 100.0) / 100.0);
    lpC_ = damp <= 0.0 ? 1.0 : 1.0 - std::exp(-2.0 * kPi * std::min(fc, 0.45 * fs_) / fs_);
}
void Fdn8::tick(double in, double& l, double& r) {
    const double g = type_ == kHuge ? 0.6 : 0.7;
    double x = in;
    for (int i = 0; i < nAp_; ++i) {
        auto& a = ap_[static_cast<std::size_t>(i)];
        const double d = a.tap(apLen_[static_cast<std::size_t>(i)] - 1);
        const double v = x - g * d;
        a.push(static_cast<float>(v));
        x = d + g * v;
    }
    double o[kN], h[kN];
    for (int i = 0; i < kN; ++i) {
        const auto s = static_cast<std::size_t>(i);
        const double y = line_[s].tap(len_[s] - 1);
        lp_[s] += (y - lp_[s]) * lpC_;
        o[i] = lp_[s];
        h[i] = o[i] * g_[s];
    }
    for (int s = 1; s < kN; s <<= 1)
        for (int i = 0; i < kN; i += 2 * s)
            for (int j = i; j < i + s; ++j) {
                const double a = h[j], b = h[j + s];
                h[j] = a + b;
                h[j + s] = a - b;
            }
    constexpr double kNorm = 0.35355339059327373; // 1 / sqrt(8): lossless
    for (int i = 0; i < kN; ++i) line_[static_cast<std::size_t>(i)].push(static_cast<float>(h[i] * kNorm + ((i & 1) ? -x : x)));
    l = 0.5 * (o[0] - o[2] + o[4] - o[6]);
    r = 0.5 * (o[1] - o[3] + o[5] - o[7]);
}

// ============================================================ engine
void MotionFieldEngine::prepare(double fs, int, int) {
    fs_ = fs;
    const auto ps = params(); // not on the audio thread: prepare() only
    for (int k = 0; k < kNumParams; ++k) {
        const auto& p = ps[static_cast<std::size_t>(k)];
        mn_[static_cast<std::size_t>(k)] = p.min;
        mx_[static_cast<std::size_t>(k)] = p.kind == hem::rack::Kind::List ? static_cast<double>(p.items.size() - 1) : p.max;
        log_[static_cast<std::size_t>(k)] = p.kind == hem::rack::Kind::Log;
    }
    chL_.prepare(static_cast<int>(0.032 * fs) + 4);
    chR_.prepare(static_cast<int>(0.032 * fs) + 4);
    dlL_.prepare(static_cast<int>(kMaxDelaySec * fs) + 4);
    dlR_.prepare(static_cast<int>(kMaxDelaySec * fs) + 4);
    pre_.prepare(static_cast<int>(2.01 * fs) + 4);
    fdn_.prepare(fs);
    for (auto* s : {&chDepth_, &chWidth_, &chIn_, &chSend_, &dIn_, &dFb_, &dDepth_, &dSend_, &rIn_, &rWidth_, &wet_, &outG_}) s->setTime(20.0, fs);
    for (auto& s : fxOn_) s.setTime(10.0, fs);
    dTimeL_.setTime(80.0, fs);
    dTimeR_.setTime(80.0, fs);
    rPre_.setTime(80.0, fs);
    pkFall_ = std::exp(-1.0 / (0.3 * fs));
    msC_ = coefFor(10.0, fs);
    counter_ = 0;
    update();
    for (auto* s : {&chDepth_, &chWidth_, &chIn_, &chSend_, &dIn_, &dFb_, &dDepth_, &dSend_, &rIn_, &rWidth_, &wet_, &outG_, &dTimeL_, &dTimeR_, &rPre_})
        s->snap(s->target);
    for (auto& s : fxOn_) s.snap(s.target);
    reset();
}

void MotionFieldEngine::reset() {
    chL_.reset();
    chR_.reset();
    dlL_.reset();
    dlR_.reset();
    pre_.reset();
    fdn_.reset();
    for (auto* b : {&dHp_, &dLp_, &rHp_, &rLp_}) for (auto& q : *b) q.reset();
    chPh_ = {0.0, 0.25, 0.5, 0.75};
    dPh_ = 0.0;
    env_ = ms_ = 0.0;
    pk_[0] = pk_[1] = 0.0;
}

void MotionFieldEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    counter_ = 0; // re-derive at the next sample
}

double MotionFieldEngine::effective(int k) const {
    const int a = std::clamp(idx(P(kAssign)), 0, static_cast<int>(kMorphTargets.size()) - 1);
    if (a == 0 || kMorphTargets[static_cast<std::size_t>(a)] != k) return P(k);
    const double pos = idx(P(kDirection)) == 1 ? 1.0 - pos_ : pos_;
    const double n = std::clamp((P(kRangeMin) + (P(kRangeMax) - P(kRangeMin)) * pos) / 100.0, 0.0, 1.0);
    const auto s = static_cast<std::size_t>(k);
    return log_[s] ? mn_[s] * std::pow(mx_[s] / mn_[s], n) : mn_[s] + (mx_[s] - mn_[s]) * n;
}

void MotionFieldEngine::update() {
    // morph position: the slider, or the input's level (AUTO)
    envA_ = coefFor(P(kMAttack), fs_);
    envR_ = coefFor(P(kMRelease), fs_);
    pos_ = P(kMorphAuto) > 0.5 ? std::clamp(env_ * dbToLin(0.4 * P(kSens)), 0.0, 1.0) : std::clamp(P(kMorph) / 100.0, 0.0, 1.0);
    // chorus
    chIn_.target = dbToLin(E(kChIn));
    chDepth_.target = E(kChIntensity) / 100.0 * 0.006 * fs_;
    chWidth_.target = E(kChWidth) / 100.0;
    chSend_.target = E(kChToDelay) / 100.0;
    // delay
    const double t = P(kDlSync) > 0.5 ? kNoteBeats[static_cast<std::size_t>(std::clamp(idx(P(kDlNote)), 0, 8))] * 60.0 / bpm_ : P(kDlMs) * 0.001;
    const double maxT = (kMaxDelaySec - 0.01) / 1.5;
    dTimeL_.target = std::clamp(t, 0.0005, maxT) * fs_;
    dTimeR_.target = dTimeL_.target * (1.0 + 0.5 * P(kDlLrOffset) / 100.0);
    dIn_.target = dbToLin(E(kDlIn));
    dFb_.target = 0.95 * E(kDlFeedback) / 100.0;
    dDepth_.target = E(kDlModDepth) / 100.0 * 0.003 * fs_;
    dSend_.target = E(kDlToReverb) / 100.0;
    dRate_ = E(kDlModRate);
    const double hp = E(kDlHp), lp = E(kDlLp);
    dHpOn_ = hp > 20.5;
    dLpOn_ = lp < 19999.0;
    if (dHpOn_) dHp_[0].c = dHp_[1].c = bilinear(proto::highPass(0.7071), 2.0 * kPi * hp / fs_);
    if (dLpOn_) dLp_[0].c = dLp_[1].c = bilinear(proto::lowPass(0.7071), 2.0 * kPi * std::min(lp, 0.45 * fs_) / fs_);
    // reverb
    fdn_.set(idx(P(kRvType)), E(kRvDecay), E(kRvDamp));
    rIn_.target = dbToLin(E(kRvIn));
    rPre_.target = E(kRvPredelay) * 0.001 * fs_;
    rWidth_.target = P(kRvWidth) / 100.0;
    const double rhp = E(kRvHp), rlp = E(kRvLp);
    rHpOn_ = rhp > 20.5;
    rLpOn_ = rlp < 19999.0;
    if (rHpOn_) rHp_[0].c = rHp_[1].c = bilinear(proto::highPass(0.7071), 2.0 * kPi * rhp / fs_);
    if (rLpOn_) rLp_[0].c = rLp_[1].c = bilinear(proto::lowPass(0.7071), 2.0 * kPi * std::min(rlp, 0.45 * fs_) / fs_);
    // mix
    wet_.target = E(kWetDry) / 100.0;
    outG_.target = dbToLin(P(kOutput));
    fxOn_[0].target = P(kChOn) > 0.5 ? 1.0 : 0.0;
    fxOn_[1].target = P(kDlOn) > 0.5 ? 1.0 : 0.0;
    fxOn_[2].target = P(kRvOn) > 0.5 ? 1.0 : 0.0;
}

void MotionFieldEngine::queue(int k, double v) {
    p_[static_cast<std::size_t>(k)] = v;
    if (qn_ < static_cast<int>(q_.size())) q_[static_cast<std::size_t>(qn_++)] = {k, v};
    counter_ = 0;
}

void MotionFieldEngine::action(int id) {
    if (id == 3) queue(kMorph, 100.0 - P(kMorph));       // GLOBAL REVERSE
    else if (id == 4) queue(kMorph, 0.0);                // START A
    else if (id == 5) queue(kMorph, 100.0);              // END B
    else if (id == 6) {                                  // RESET PARAM
        queue(kRangeMin, 0.0);
        queue(kRangeMax, 100.0);
        queue(kDirection, 0.0);
    }
}

bool MotionFieldEngine::outputParam(int& index, double& plain) {
    if (qr_ >= qn_) {
        qn_ = qr_ = 0;
        return false;
    }
    index = q_[static_cast<std::size_t>(qr_)].first;
    plain = q_[static_cast<std::size_t>(qr_)].second;
    ++qr_;
    return true;
}

void MotionFieldEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, auto_ = P(kMorphAuto) > 0.5;
    const bool type2 = idx(P(kChType)) == kType2, ping = P(kDlPing) > 0.5;
    const double modOff = P(kDlModOffset) / 360.0;
    static constexpr std::array<double, 4> kBase2{0.016, 0.0185, 0.021, 0.023}, kRate2{0.31, 0.47, 0.62, 0.83}, kPan2{-1.0, -0.33, 0.33, 1.0};
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        if (auto_) {
            // level = RMS over ~10 ms x sqrt 2 (a steady tone reads as its peak, no ripple), then ATTACK / RELEASE
            ms_ += (std::max(x0 * x0, x1 * x1) - ms_) * msC_;
            const double a = std::sqrt(2.0 * ms_);
            env_ += (a - env_) * (a > env_ ? envA_ : envR_);
        }
        if (--counter_ < 0) {
            update();
            counter_ = 31;
        }
        // ---------------- CHORUS
        const double ci = chIn_.next(), dep = chDepth_.next(), w = chWidth_.next(), cs = chSend_.next(), con = fxOn_[0].next();
        const double cFeed = fxOn_[0].target; // a switched-off effect stops listening at once; its output fades out
        chL_.push(static_cast<float>(x0 * ci * cFeed));
        chR_.push(static_cast<float>(x1 * ci * cFeed));
        double cl = 0.0, cr = 0.0;
        if (con > 1e-6) {
            if (!type2) {
                for (int v = 0; v < 2; ++v) {
                    auto& ph = chPh_[static_cast<std::size_t>(v)];
                    ph += 0.6 / fs_;
                    if (ph >= 1.0) ph -= 1.0;
                    const double d = 0.012 * fs_ + dep * (0.5 + 0.5 * std::sin(2.0 * kPi * (ph + 0.5 * v)));
                    const double y = (v == 0 ? chL_ : chR_).tapf(d);
                    const double pan = (v == 0 ? -1.0 : 1.0) * w;
                    cl += y * 0.5 * (1.0 - pan);
                    cr += y * 0.5 * (1.0 + pan);
                }
            } else {
                for (int v = 0; v < 4; ++v) {
                    auto& ph = chPh_[static_cast<std::size_t>(v)];
                    ph += kRate2[static_cast<std::size_t>(v)] / fs_;
                    if (ph >= 1.0) ph -= 1.0;
                    const double d = kBase2[static_cast<std::size_t>(v)] * fs_ + dep * (0.5 + 0.5 * std::sin(2.0 * kPi * ph));
                    const double y = 0.5 * ((v & 1) ? chR_ : chL_).tapf(d);
                    const double pan = kPan2[static_cast<std::size_t>(v)] * w;
                    cl += y * 0.5 * (1.0 - pan);
                    cr += y * 0.5 * (1.0 + pan);
                }
            }
            cl *= con;
            cr *= con;
        }
        // ---------------- DELAY
        const double di = dIn_.next(), fb = dFb_.next(), ddep = dDepth_.next(), ds = dSend_.next(), don = fxOn_[1].next();
        const double tL = dTimeL_.next(), tR = dTimeR_.next();
        dPh_ += dRate_ / fs_;
        if (dPh_ >= 1.0) dPh_ -= 1.0;
        const double mL = ddep * std::sin(2.0 * kPi * dPh_), mR = ddep * std::sin(2.0 * kPi * (dPh_ + modOff));
        const double maxD = static_cast<double>(dlL_.buf.size()) - 3.0;
        const double yL = dlL_.tapf(std::clamp(tL + mL - 1.0, 0.0, maxD)), yR = dlR_.tapf(std::clamp(tR + mR - 1.0, 0.0, maxD));
        const double inL = x0 * di + cl * cs, inR = x1 * di + cr * cs;
        double wL, wR;
        if (ping) {
            wL = 0.5 * (inL + inR) + fb * yR;
            wR = fb * yL;
        } else {
            wL = inL + fb * yL;
            wR = inR + fb * yR;
        }
        if (dHpOn_) { wL = dHp_[0].tick(wL); wR = dHp_[1].tick(wR); }
        if (dLpOn_) { wL = dLp_[0].tick(wL); wR = dLp_[1].tick(wR); }
        dlL_.push(static_cast<float>(wL * fxOn_[1].target));
        dlR_.push(static_cast<float>(wR * fxOn_[1].target));
        const double dl = yL * don, dr = yR * don;
        // ---------------- REVERB
        const double ri = rIn_.next(), rpd = rPre_.next(), rw = rWidth_.next(), ron = fxOn_[2].next();
        pre_.push(static_cast<float>((0.5 * (x0 + x1) * ri + 0.5 * (dl + dr) * ds) * fxOn_[2].target));
        double rl = 0.0, rr = 0.0;
        fdn_.tick(pre_.tapf(std::clamp(rpd, 0.0, static_cast<double>(pre_.buf.size()) - 3.0)), rl, rr);
        const double m = 0.5 * (rl + rr), s = 0.5 * (rl - rr) * rw;
        rl = m + s;
        rr = m - s;
        if (rHpOn_) { rl = rHp_[0].tick(rl); rr = rHp_[1].tick(rr); }
        if (rLpOn_) { rl = rLp_[0].tick(rl); rr = rLp_[1].tick(rr); }
        rl *= ron;
        rr *= ron;
        // ---------------- MIX
        const double wt = wet_.next(), og = outG_.next();
        double o0 = (x0 * (1.0 - wt) + (cl + dl + rl) * wt) * og, o1 = (x1 * (1.0 - wt) + (cr + dr + rr) * wt) * og;
        if (bypass) { o0 = x0; o1 = x1; }
        out[0][i] = static_cast<float>(o0);
        if (nch > 1) out[1][i] = static_cast<float>(o1);
        pk_[0] = std::max(std::fabs(o0), pk_[0] * pkFall_);
        pk_[1] = std::max(std::fabs(o1), pk_[1] * pkFall_);
    }
}

void MotionFieldEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTPeakL, static_cast<float>(20.0 * std::log10(std::max(pk_[0], 1e-9))));
    t.set(kTPeakR, static_cast<float>(20.0 * std::log10(std::max(pk_[1], 1e-9))));
    t.set(kTMorph, static_cast<float>(pos_));
    t.set(kTEnv, static_cast<float>(20.0 * std::log10(std::max(env_, 1e-9))));
}

} // namespace hem::motionfield
