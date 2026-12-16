// HEM ChannelMatrix - modular channel strip engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChannelMatrixEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace hem::cmatrix {

namespace {
constexpr int kChunk = 32;            // control rate: coefficients are re-made every 32 samples
constexpr double kSmoothMs = 25.0;    // knob smoothing of frequencies, gains, Q, thresholds
constexpr double kGainMs = 15.0;      // faders, WIDTH, MIX
constexpr double kRampMs = 10.0;      // ENABLE, POLARITY, LIMITER, LISTEN and BYPASS crossfades
constexpr double kStructMs = 4.0;     // module order / switch changes: fade out, switch, fade in
constexpr double kSatRef = 0.25;      // saturation is level-matched for a -12 dBFS peak
constexpr double kEvenBias = 0.35;
constexpr double kCeiling = 0.96605;  // LIMITER ceiling, -0.3 dBFS
constexpr double kVuRefDb = -18.0;    // 0 VU = -18 dBFS sine
constexpr double kButterQ = 0.70710678118654752;

double dbToLin(double db) noexcept { return std::pow(10.0, db / 20.0); }
double linToDb(double v) noexcept { return 20.0 * std::log10(std::max(v, 1e-12)); }
double chunkCoef(double ms, double fs) noexcept { return 1.0 - std::exp(-static_cast<double>(kChunk) / (ms * 0.001 * fs)); }
double sampleCoef(double ms, double fs) noexcept { return 1.0 - std::exp(-1.0 / (ms * 0.001 * fs)); }
double timeCoef(double ms, double fs) noexcept { return std::exp(-1.0 / (std::max(ms, 0.01) * 0.001 * fs)); }
void toward(double& v, double target, double step) noexcept {
    if (v < target) v = std::min(target, v + step);
    else if (v > target) v = std::max(target, v - step);
}
double logCosh(double u) noexcept {
    const double a = std::abs(u);
    return a + std::log1p(std::exp(-2.0 * a)) - std::numbers::ln2;
}
const double kTanhBias = std::tanh(kEvenBias);

// the four saturation curves and their antiderivatives (first-order anti-derivative anti-aliasing)
double satF(int type, double u) noexcept {
    switch (type) {
    case kSatEven: return std::tanh(u + kEvenBias) - kTanhBias;
    case kSatDense: return u / (1.0 + std::abs(u));
    case kSatExtreme: return std::clamp(u, -1.0, 1.0);
    default: return std::tanh(u);
    }
}
double satFInt(int type, double u) noexcept {
    switch (type) {
    case kSatEven: return logCosh(u + kEvenBias) - u * kTanhBias;
    case kSatDense: {
        const double a = std::abs(u);
        return a - std::log1p(a);
    }
    case kSatExtreme: {
        const double a = std::abs(u);
        return a <= 1.0 ? 0.5 * u * u : a - 0.5;
    }
    default: return logCosh(u);
    }
}
double satK(int type, double pct) noexcept {
    const double a = std::clamp(pct, 0.0, 100.0) / 100.0;
    if (a <= 0.0) return 0.0;
    return type == kSatExtreme ? 1.0 + 15.0 * a : 12.0 * std::pow(a, 1.5);
}
// soft-knee static curve: dB of reduction for a level `over` dB above the threshold
double kneeGr(double over, double slope, double knee) noexcept {
    if (knee <= 0.0) return over > 0.0 ? slope * over : 0.0;
    if (2.0 * over >= knee) return slope * over;
    if (2.0 * over > -knee) return slope * (over + knee / 2.0) * (over + knee / 2.0) / (2.0 * knee);
    return 0.0;
}
} // namespace

ChannelMatrixEngine::ChannelMatrixEngine() {
    for (int c = 0; c < kMaxChannels; ++c) {
        buf_[static_cast<std::size_t>(c)].assign(kBlock, 0.0);
        key_[static_cast<std::size_t>(c)].assign(kBlock, 0.0);
        ext_[static_cast<std::size_t>(c)].assign(kBlock, 0.0);
        tap_[static_cast<std::size_t>(c)].assign(kBlock, 0.0);
        dryIn_[static_cast<std::size_t>(c)].assign(kBlock, 0.0);
        modIn_[static_cast<std::size_t>(c)].assign(kBlock, 0.0);
    }
    ins_.dry.assign(static_cast<std::size_t>(kMaxChannels * kMaxInsertLatency), 0.0);
    bypassRing_.assign(static_cast<std::size_t>(kMaxChannels * kMaxInsertLatency), 0.0);
}

void ChannelMatrixEngine::prepare(double sampleRate, int channels) noexcept {
    fs_ = sampleRate > 1000.0 ? sampleRate : 48000.0;
    channels_ = std::clamp(channels, 1, kMaxChannels);
    coef25_ = chunkCoef(kSmoothMs, fs_);
    coef15_ = sampleCoef(kGainMs, fs_);
    rampStep_ = 1.0 / (kRampMs * 0.001 * fs_);
    structStep_ = 1.0 / (kStructMs * 0.001 * fs_);
    vuCoef_ = sampleCoef(45.0, fs_);
    keyHpC_.highpass(100.0, fs_, kButterQ);
    keyLpC_.lowpass(8000.0, fs_, kButterQ);
    reset();
}

void ChannelMatrixEngine::reset() noexcept {
    pre_.hpS = {};
    pre_.lpS = {};
    pre_.bumpS = {};
    pre_.u1 = {};
    pre_.dc = {};
    pre_.dcX = {};
    eq_.s = {};
    dual_.sigS = {};
    dual_.keyS = {};
    dual_.env = {};
    dual_.gr = {};
    dual_.shelfS = {};
    comp_.scS = {};
    comp_.env = {};
    comp_.gr = {};
    comp_.rms = {};
    comp_.last = {};
    gate_.hpS = {};
    gate_.lpS = {};
    gate_.linkS = {};
    gate_.env = {};
    gate_.gr = {};
    gate_.open = {};
    std::fill(ins_.dry.begin(), ins_.dry.end(), 0.0);
    ins_.pos = 0;
    std::fill(bypassRing_.begin(), bypassRing_.end(), 0.0);
    bypassPos_ = 0;
    keyHpS_ = {};
    keyLpS_ = {};
    limEnv_ = {1.0, 1.0};
    vuA_ = vuB_ = 0.0;
    primed_ = false;
    for (auto& p : inPeak_) p.store(0.0f);
    for (auto& p : outPeak_) p.store(0.0f);
    for (auto& p : bandGr_) p.store(0.0f);
    compGr_.store(0.0f);
    gateGr_.store(0.0f);
    vu_.store(-60.0);
    listening_.store(false);
}

// ------------------------------------------------------------------------------------------------ module switches
bool ChannelMatrixEngine::enabled(int m, const Settings& s) const noexcept {
    switch (m) {
    case kModPre: return s.pre.enable;
    case kModEq: return s.eq.enable;
    case kModDual: return s.dual.enable;
    case kModComp: return s.comp.enable;
    case kModGate: return s.gate.enable;
    default: return s.ins.enable;
    }
}

int ChannelMatrixEngine::modeOf(int m) const noexcept {
    switch (m) {
    case kModPre: return pre_.cfg.mode;
    case kModEq: return eq_.cfg.mode;
    case kModDual: return dual_.cfg.mode;
    case kModComp: return comp_.cfg.mode;
    case kModGate: return gate_.cfg.mode;
    default: return ins_.cfg.mode;
    }
}

bool ChannelMatrixEngine::configDiffers(int m, const Settings& s) const noexcept {
    switch (m) {
    case kModPre: {
        const auto& a = pre_.cfg;
        const auto& b = s.pre;
        return a.mode != b.mode || a.satType != b.satType || (a.hpHz > 0.0) != (b.hpHz > 0.0) || (a.lpHz > 0.0) != (b.lpHz > 0.0) ||
               a.slope != b.slope || a.bump != b.bump;
    }
    case kModEq: {
        if (eq_.cfg.mode != s.eq.mode) return true;
        for (std::size_t i = 0; i < 4; ++i)
            if (eq_.cfg.band[i].type != s.eq.band[i].type) return true;
        return false;
    }
    case kModDual:
        return dual_.cfg.mode != s.dual.mode || dual_.cfg.band[0].type != s.dual.band[0].type || dual_.cfg.band[1].type != s.dual.band[1].type;
    case kModComp: return comp_.cfg.mode != s.comp.mode || comp_.cfg.character != s.comp.character || comp_.cfg.scType != s.comp.scType;
    case kModGate:
        return gate_.cfg.mode != s.gate.mode || gate_.cfg.expand != s.gate.expand || gate_.cfg.scHp != s.gate.scHp || gate_.cfg.scLp != s.gate.scLp ||
               gate_.cfg.link != s.gate.link;
    default: return ins_.cfg.mode != s.ins.mode || ins_.cfg.dryWet != s.ins.dryWet || ins_.cfg.scExt != s.ins.scExt;
    }
}

void ChannelMatrixEngine::configure(int m, const Settings& s) noexcept {
    switch (m) {
    case kModPre:
        pre_.cfg = s.pre;
        pre_.hpS = {};
        pre_.lpS = {};
        pre_.bumpS = {};
        pre_.u1 = {};
        pre_.dc = {};
        pre_.dcX = {};
        updatePre(s, true);
        break;
    case kModEq:
        eq_.cfg = s.eq;
        eq_.s = {};
        updateEq(s, true);
        break;
    case kModDual:
        dual_.cfg = s.dual;
        dual_.sigS = {};
        dual_.keyS = {};
        dual_.env = {};
        dual_.gr = {};
        dual_.shelfS = {};
        updateDual(s, true);
        break;
    case kModComp:
        comp_.cfg = s.comp;
        comp_.scS = {};
        comp_.env = {};
        comp_.gr = {};
        comp_.rms = {};
        comp_.last = {};
        updateComp(s, true);
        break;
    case kModGate:
        gate_.cfg = s.gate;
        gate_.hpS = {};
        gate_.lpS = {};
        gate_.linkS = {};
        gate_.env = {};
        gate_.gr = {};
        gate_.open = {};
        updateComp(s, true); // LINK borrows the compressor's side-chain filter
        updateGate(s, true);
        break;
    default:
        ins_.cfg = s.ins; // the dry delay keeps running: it holds the latency alignment
        ins_.mix.v = std::clamp(s.ins.mixPct, 0.0, 100.0) / 100.0;
        break;
    }
}

// ------------------------------------------------------------------------------------------------ coefficients
void ChannelMatrixEngine::updatePre(const Settings& s, bool snap) noexcept {
    const double c = snap ? 1.0 : coef25_;
    const auto& p = s.pre;
    pre_.hpLog.to(std::log(std::clamp(p.hpHz > 0.0 ? p.hpHz : 20.0, 20.0, 20000.0)), c);
    pre_.lpLog.to(std::log(std::clamp(p.lpHz > 0.0 ? p.lpHz : 20000.0, 20.0, 20000.0)), c);
    pre_.reso.to(std::clamp(p.reso, 0.1, 2.0), c);
    const double kPrev = pre_.k.v;
    pre_.k.to(satK(pre_.cfg.satType, p.satPct), c);
    if (snap || pre_.k.v != kPrev) { // keep a -12 dBFS sine's fundamental at its level
        const double k = pre_.k.v;
        double fund = 0.0;
        constexpr int N = 64;
        for (int i = 0; i < N; ++i) {
            const double sn = std::sin(2.0 * kPi * (i + 0.5) / N);
            fund += satF(pre_.cfg.satType, k * kSatRef * sn) * sn;
        }
        fund *= 2.0 / N;
        pre_.norm = (k > 0.0 && fund > 1e-12) ? kSatRef / fund : 1.0;
    }
    pre_.bumpDb.to(pre_.cfg.bump == 2 ? 4.0 : pre_.cfg.bump == 1 ? 2.0 : 0.0, c);
    const double hp = std::exp(pre_.hpLog.v), lp = std::exp(pre_.lpLog.v), q = pre_.reso.v;
    const auto build = [&](std::array<Biquad, 2>& sec, double hz, bool high) {
        switch (pre_.cfg.slope) {
        case 0: // 6 dB / oct
            high ? sec[0].highpass1(hz, fs_) : sec[0].lowpass1(hz, fs_);
            sec[1].identity();
            break;
        case 1: // 12
            high ? sec[0].highpass(hz, fs_, q) : sec[0].lowpass(hz, fs_, q);
            sec[1].identity();
            break;
        case 2: // 18 (RESONANCE 0.707 = Butterworth: the second-order part has Q 1)
            high ? sec[0].highpass1(hz, fs_) : sec[0].lowpass1(hz, fs_);
            high ? sec[1].highpass(hz, fs_, q / kButterQ) : sec[1].lowpass(hz, fs_, q / kButterQ);
            break;
        default: // 24
            high ? sec[0].highpass(hz, fs_, 0.54119610) : sec[0].lowpass(hz, fs_, 0.54119610);
            high ? sec[1].highpass(hz, fs_, q * 1.30656296 / kButterQ) : sec[1].lowpass(hz, fs_, q * 1.30656296 / kButterQ);
            break;
        }
    };
    build(pre_.hpC, hp, true);
    build(pre_.lpC, lp, false);
    const double bumpHz = pre_.cfg.hpHz > 0.0 ? std::clamp(hp * 1.4, 30.0, 0.4 * fs_) : 60.0;
    pre_.bumpC.peak(bumpHz, fs_, 1.0, pre_.bumpDb.v);
}

void ChannelMatrixEngine::updateEq(const Settings& s, bool snap) noexcept {
    const double c = snap ? 1.0 : coef25_;
    static constexpr double lo[4] = {20.0, 50.0, 500.0, 5000.0}, hi[4] = {500.0, 1000.0, 5000.0, 20000.0};
    for (std::size_t i = 0; i < 4; ++i) {
        const EqBand& b = s.eq.band[i];
        eq_.fLog[i].to(std::log(std::clamp(b.hz, lo[i], hi[i])), c);
        eq_.db[i].to(std::clamp(b.db, -18.0, 18.0), c);
        const int type = eq_.cfg.band[i].type;
        double q = std::clamp(b.q, 0.1, 10.0);
        if (i == 1 || i == 2) q = type == 0 ? 0.5 : type == 1 ? 3.0 : q;
        eq_.q[i].to(q, c);
        const double hz = std::min(std::exp(eq_.fLog[i].v), 0.45 * fs_), g = eq_.db[i].v;
        if (g == 0.0) eq_.c[i].identity();
        else if ((i == 0 || i == 3) && type == 0) (i == 0 ? eq_.c[i].lowShelf(hz, fs_, g, eq_.q[i].v) : eq_.c[i].highShelf(hz, fs_, g, eq_.q[i].v));
        else eq_.c[i].peak(hz, fs_, eq_.q[i].v, g);
    }
}

void ChannelMatrixEngine::updateDual(const Settings& s, bool snap) noexcept {
    const double c = snap ? 1.0 : coef25_;
    for (std::size_t b = 0; b < 2; ++b) {
        const DynBand& d = s.dual.band[b];
        dual_.fLog[b].to(std::log(b == 0 ? std::clamp(d.hz, 20.0, 5000.0) : std::clamp(d.hz, 500.0, 20000.0)), c);
        dual_.thr[b].to(std::clamp(d.threshDb, -60.0, 0.0), c);
        dual_.out[b].to(std::clamp(d.outDb, -24.0, 24.0), c);
        const double hz = std::min(std::exp(dual_.fLog[b].v), 0.45 * fs_);
        for (auto& sec : dual_.c[b]) b == 0 ? sec.lowpass(hz, fs_, kButterQ) : sec.highpass(hz, fs_, kButterQ);
        const double w = 2.0 * kPi * hz / fs_;
        dual_.shCos[b] = std::cos(w);
        dual_.shAl[b] = std::sin(w) / (2.0 * kButterQ);
    }
}

void ChannelMatrixEngine::updateComp(const Settings& s, bool snap) noexcept {
    const double c = snap ? 1.0 : coef25_;
    const auto& p = s.comp;
    comp_.thr.to(std::clamp(p.threshDb, -60.0, 0.0), c);
    comp_.ratio.to(std::clamp(p.ratio, 1.0, 20.0), c);
    comp_.att.to(std::clamp(p.attackMs, 0.1, 200.0), c);
    comp_.rel.to(std::clamp(p.releaseMs, 5.0, 2000.0), c);
    comp_.out.to(std::clamp(p.outDb, -24.0, 24.0), c);
    comp_.scLog.to(std::log(std::clamp(p.scHz, 20.0, 1000.0)), c);
    comp_.scQ.to(std::clamp(p.scQ, 0.1, 10.0), c);
    const double hz = std::exp(comp_.scLog.v), q = comp_.scQ.v;
    switch (comp_.cfg.scType) {
    case kScLowShelf: comp_.scC.lowShelf(hz, fs_, -12.0, q); break;
    case kScBell: comp_.scC.peak(hz, fs_, q, 12.0); break;
    default: comp_.scC.highpass(hz, fs_, q); break;
    }
    if (snap) comp_.mix.v = std::clamp(p.mixPct, 0.0, 100.0) / 100.0;
}

void ChannelMatrixEngine::updateGate(const Settings& s, bool snap) noexcept {
    const double c = snap ? 1.0 : coef25_;
    const auto& p = s.gate;
    gate_.thr.to(std::clamp(p.threshDb, -60.0, 0.0), c);
    gate_.floor.to(std::clamp(p.floorDb, -60.0, 0.0), c);
    gate_.close.to(std::clamp(p.closeDb, -60.0, 0.0), c);
    gate_.att.to(std::clamp(p.attackMs, 0.1, 100.0), c);
    gate_.rel.to(std::clamp(p.releaseMs, 10.0, 2000.0), c);
    gate_.hpLog.to(std::log(std::clamp(p.scHpHz, 20.0, 2000.0)), c);
    gate_.lpLog.to(std::log(std::clamp(p.scLpHz, 1000.0, 20000.0)), c);
    gate_.hpC.highpass(std::exp(gate_.hpLog.v), fs_, kButterQ);
    gate_.lpC.lowpass(std::min(std::exp(gate_.lpLog.v), 0.45 * fs_), fs_, kButterQ);
    gate_.linkC = comp_.scC;
}

// ------------------------------------------------------------------------------------------------ modules
void ChannelMatrixEngine::runPre(double* const* buf, int ch, int n) noexcept {
    const bool hpOn = pre_.cfg.hpHz > 0.0, lpOn = pre_.cfg.lpHz > 0.0, bumpOn = pre_.cfg.bump != 0;
    const int type = pre_.cfg.satType;
    const double k = pre_.k.v;
    const double norm = pre_.norm;
    const double dcCoef = 1.0 - std::exp(-2.0 * kPi * 5.0 / fs_);
    for (int c = 0; c < ch; ++c) {
        double* x = buf[c];
        auto& hpS = pre_.hpS[static_cast<std::size_t>(c)];
        auto& lpS = pre_.lpS[static_cast<std::size_t>(c)];
        double& u1 = pre_.u1[static_cast<std::size_t>(c)];
        for (int i = 0; i < n; ++i) {
            double v = x[i];
            if (hpOn) v = hpS[1].run(pre_.hpC[1], hpS[0].run(pre_.hpC[0], v));
            if (lpOn) v = lpS[1].run(pre_.lpC[1], lpS[0].run(pre_.lpC[0], v));
            if (bumpOn) v = pre_.bumpS[static_cast<std::size_t>(c)].run(pre_.bumpC, v);
            if (k > 0.0) {
                const double u = k * v;
                const double d = u - u1;
                const double f = std::abs(d) > 1e-6 ? (satFInt(type, u) - satFInt(type, u1)) / d : satF(type, 0.5 * (u + u1));
                u1 = u;
                v = f * norm;
                if (type == kSatEven) { // the bias leaves a little DC: a 5 Hz blocker takes it out
                    double& z = pre_.dc[static_cast<std::size_t>(c)];
                    z += dcCoef * (v - z);
                    v -= z;
                }
            } else {
                u1 = 0.0;
            }
            x[i] = v;
        }
    }
}

void ChannelMatrixEngine::runEq(double* const* buf, int ch, int n) noexcept {
    for (int c = 0; c < ch; ++c) {
        double* x = buf[c];
        auto& st = eq_.s[static_cast<std::size_t>(c)];
        for (std::size_t b = 0; b < 4; ++b) {
            if (eq_.db[b].v == 0.0) continue;
            const Biquad& co = eq_.c[b];
            for (int i = 0; i < n; ++i) x[i] = st[b].run(co, x[i]);
        }
    }
}

// DUAL DYNAMICS: each band is a dynamic shelf (BAND 1 a low shelf, BAND 2 a high shelf at FREQ) whose gain is the
// band's gain reduction plus its OUTPUT. The detector hears the band through a 24 dB/oct split filter. A shelf at
// 0 dB is skipped, so a band that is doing nothing leaves the signal bit for bit.
void ChannelMatrixEngine::runDual(double* const* buf, const double* const* key, int ch, int n, bool linked, double* const* tap) noexcept {
    const bool sameKey = key[0] == buf[0];
    double grMax[2] = {0.0, 0.0};
    const double detRel[2] = {timeCoef(30.0, fs_), timeCoef(8.0, fs_)};
    double aC[2], rC[2];
    for (std::size_t b = 0; b < 2; ++b) {
        const int type = dual_.cfg.band[b].type;
        aC[b] = timeCoef(type == kBandLimit ? 0.5 : (b == 0 ? 10.0 : 2.0), fs_);
        rC[b] = timeCoef(type == kBandLimit ? (b == 0 ? 80.0 : 40.0) : (b == 0 ? 150.0 : 80.0), fs_);
    }
    for (int i = 0; i < n; ++i) {
        double sig[2][kMaxChannels]{}, lvl[2][kMaxChannels]{};
        for (std::size_t b = 0; b < 2; ++b) {
            for (int c = 0; c < ch; ++c) {
                auto& ss = dual_.sigS[b][static_cast<std::size_t>(c)];
                sig[b][c] = ss[1].run(dual_.c[b][1], ss[0].run(dual_.c[b][0], buf[c][i]));
                double kv = sig[b][c];
                if (!sameKey) {
                    auto& ks = dual_.keyS[b][static_cast<std::size_t>(c)];
                    kv = ks[1].run(dual_.c[b][1], ks[0].run(dual_.c[b][0], key[c][i]));
                }
                double& env = dual_.env[b][static_cast<std::size_t>(c)];
                env = std::max(std::abs(kv), env * detRel[b]);
                lvl[b][c] = env;
            }
            if (linked && ch == 2) lvl[b][0] = lvl[b][1] = std::max(lvl[b][0], lvl[b][1]);
        }
        for (std::size_t b = 0; b < 2; ++b) {
            const int type = dual_.cfg.band[b].type;
            const double thr = dual_.thr[b].v, outDb = dual_.out[b].v;
            for (int c = 0; c < ch; ++c) {
                const double ldb = linToDb(lvl[b][c]);
                double target = 0.0;
                if (type == kBandComp) target = kneeGr(ldb - thr, 0.75, 6.0);
                else if (type == kBandLimit) target = kneeGr(ldb - thr, 1.0, 0.0);
                else target = std::clamp(thr - ldb, 0.0, 40.0); // EXPAND 1:2 under the threshold
                double& gr = dual_.gr[b][static_cast<std::size_t>(c)];
                const double co = type == kBandExpand ? (target < gr ? aC[b] : rC[b]) : (target > gr ? aC[b] : rC[b]);
                gr = co * gr + (1.0 - co) * target;
                if (gr < 1e-7) gr = 0.0;
                grMax[b] = std::max(grMax[b], gr);
                const double gDb = outDb - gr;
                auto& st = dual_.shelfS[b][static_cast<std::size_t>(c)];
                if (gDb == 0.0) {
                    st.clear();
                } else {
                    const double A = std::pow(10.0, gDb / 40.0), cw = dual_.shCos[b], sa = 2.0 * std::sqrt(A) * dual_.shAl[b];
                    Biquad q;
                    if (b == 0) {
                        const double nn = 1.0 / ((A + 1.0) + (A - 1.0) * cw + sa);
                        q.b0 = A * ((A + 1.0) - (A - 1.0) * cw + sa) * nn;
                        q.b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cw) * nn;
                        q.b2 = A * ((A + 1.0) - (A - 1.0) * cw - sa) * nn;
                        q.a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cw) * nn;
                        q.a2 = ((A + 1.0) + (A - 1.0) * cw - sa) * nn;
                    } else {
                        const double nn = 1.0 / ((A + 1.0) - (A - 1.0) * cw + sa);
                        q.b0 = A * ((A + 1.0) + (A - 1.0) * cw + sa) * nn;
                        q.b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw) * nn;
                        q.b2 = A * ((A + 1.0) + (A - 1.0) * cw - sa) * nn;
                        q.a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cw) * nn;
                        q.a2 = ((A + 1.0) - (A - 1.0) * cw - sa) * nn;
                    }
                    buf[c][i] = st.run(q, buf[c][i]);
                }
                if (tap && dual_.cfg.band[b].listen) tap[c][i] = sig[b][c] * dbToLin(gDb);
            }
        }
    }
    for (std::size_t b = 0; b < 2; ++b)
        if (grMax[b] > bandGr_[b].load(std::memory_order_relaxed)) bandGr_[b].store(static_cast<float>(grMax[b]), std::memory_order_relaxed);
}

void ChannelMatrixEngine::runComp(double* const* buf, const double* const* key, int ch, int n, bool linked, double* const* tap) noexcept {
    const int chr = comp_.cfg.character;
    const double knee = chr == kCharFet ? 0.0 : chr == kCharOpt ? 10.0 : chr == kCharSoft ? 12.0 : 2.0;
    const double slope = 1.0 - 1.0 / comp_.ratio.v;
    const double attMs = comp_.att.v * (chr == kCharFet ? 0.3 : 1.0);
    const double relMs = comp_.rel.v * (chr == kCharFet ? 0.6 : 1.0);
    const double aC = timeCoef(attMs, fs_);
    const double thr = comp_.thr.v, og = dbToLin(comp_.out.v);
    const double rmsC = sampleCoef(10.0, fs_);
    const bool feedback = chr == kCharOpt && !extKeyNow_; // OPT listens to its own output
    const double mixTarget = std::clamp(comp_.cfg.mixPct, 0.0, 100.0) / 100.0;
    double grMax = 0.0;
    for (int i = 0; i < n; ++i) {
        double lv[kMaxChannels]{};
        for (int c = 0; c < ch; ++c) {
            const double raw = feedback ? comp_.last[static_cast<std::size_t>(c)] : key[c][i];
            const double kv = comp_.scS[static_cast<std::size_t>(c)].run(comp_.scC, raw);
            if (tap && comp_.cfg.listen) tap[c][i] = kv;
            if (chr == kCharSoft) {
                double& r = comp_.rms[static_cast<std::size_t>(c)];
                r += rmsC * (kv * kv - r);
                lv[c] = linToDb(std::sqrt(2.0 * r));
            } else {
                lv[c] = linToDb(std::abs(kv));
            }
        }
        if (linked && ch == 2) lv[0] = lv[1] = std::max(lv[0], lv[1]);
        comp_.mix.to(mixTarget, coef15_);
        for (int c = 0; c < ch; ++c) {
            const double target = kneeGr(lv[c] - thr, slope, knee);
            double& gr = comp_.gr[static_cast<std::size_t>(c)];
            const double rC = timeCoef(chr == kCharOpt ? relMs * (1.0 + gr / 6.0) : relMs, fs_);
            const double co = target > gr ? aC : rC;
            gr = co * gr + (1.0 - co) * target;
            grMax = std::max(grMax, gr);
            const double x = buf[c][i];
            double y = x * dbToLin(-gr);
            if (chr == kCharFet) { // the FET's gain stage adds a little grit as it works
                const double amt = std::min(1.0, gr / 12.0);
                y += amt * (std::tanh(1.2 * y) / 1.2 - y);
            }
            comp_.last[static_cast<std::size_t>(c)] = y;
            buf[c][i] = (x + comp_.mix.v * (y - x)) * og;
        }
    }
    if (grMax > compGr_.load(std::memory_order_relaxed)) compGr_.store(static_cast<float>(grMax), std::memory_order_relaxed);
}

void ChannelMatrixEngine::runGate(double* const* buf, const double* const* key, int ch, int n, bool linked, double* const* tap) noexcept {
    const bool link = gate_.cfg.link, hp = gate_.cfg.scHp, lp = gate_.cfg.scLp, expand = gate_.cfg.expand;
    const double thr = gate_.thr.v, closeAt = std::min(gate_.close.v, gate_.thr.v), range = -gate_.floor.v;
    const double aC = timeCoef(gate_.att.v, fs_), rC = timeCoef(gate_.rel.v, fs_), detRel = timeCoef(5.0, fs_);
    double grMax = 0.0;
    for (int i = 0; i < n; ++i) {
        double lv[kMaxChannels]{};
        for (int c = 0; c < ch; ++c) {
            double kv = key[c][i];
            if (link) {
                kv = gate_.linkS[static_cast<std::size_t>(c)].run(gate_.linkC, kv);
            } else {
                if (hp) kv = gate_.hpS[static_cast<std::size_t>(c)].run(gate_.hpC, kv);
                if (lp) kv = gate_.lpS[static_cast<std::size_t>(c)].run(gate_.lpC, kv);
            }
            if (tap && gate_.cfg.listen) tap[c][i] = kv;
            double& env = gate_.env[static_cast<std::size_t>(c)];
            env = std::max(std::abs(kv), env * detRel);
            lv[c] = linToDb(env);
        }
        if (linked && ch == 2) lv[0] = lv[1] = std::max(lv[0], lv[1]);
        for (int c = 0; c < ch; ++c) {
            double target;
            if (expand) {
                target = std::clamp(thr - lv[c], 0.0, range);
            } else {
                bool& open = gate_.open[static_cast<std::size_t>(c)];
                if (!open && lv[c] > thr) open = true;
                else if (open && lv[c] < closeAt) open = false;
                target = open ? 0.0 : range;
            }
            double& gr = gate_.gr[static_cast<std::size_t>(c)];
            const double co = target < gr ? aC : rC; // opening uses ATTACK, closing RELEASE
            gr = co * gr + (1.0 - co) * target;
            grMax = std::max(grMax, gr);
            buf[c][i] *= dbToLin(-gr);
        }
    }
    if (grMax > gateGr_.load(std::memory_order_relaxed)) gateGr_.store(static_cast<float>(grMax), std::memory_order_relaxed);
}

void ChannelMatrixEngine::runInsert(double* const* buf, int n, InsertHook* hook, const double* const* extKey, double* const* tap) noexcept {
    // buf in: the module input (both channels). Out: the insert result, latency-aligned with its own dry.
    const int L = latency_;
    const int N = kMaxInsertLatency;
    double* dry[2] = {dryIn_[0].data(), dryIn_[1].data()};
    for (int i = 0; i < n; ++i) {
        for (int c = 0; c < 2; ++c) {
            const double x = buf[std::min(c, channels_ - 1)][i];
            ins_.dry[static_cast<std::size_t>(c * N + ins_.pos)] = x;
            dry[c][i] = ins_.dry[static_cast<std::size_t>(c * N + ((ins_.pos - L + N) % N))];
        }
        ins_.pos = (ins_.pos + 1) % N;
    }
    ModuleFade& f = fade_[kModInsert];
    const double target = ins_.cfg.enable ? 1.0 : 0.0;
    if (f.wet <= 0.0 && target <= 0.0) {
        for (int c = 0; c < channels_; ++c) std::memcpy(buf[c], dry[c], static_cast<std::size_t>(n) * sizeof(double));
        return;
    }
    const bool ms = ins_.cfg.mode == kModeMs && channels_ == 2;
    double* io[2] = {modIn_[0].data(), modIn_[1].data()};
    for (int i = 0; i < n; ++i) {
        const double l = buf[0][i], r = channels_ == 2 ? buf[1][i] : l;
        if (ms) io[0][i] = io[1][i] = 0.5 * (l + r);
        else {
            io[0][i] = l;
            io[1][i] = r;
        }
    }
    const double* sc[2] = {extKey ? extKey[0] : key_[0].data(), extKey ? extKey[1] : key_[1].data()};
    if (!extKey) { // MAIN: the insert's side-chain hears the strip's own signal at this point
        for (int i = 0; i < n; ++i) {
            key_[0][static_cast<std::size_t>(i)] = buf[0][i];
            key_[1][static_cast<std::size_t>(i)] = channels_ == 2 ? buf[1][i] : buf[0][i];
        }
    }
    hook->process(io, n, sc);
    const double mixTarget = ins_.cfg.dryWet ? std::clamp(ins_.cfg.mixPct, 0.0, 100.0) / 100.0 : 1.0;
    for (int i = 0; i < n; ++i) {
        double w[2];
        if (ms) {
            const double mid = 0.5 * (io[0][i] + io[1][i]), side = 0.5 * (dry[0][i] - dry[1][i]);
            w[0] = mid + side;
            w[1] = mid - side;
        } else {
            w[0] = io[0][i];
            w[1] = io[1][i];
        }
        ins_.mix.to(mixTarget, coef15_);
        toward(f.wet, target, rampStep_);
        for (int c = 0; c < channels_; ++c) {
            const double d = dry[c][i];
            if (tap && ins_.cfg.listen) tap[c][i] = w[c] - d;
            const double y = ins_.mix.v >= 1.0 ? w[c] : d + ins_.mix.v * (w[c] - d);
            buf[c][i] = f.wet >= 1.0 ? y : d + f.wet * (y - d);
        }
    }
}

void ChannelMatrixEngine::runModule(int m, int n, const Settings& s, InsertHook* hook, bool haveExt) noexcept {
    ModuleFade& f = fade_[static_cast<std::size_t>(m)];
    double* buf[2] = {buf_[0].data(), buf_[1].data()};
    const bool extKey = s.keyExternal && haveExt;
    // the first module in the chain whose LISTEN is on feeds the output
    bool wantsTap = false;
    switch (m) {
    case kModDual: wantsTap = s.dual.band[0].listen || s.dual.band[1].listen; break;
    case kModComp: wantsTap = s.comp.listen; break;
    case kModGate: wantsTap = s.gate.listen; break;
    case kModInsert: wantsTap = s.ins.listen; break;
    default: break;
    }
    if (m == kModInsert) {
        if (!hook) return;
        if (f.wet <= 0.0 && configDiffers(m, s)) configure(m, s);
        if (configDiffers(m, s)) { // fade the insert out, switch, fade back in
            ins_.cfg.enable = false;
        } else {
            ins_.cfg.enable = s.ins.enable;
        }
        ins_.cfg.listen = s.ins.listen;
        ins_.cfg.mixPct = s.ins.mixPct;
        double* tp[2] = {tap_[0].data(), tap_[1].data()};
        const bool takeTap = wantsTap && !tapTaken_ && enabled(m, s);
        double* ek[2] = {ext_[0].data(), ext_[1].data()};
        runInsert(buf, n, hook, (ins_.cfg.scExt && haveExt) ? ek : nullptr, takeTap ? tp : nullptr);
        if (takeTap) tapTaken_ = true;
        return;
    }
    if (f.wet <= 0.0 && (!f.configured || configDiffers(m, s))) {
        configure(m, s);
        f.configured = true;
    }
    const bool differs = configDiffers(m, s); // a switch changed: fade this module out, switch, fade back in
    const double target = (enabled(m, s) && !differs) ? 1.0 : 0.0;
    if (f.wet <= 0.0 && target <= 0.0) return;
    // keep the module's input for its ENABLE / switch crossfade
    for (int c = 0; c < channels_; ++c) std::memcpy(modIn_[static_cast<std::size_t>(c)].data(), buf[c], static_cast<std::size_t>(n) * sizeof(double));
    const int mode = modeOf(m);
    const bool ms = mode == kModeMs && channels_ == 2;
    const int mch = ms ? 1 : channels_;
    double* side = dryIn_[1].data();
    if (ms) {
        for (int i = 0; i < n; ++i) {
            const double l = buf[0][i], r = buf[1][i];
            buf[0][i] = 0.5 * (l + r);
            side[i] = 0.5 * (l - r);
        }
    }
    // the key: the module's own input (internal) or the EXT SIDECHAIN key, in the module's domain
    double* key[2] = {buf[0], buf[1]};
    if (m == kModDual || m == kModComp || m == kModGate) {
        if (extKey) {
            key[0] = key_[0].data();
            key[1] = key_[1].data();
            for (int i = 0; i < n; ++i) {
                if (ms) key[0][i] = 0.5 * (ext_[0][static_cast<std::size_t>(i)] + ext_[1][static_cast<std::size_t>(i)]);
                else
                    for (int c = 0; c < mch; ++c) key[c][i] = ext_[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
            }
        } else if (m == kModComp || m == kModGate) { // the module changes buf as it runs: the key is a copy of its input
            key[0] = key_[0].data();
            key[1] = key_[1].data();
            for (int c = 0; c < mch; ++c) std::memcpy(key[c], buf[c], static_cast<std::size_t>(n) * sizeof(double));
        }
    }
    const bool takeTap = wantsTap && !tapTaken_ && target > 0.0;
    extKeyNow_ = extKey;
    double* tp[2] = {tap_[0].data(), tap_[1].data()};
    const bool linked = mode == kModeStereo;
    for (int o = 0; o < n; o += kChunk) {
        const int len = std::min(kChunk, n - o);
        double* b[2] = {buf[0] + o, buf[1] + o};
        const double* k[2] = {key[0] + o, key[1] + o};
        double* t[2] = {tp[0] + o, tp[1] + o};
        switch (m) {
        case kModPre:
            updatePre(s, false);
            runPre(b, mch, len);
            break;
        case kModEq:
            updateEq(s, false);
            runEq(b, mch, len);
            break;
        case kModDual:
            updateDual(s, false);
            runDual(b, k, mch, len, linked, takeTap ? t : nullptr);
            break;
        case kModComp:
            updateComp(s, false);
            runComp(b, k, mch, len, linked, takeTap ? t : nullptr);
            break;
        default:
            updateComp(s, false); // the gate's LINK uses the compressor's side-chain filter
            updateGate(s, false);
            runGate(b, k, mch, len, linked, takeTap ? t : nullptr);
            break;
        }
    }
    if (takeTap) {
        if (ms) std::memcpy(tp[1], tp[0], static_cast<std::size_t>(n) * sizeof(double));
        tapTaken_ = true;
    }
    if (ms) {
        for (int i = 0; i < n; ++i) {
            const double mid = buf[0][i];
            buf[0][i] = mid + side[i];
            buf[1][i] = mid - side[i];
        }
    }
    // ENABLE / switch crossfade with the module's input
    if (f.wet >= 1.0 && target >= 1.0) return;
    for (int i = 0; i < n; ++i) {
        toward(f.wet, target, differs ? structStep_ : rampStep_);
        for (int c = 0; c < channels_; ++c) {
            const double x = modIn_[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)];
            buf[c][i] = f.wet <= 0.0 ? x : x + f.wet * (buf[c][i] - x);
        }
    }
    if (f.wet <= 0.0) f.configured = false;
}

// ------------------------------------------------------------------------------------------------ process
void ChannelMatrixEngine::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s, const float* const* sc,
                                  int scChannels, InsertHook* hook) noexcept {
    const int ch = std::clamp(channels, 1, kMaxChannels);
    if (ch != channels_) channels_ = ch;
    if (!primed_) {
        for (int m = 0; m < kNumModules; ++m) {
            configure(m, s);
            fade_[static_cast<std::size_t>(m)].wet = enabled(m, s) ? 1.0 : 0.0;
            fade_[static_cast<std::size_t>(m)].configured = true;
        }
        order_ = s.order;
        structGain_ = 1.0;
        inGain_.v = std::clamp(s.inputGain, 0.0, 8.0);
        outGain_.v = std::clamp(s.outputGain, 0.0, 8.0);
        width_.v = std::clamp(s.widthPct, 0.0, 200.0) / 100.0;
        polMix_ = s.polarity ? 1.0 : 0.0;
        limMix_ = s.limiter ? 1.0 : 0.0;
        by_ = s.bypass ? 1.0 : 0.0;
        monitor_ = s.monitor;
        monMix_ = 1.0;
        listenMix_ = 0.0;
        primed_ = true;
    }
    const bool haveExt = sc && scChannels > 0 && sc[0];
    latency_ = hook ? std::clamp(hook->latency(), 0, kMaxInsertLatency - 1) : 0;
    const int N = kMaxInsertLatency;
    float inPk[2] = {0.0f, 0.0f}, outPk[2] = {0.0f, 0.0f};
    const double vuRef = 2.0 / kPi * dbToLin(kVuRefDb);
    bool anyTap = false;
    for (int off = 0; off < frames; off += kBlock) {
        const int n = std::min(kBlock, frames - off);
        // order change: fade out, switch (between blocks), fade in
        const bool orderDiffers = s.order != order_;
        if (orderDiffers && structGain_ <= 0.0) order_ = s.order;
        // input fader, bypass delay line
        double* bp[2] = {buf_[0].data(), buf_[1].data()};
        for (int i = 0; i < n; ++i) {
            inGain_.to(std::clamp(s.inputGain, 0.0, 8.0), coef15_);
            for (int c = 0; c < ch; ++c) {
                const double x = in[c][off + i];
                bypassRing_[static_cast<std::size_t>(c * N + bypassPos_)] = x;
                const double v = x * inGain_.v;
                bp[c][i] = v;
                inPk[c] = std::max(inPk[c], static_cast<float>(std::abs(v)));
            }
            bypassPos_ = (bypassPos_ + 1) % N;
            if (s.vuSource == kVuIn) {
                const double a = ch == 2 ? 0.5 * std::abs(bp[0][i] + bp[1][i]) : std::abs(bp[0][i]);
                vuA_ += vuCoef_ * (a - vuA_);
                vuB_ += vuCoef_ * (vuA_ - vuB_);
            }
        }
        // EXT SIDECHAIN key
        if (haveExt) {
            for (int i = 0; i < n; ++i) {
                const double l = sc[0][off + i], r = scChannels > 1 && sc[1] ? sc[1][off + i] : l;
                double k0 = l, k1 = r;
                switch (s.keyChannel) {
                case kKeyL: k0 = k1 = l; break;
                case kKeyR: k0 = k1 = r; break;
                case kKeyM: k0 = k1 = 0.5 * (l + r); break;
                case kKeyS: k0 = k1 = 0.5 * (l - r); break;
                default: break;
                }
                if (s.keyHp) {
                    k0 = keyHpS_[0].run(keyHpC_, k0);
                    k1 = keyHpS_[1].run(keyHpC_, k1);
                }
                if (s.keyLp) {
                    k0 = keyLpS_[0].run(keyLpC_, k0);
                    k1 = keyLpS_[1].run(keyLpC_, k1);
                }
                ext_[0][static_cast<std::size_t>(i)] = k0;
                ext_[1][static_cast<std::size_t>(i)] = k1;
            }
        }
        // the modules
        tapTaken_ = false;
        for (auto& t : tap_) std::fill(t.begin(), t.begin() + n, 0.0);
        for (int k = 0; k < kNumModules; ++k) runModule(order_[static_cast<std::size_t>(k)], n, s, hook, haveExt);
        anyTap = anyTap || tapTaken_;
        // MASTER
        const double relC = timeCoef(50.0, fs_);
        const double structTarget = (s.order != order_) ? 0.0 : 1.0;
        for (int i = 0; i < n; ++i) {
            double v[2] = {bp[0][i], ch == 2 ? bp[1][i] : bp[0][i]};
            width_.to(std::clamp(s.widthPct, 0.0, 200.0) / 100.0, coef15_);
            if (ch == 2 && width_.v != 1.0) {
                const double m = 0.5 * (v[0] + v[1]), sd = 0.5 * (v[0] - v[1]) * width_.v;
                v[0] = m + sd;
                v[1] = m - sd;
            }
            toward(polMix_, s.polarity ? 1.0 : 0.0, rampStep_);
            if (polMix_ > 0.0)
                for (int c = 0; c < ch; ++c) v[c] *= 1.0 - 2.0 * polMix_;
            outGain_.to(std::clamp(s.outputGain, 0.0, 8.0), coef15_);
            for (int c = 0; c < ch; ++c) v[c] *= outGain_.v;
            // LISTEN replaces the strip's output (crossfaded, then through the limiter for safety)
            toward(listenMix_, tapTaken_ ? 1.0 : 0.0, rampStep_);
            if (listenMix_ > 0.0)
                for (int c = 0; c < ch; ++c) v[c] += listenMix_ * (tap_[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] - v[c]);
            // LIMITER: instant attack, 50 ms release, -0.3 dBFS ceiling, stereo linked
            toward(limMix_, s.limiter ? 1.0 : 0.0, rampStep_);
            if (limMix_ > 0.0) {
                const double pk = ch == 2 ? std::max(std::abs(v[0]), std::abs(v[1])) : std::abs(v[0]);
                const double t = pk > kCeiling ? kCeiling / pk : 1.0;
                double& e = limEnv_[0];
                e = t < e ? t : e + (1.0 - relC) * (t - e);
                const double g = limMix_ >= 1.0 ? e : 1.0 + limMix_ * (e - 1.0);
                for (int c = 0; c < ch; ++c) v[c] *= g;
            }
            for (int c = 0; c < ch; ++c) outPk[c] = std::max(outPk[c], static_cast<float>(std::abs(v[c])));
            if (s.vuSource == kVuOut) {
                const double a = ch == 2 ? 0.5 * std::abs(v[0] + v[1]) : std::abs(v[0]);
                vuA_ += vuCoef_ * (a - vuA_);
                vuB_ += vuCoef_ * (vuA_ - vuB_);
            }
            // MONITOR (fade out, switch, fade in)
            if (s.monitor != monitor_) {
                toward(monMix_, 0.0, structStep_);
                if (monMix_ <= 0.0) monitor_ = s.monitor;
            } else {
                toward(monMix_, 1.0, structStep_);
            }
            if (ch == 2 && monitor_ != kMonStereo) {
                const double l = v[0], r = v[1];
                switch (monitor_) {
                case kMonMono:
                case kMonM: v[0] = v[1] = 0.5 * (l + r); break;
                case kMonL: v[0] = v[1] = l; break;
                case kMonR: v[0] = v[1] = r; break;
                case kMonS: v[0] = v[1] = 0.5 * (l - r); break;
                default: break;
                }
            }
            if (monMix_ < 1.0)
                for (int c = 0; c < ch; ++c) v[c] *= monMix_;
            toward(structGain_, structTarget, structStep_);
            if (structGain_ < 1.0)
                for (int c = 0; c < ch; ++c) v[c] *= structGain_;
            // MASTER BYPASS: the untouched input, delayed by the insert's latency so the timing never jumps
            toward(by_, s.bypass ? 1.0 : 0.0, rampStep_);
            const int rd = ((bypassPos_ - n + i - latency_) % N + 2 * N) % N;
            for (int c = 0; c < ch; ++c) {
                const double d = bypassRing_[static_cast<std::size_t>(c * N + rd)];
                const double y = by_ <= 0.0 ? v[c] : by_ >= 1.0 ? d : v[c] + by_ * (d - v[c]);
                out[c][off + i] = static_cast<float>(y);
            }
        }
        if (s.vuSource == kVuGr) {
            double gr = std::max(std::max(dual_.gr[0][0], dual_.gr[0][ch - 1]), std::max(dual_.gr[1][0], dual_.gr[1][ch - 1]));
            gr += std::max(comp_.gr[0], comp_.gr[static_cast<std::size_t>(ch - 1)]) + std::max(gate_.gr[0], gate_.gr[static_cast<std::size_t>(ch - 1)]);
            const double a = vuRef * dbToLin(-gr); // the needle reads the reduction: 0 VU = none
            const double cBlock = 1.0 - std::pow(1.0 - vuCoef_, n);
            vuA_ += cBlock * (a - vuA_);
            vuB_ += cBlock * (vuA_ - vuB_);
        }
    }
    for (int c = 0; c < 2; ++c) {
        const float ip = inPk[std::min(c, ch - 1)], op = outPk[std::min(c, ch - 1)];
        if (ip > inPeak_[static_cast<std::size_t>(c)].load(std::memory_order_relaxed)) inPeak_[static_cast<std::size_t>(c)].store(ip, std::memory_order_relaxed);
        if (op > outPeak_[static_cast<std::size_t>(c)].load(std::memory_order_relaxed)) outPeak_[static_cast<std::size_t>(c)].store(op, std::memory_order_relaxed);
    }
    vu_.store(linToDb(vuB_ / vuRef) + std::clamp(s.vuCalDb, -24.0, 24.0), std::memory_order_relaxed);
    listening_.store(anyTap, std::memory_order_relaxed);
}

float ChannelMatrixEngine::takeInputPeak(int ch) noexcept { return inPeak_[static_cast<std::size_t>(std::clamp(ch, 0, 1))].exchange(0.0f, std::memory_order_relaxed); }
float ChannelMatrixEngine::takeOutputPeak(int ch) noexcept { return outPeak_[static_cast<std::size_t>(std::clamp(ch, 0, 1))].exchange(0.0f, std::memory_order_relaxed); }
float ChannelMatrixEngine::takeBandGrDb(int band) noexcept { return bandGr_[static_cast<std::size_t>(std::clamp(band, 0, 1))].exchange(0.0f, std::memory_order_relaxed); }
float ChannelMatrixEngine::takeCompGrDb() noexcept { return compGr_.exchange(0.0f, std::memory_order_relaxed); }
float ChannelMatrixEngine::takeGateGrDb() noexcept { return gateGr_.exchange(0.0f, std::memory_order_relaxed); }

double ChannelMatrixEngine::preFilterMagnitudeDb(double f) const noexcept {
    double db = 0.0;
    if (pre_.cfg.hpHz > 0.0) db += pre_.hpC[0].magnitudeDb(f, fs_) + pre_.hpC[1].magnitudeDb(f, fs_);
    if (pre_.cfg.lpHz > 0.0) db += pre_.lpC[0].magnitudeDb(f, fs_) + pre_.lpC[1].magnitudeDb(f, fs_);
    if (pre_.cfg.bump != 0) db += pre_.bumpC.magnitudeDb(f, fs_);
    return db;
}

double ChannelMatrixEngine::eqMagnitudeDb(double f) const noexcept {
    double db = 0.0;
    for (std::size_t b = 0; b < 4; ++b)
        if (eq_.db[b].v != 0.0) db += eq_.c[b].magnitudeDb(f, fs_);
    return db;
}

} // namespace hem::cmatrix
