// HEM ChamberPlate - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChamberPlateEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::chamberplate {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kMaxTapeS = 1.05;
constexpr std::array<int, 8> kChamberLines = {1031, 1327, 1523, 1871, 2053, 2311, 2539, 2803};
constexpr std::array<int, 8> kPlateLines = {887, 1061, 1229, 1427, 1619, 1847, 2087, 2311};
constexpr double kRoomScale[3] = {0.55, 1.0, 1.6}, kRoomRt[3] = {0.9, 1.6, 2.6}, kRoomDamp[3] = {9000.0, 7000.0, 5500.0};
constexpr double kPlateScale[4] = {0.7, 1.0, 1.3, 1.15}, kPlateRt[4] = {1.4, 2.2, 3.4, 2.8}, kPlateDamp[4] = {11000.0, 6500.0, 4500.0, 9000.0};
constexpr double kErMs[2][6] = {{7.1, 11.3, 17.9, 23.7, 31.3, 41.9}, {8.3, 13.1, 19.7, 27.1, 35.9, 44.3}};
// wet level calibration: a steady signal into the stage comes back at about its own level (tests: *_wet_level)
constexpr double kChamberCal = 2.0, kPlateCal = 2.29;
Coefs w(Proto p, double f, double fs) { return bilinear(p, 2.0 * kPi * std::clamp(f, 5.0, 0.45 * fs) / fs); }
Coefs passCoefs() { return Coefs{}; }
inline double sat(double x, double drive) {
    if (drive <= 0.0) return x;
    const double g = 0.35 * drive;
    return std::tanh(g * x) / g;
}
int idx(double v) { return static_cast<int>(std::lround(v)); }
} // namespace

// ------------------------------------------------------------------------------------------------- Fdn8
void Fdn8::prepare(double fs, double maxScale, const std::array<int, kN>& base48k) {
    fs_ = fs;
    for (int k = 0; k < kN; ++k) {
        const std::size_t s = static_cast<std::size_t>(k);
        base_[s] = base48k[s];
        line_[s].prepare(static_cast<int>(base48k[s] * fs / 48000.0 * maxScale) + 4);
        len_[s] = std::max(16, static_cast<int>(std::lround(base48k[s] * fs / 48000.0)));
    }
    set(1.0, 2.0, 8000.0);
}
void Fdn8::reset() {
    for (auto& l : line_) l.reset();
    lp_ = {};
}
void Fdn8::set(double scale, double rt60, double dampHz) {
    for (int k = 0; k < kN; ++k) {
        const std::size_t s = static_cast<std::size_t>(k);
        len_[s] = std::clamp(static_cast<int>(std::lround(base_[s] * fs_ / 48000.0 * scale)), 16, static_cast<int>(line_[s].buf.size()) - 2);
        g_[s] = std::pow(10.0, -3.0 * len_[s] / (std::max(0.05, rt60) * fs_));
    }
    c_ = 1.0 - std::exp(-2.0 * kPi * std::min(dampHz, 0.45 * fs_) / fs_);
}
void Fdn8::tick(double x, double& l, double& r) {
    double o[kN], h[kN];
    for (int k = 0; k < kN; ++k) {
        const std::size_t s = static_cast<std::size_t>(k);
        lp_[s] += (line_[s].tap(len_[s] - 1) - lp_[s]) * c_;
        o[k] = h[k] = lp_[s] * g_[s];
    }
    for (int s = 1; s < kN; s <<= 1)
        for (int k = 0; k < kN; k += 2 * s)
            for (int j = k; j < k + s; ++j) {
                const double a = h[j], b = h[j + s];
                h[j] = a + b;
                h[j + s] = a - b;
            }
    constexpr double kNorm = 0.35355339059327373; // 1 / sqrt(8): lossless
    for (int k = 0; k < kN; ++k) line_[static_cast<std::size_t>(k)].push(static_cast<float>(h[k] * kNorm + x * (k % 2 ? -0.5 : 0.5)));
    l = 0.5 * (o[0] + o[3] - o[4] + o[7]);
    r = 0.5 * (o[1] - o[2] + o[5] - o[6]);
}

// ------------------------------------------------------------------------------------------------- engine
double ChamberPlateEngine::snapToNote(double ms, double bpm) {
    static constexpr double kBeats[] = {1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 3.0 / 16, 1.0 / 4, 1.0 / 3, 3.0 / 8,
                                        1.0 / 2,  2.0 / 3,  3.0 / 4, 1.0,     4.0 / 3,  3.0 / 2, 2.0};
    const double beat = 60000.0 / std::clamp(bpm, 20.0, 400.0);
    double best = ms, bd = 1e9;
    for (double b : kBeats) {
        const double t = b * beat;
        if (t < 10.0 || t > 1000.0) continue;
        const double d = std::fabs(std::log(t / ms));
        if (d < bd) { bd = d; best = t; }
    }
    return best;
}

double ChamberPlateEngine::tapeMs(int side) const {
    const double ms = P(side == 0 ? kTapeL : kTapeR);
    return P(kTapeSync) > 0.5 ? snapToNote(ms, hostBpm_ > 0.0 ? hostBpm_ : 120.0) : ms;
}

void ChamberPlateEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto* s : {&chInL_, &chInR_, &chOut_, &plInL_, &plInR_, &plOutL_, &plOutR_}) s->setTime(20.0, fs);
    chWet_.setTime(30.0, fs);
    plWet_.setTime(30.0, fs);
    bal_.setTime(30.0, fs);
    for (auto& t : tapeD_) t.setTime(120.0, fs); // tape speed glides when the time moves
    for (auto& t : tape_) t.prepare(static_cast<int>(kMaxTapeS * fs) + 8);
    room_.prepare(static_cast<int>(0.25 * fs) + 8);
    chFdn_.prepare(fs, 1.6 * 2.0, kChamberLines);
    pre_.prepare(static_cast<int>(0.21 * fs) + 4);
    const int dl[4] = {229, 173, 611, 447};
    for (int k = 0; k < 4; ++k) diff_[static_cast<std::size_t>(k)].prepare(static_cast<int>(std::lround(dl[k] * fs / 48000.0)));
    plFdn_.prepare(fs, 1.3, kPlateLines);
    hum_.c = w(proto::lowPass(0.707), 300.0, fs);
    dirty_ = true;
    configure();
    chInL_.snap(dbToLin(P(kChInL)));
    chInR_.snap(dbToLin(P(kChInR)));
    chOut_.snap(dbToLin(P(kChOutput)));
    chWet_.snap(P(kChWetDry) / 100.0);
    bal_.snap(P(kBalance) / 100.0);
    plInL_.snap(dbToLin(P(kPlInL)));
    plInR_.snap(dbToLin(P(kPlInR)));
    plOutL_.snap(dbToLin(P(kPlOutL)));
    plOutR_.snap(dbToLin(P(kPlOutR)));
    plWet_.snap(P(kPlWetDry) / 100.0);
    for (int c = 0; c < 2; ++c) tapeD_[c].snap(tapeMs(c) * 0.001 * fs_);
    reset();
}

void ChamberPlateEngine::resetChamber() {
    for (auto& ch : inF_)
        for (auto& q : ch) q.reset();
    for (auto& ch : fbF_)
        for (auto& q : ch) q.reset();
    for (auto& ch : mic_)
        for (auto& q : ch) q.reset();
    for (auto& q : spk_) q.reset();
    for (auto& t : tape_) t.reset();
    backLp_.reset();
    tapeY_ = {};
    room_.reset();
    chFdn_.reset();
}

void ChamberPlateEngine::resetPlate() {
    pre_.reset();
    plHp_.reset();
    for (auto& d : diff_) d.reset();
    plFdn_.reset();
    for (auto& q : treble_) q.reset();
    hum_.reset();
}

void ChamberPlateEngine::reset() {
    resetChamber();
    resetPlate();
    chRun_ = plRun_ = false;
    chPk_ = plPk_ = {};
    chClip_ = plClip_ = false;
    wow_ = flut_ = humPh_ = 0.0;
}

void ChamberPlateEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    switch (i) {
    case kChInL: chInL_.target = dbToLin(v); break;
    case kChInR: chInR_.target = dbToLin(v); break;
    case kChOutput: chOut_.target = dbToLin(v); break;
    case kChWetDry: chWet_.target = v / 100.0; break;
    case kBalance: bal_.target = v / 100.0; break;
    case kPlInL: plInL_.target = dbToLin(v); break;
    case kPlInR: plInR_.target = dbToLin(v); break;
    case kPlOutL: plOutL_.target = dbToLin(v); break;
    case kPlOutR: plOutR_.target = dbToLin(v); break;
    case kPlWetDry: plWet_.target = v / 100.0; break;
    default: dirty_ = true;
    }
}

void ChamberPlateEngine::configure() {
    dirty_ = false;
    // chamber input filter
    inHp_ = P(kBassCut) > 20.5;
    inLp_ = P(kTopCut) < 19900.0;
    fbHp_ = P(kFbBassCut) > 20.5;
    fbLp_ = P(kFbTopCut) < 19900.0;
    for (int c = 0; c < 2; ++c) {
        auto& f = inF_[static_cast<std::size_t>(c)];
        f[0].c = inHp_ ? w(proto::highPass(0.7071), P(kBassCut), fs_) : passCoefs();
        f[1].c = inLp_ ? w(proto::lowPass(0.7071), P(kTopCut), fs_) : passCoefs();
        f[2].c = std::fabs(P(kBellGain)) > 1e-6 ? w(proto::peak(P(kBellGain), 0.9), P(kBellFreq), fs_) : passCoefs();
        auto& g = fbF_[static_cast<std::size_t>(c)];
        g[0].c = fbHp_ ? w(proto::highPass(0.7071), P(kFbBassCut), fs_) : passCoefs();
        g[1].c = fbLp_ ? w(proto::lowPass(0.7071), P(kFbTopCut), fs_) : passCoefs();
        g[2].c = std::fabs(P(kFbMidGain)) > 1e-6 ? w(proto::peak(P(kFbMidGain), 0.7), 1000.0, fs_) : passCoefs();
    }
    // speaker voicing
    switch (idx(P(kSpeaker))) {
    case kSpkB: // mid horn: narrow and forward
        spk_[0].c = w(proto::highPass(0.7071), 200.0, fs_);
        spk_[1].c = w(proto::lowPass(0.7071), 8000.0, fs_);
        spk_[2].c = w(proto::peak(3.0, 1.0), 2000.0, fs_);
        break;
    case kSpkC: // vintage cone: boxy and dull
        spk_[0].c = w(proto::highPass(0.9), 120.0, fs_);
        spk_[1].c = w(proto::lowPass(0.8), 4500.0, fs_);
        spk_[2].c = w(proto::peak(2.5, 1.2), 800.0, fs_);
        break;
    default: // full range
        spk_[0].c = w(proto::highPass(0.7071), 60.0, fs_);
        spk_[1].c = passCoefs();
        spk_[2].c = passCoefs();
    }
    for (int c = 0; c < 2; ++c) {
        auto& m = mic_[static_cast<std::size_t>(c)];
        switch (idx(P(kMicType))) {
        case kMicB: // condenser: open, airy
            m[0].c = w(proto::highPass(0.7071), 30.0, fs_);
            m[1].c = w(proto::highShelf(2.0, 0.7071), 8000.0, fs_);
            m[2].c = passCoefs();
            break;
        case kMicC: // ribbon: warm, rolled-off top
            m[0].c = w(proto::lowShelf(2.0, 0.7071), 150.0, fs_);
            m[1].c = w(proto::lowPass(0.6), 7000.0, fs_);
            m[2].c = passCoefs();
            break;
        default: // dynamic: presence bump, no extreme top
            m[0].c = w(proto::highPass(0.7071), 80.0, fs_);
            m[1].c = w(proto::peak(4.0, 1.0), 5000.0, fs_);
            m[2].c = w(proto::lowPass(0.7071), 12000.0, fs_);
        }
    }
    backLp_.c = w(proto::lowPass(0.7071), 3000.0, fs_);
    // room geometry
    const int room = std::clamp(idx(P(kRoom)), 0, 2);
    const double tm = std::clamp(P(kTimeMult), 0.5, 4.0);
    const double geo = kRoomScale[room] * std::sqrt(tm);
    const int facing = idx(P(kFacing)), pos = idx(P(kMicPos));
    const double fDir = facing == kBack ? 0.2 : facing == kWall ? 0.45 : 1.0;
    erGain_ = (facing == kBack ? 1.0 : facing == kWall ? 1.3 : 0.6) * 0.5;
    const double pDir = pos == kNear ? 1.0 : pos == kFar ? 0.2 : 0.45;
    lateGain_ = pos == kNear ? 0.45 : pos == kFar ? 1.0 : 0.8;
    directGain_ = fDir * pDir;
    const double distMs = (pos == kNear ? 2.0 : pos == kFar ? 14.0 : 6.0) * (pos == kNear ? 1.0 : geo);
    const int maxD = static_cast<int>(room_.buf.size()) - 2;
    directD_ = std::clamp(static_cast<int>(std::lround(distMs * 0.001 * fs_)), 0, maxD);
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < 6; ++k)
            erT_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)] =
                std::clamp(static_cast<int>(std::lround((kErMs[c][k] * (facing == kWall ? 0.6 : 1.0) * geo + distMs) * 0.001 * fs_)), 0, maxD);
    lateD_ = std::clamp(static_cast<int>(std::lround((18.0 * geo + distMs) * 0.001 * fs_)), 0, maxD);
    chFdn_.set(geo, kRoomRt[room] * tm, kRoomDamp[room]);
    // plate
    const int ch = std::clamp(idx(P(kCharacter)), 0, 3);
    const double rt = kPlateRt[ch] * std::pow(2.0, (5.0 - P(kDamper)) / 2.5);
    plFdn_.set(kPlateScale[ch], rt, kPlateDamp[ch]);
    plHpOn_ = P(kPlBassCut) > 0.01;
    plHp_.c = plHpOn_ ? w(proto::highPass(0.7071), 30.0 * std::pow(2.0, P(kPlBassCut)), fs_) : passCoefs();
    for (auto& q : treble_) q.c = std::fabs(P(kTreble)) > 1e-6 ? w(proto::highShelf(P(kTreble), 0.7071), 4000.0, fs_) : passCoefs();
}

void ChamberPlateEngine::action(int id) {
    if (id == 1) { chClip_ = false; chPk_ = {}; }
    if (id == 2) { plClip_ = false; plPk_ = {}; }
}

void ChamberPlateEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool tapeOn = P(kTapeOn) > 0.5, chamberOn = P(kChamberOn) > 0.5;
    const double fb = P(kFeedback) / 10.0 * 0.95, tDrive = P(kTapeDrive), mod = P(kModulation) / 10.0, plDrive = P(kPlDrive);
    const double wowInc = 2.0 * kPi * 0.7 / fs_, flutInc = 2.0 * kPi * 5.3 / fs_;
    const double wowD = mod * 2.5e-3 * fs_, flutD = mod * 0.3e-3 * fs_;
    const double tgt[2] = {tapeMs(0) * 0.001 * fs_, tapeMs(1) * 0.001 * fs_};
    tapeD_[0].target = tgt[0];
    tapeD_[1].target = tgt[1];
    const double xt = P(kCrosstalk) / 10.0 * 0.5;
    const double noiseLvl = P(kNoise) > 0.01 ? dbToLin(-96.0 + 4.6 * P(kNoise)) : 0.0;
    const int preD = static_cast<int>(std::lround(P(kPredelay) * 0.001 * fs_));
    // a stage at WET / DRY 0 sleeps: no CPU, its sound restarts clean when it wakes
    const bool chWants = chWet_.target > 0.0 || chWet_.y > 1e-6, plWants = plWet_.target > 0.0 || plWet_.y > 1e-6;
    if (chWants && !chRun_) resetChamber();
    if (plWants && !plRun_) resetPlate();
    chRun_ = chWants;
    plRun_ = plWants;
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = in[nch > 1 ? 1 : 0][i];
        // ---------------- CHAMBER stage
        double l = xl * chInL_.next(), r = xr * chInR_.next();
        const double cw = chWet_.next(), co = chOut_.next(), b = bal_.next();
        const double d0 = tapeD_[0].next(), d1 = tapeD_[1].next();
        if (chRun_) {
            double s[2] = {l, r};
            for (int c = 0; c < 2; ++c) {
                auto& f = inF_[static_cast<std::size_t>(c)];
                if (inHp_) s[c] = f[0].tick(s[c]);
                if (inLp_) s[c] = f[1].tick(s[c]);
                s[c] = f[2].tick(s[c]);
            }
            double ty[2] = {0.0, 0.0};
            if (tapeOn) {
                wow_ += wowInc;
                if (wow_ > 2.0 * kPi) wow_ -= 2.0 * kPi;
                flut_ += flutInc;
                if (flut_ > 2.0 * kPi) flut_ -= 2.0 * kPi;
                for (int c = 0; c < 2; ++c) {
                    const std::size_t cs = static_cast<std::size_t>(c);
                    const double d = (c == 0 ? d0 : d1) + wowD * (1.0 + std::sin(wow_ + c * 1.9)) + flutD * (1.0 + std::sin(flut_ + c * 0.7));
                    const double y = tape_[cs].tapf(std::clamp(d, 1.0, kMaxTapeS * fs_) - 1.0);
                    double fbv = y;
                    auto& g = fbF_[cs];
                    if (fbHp_) fbv = g[0].tick(fbv);
                    if (fbLp_) fbv = g[1].tick(fbv);
                    fbv = g[2].tick(fbv);
                    double v = s[c] + fb * fbv;
                    v = std::clamp(sat(v, tDrive), -4.0, 4.0);
                    tape_[cs].push(static_cast<float>(v));
                    ty[c] = y;
                }
            }
            double cl = 0.0, cr = 0.0;
            if (chamberOn) {
                double spk = tapeOn ? 0.5 * (ty[0] + ty[1]) : 0.5 * (s[0] + s[1]);
                for (auto& q : spk_) spk = q.tick(spk);
                room_.push(static_cast<float>(spk));
                double direct = room_.tap(directD_);
                if (idx(P(kFacing)) == kBack) direct = backLp_.tick(direct);
                double er[2] = {0.0, 0.0};
                for (int c = 0; c < 2; ++c) {
                    double g = 1.0;
                    for (int k = 0; k < 6; ++k) {
                        er[c] += (k % 2 ? -g : g) * room_.tap(erT_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)]);
                        g *= 0.8;
                    }
                }
                double ll = 0.0, lr = 0.0;
                chFdn_.tick(room_.tap(lateD_), ll, lr);
                double m[2] = {directGain_ * direct + erGain_ * er[0] + lateGain_ * ll, directGain_ * direct + erGain_ * er[1] + lateGain_ * lr};
                for (int c = 0; c < 2; ++c)
                    for (auto& q : mic_[static_cast<std::size_t>(c)]) m[c] = q.tick(m[c]);
                cl = m[0] * kChamberCal;
                cr = m[1] * kChamberCal;
            }
            double wl, wr;
            if (tapeOn && chamberOn) { wl = (1.0 - b) * cl + b * ty[0]; wr = (1.0 - b) * cr + b * ty[1]; }
            else if (tapeOn) { wl = ty[0]; wr = ty[1]; }
            else { wl = cl; wr = cr; }
            l = l + (wl - l) * cw;
            r = r + (wr - r) * cw;
        }
        l *= co;
        r *= co;
        chPk_[0] = std::max(chPk_[0], std::fabs(l));
        chPk_[1] = std::max(chPk_[1], std::fabs(r));
        // ---------------- PLATE stage
        l *= plInL_.next();
        r *= plInR_.next();
        const double pw = plWet_.next();
        if (plRun_) {
            pre_.push(static_cast<float>(0.5 * (l + r)));
            double x = pre_.tap(preD);
            if (plHpOn_) x = plHp_.tick(x);
            x = sat(x, plDrive);
            x = diff_[0].tick(x, 0.75);
            x = diff_[1].tick(x, 0.75);
            x = diff_[2].tick(x, 0.625);
            x = diff_[3].tick(x, 0.625);
            double wl = 0.0, wr = 0.0;
            plFdn_.tick(x, wl, wr);
            wl *= kPlateCal;
            wr *= kPlateCal;
            const double xl2 = (1.0 - xt) * wl + xt * wr, xr2 = (1.0 - xt) * wr + xt * wl;
            wl = treble_[0].tick(xl2);
            wr = treble_[1].tick(xr2);
            if (noiseLvl > 0.0) {
                humPh_ += 2.0 * kPi * 50.0 / fs_;
                if (humPh_ > 2.0 * kPi) humPh_ -= 2.0 * kPi;
                rng_ = rng_ * 1664525u + 1013904223u;
                const double white = (static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0) * 1.732;
                const double hum = hum_.tick(0.5 * std::sin(humPh_) + 0.25 * std::sin(3.0 * humPh_));
                wl += noiseLvl * (white + hum);
                rng_ = rng_ * 1664525u + 1013904223u;
                wr += noiseLvl * ((static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0) * 1.732 + hum);
            }
            l = l + (wl - l) * pw;
            r = r + (wr - r) * pw;
        }
        l *= plOutL_.next();
        r *= plOutR_.next();
        plPk_[0] = std::max(plPk_[0], std::fabs(l));
        plPk_[1] = std::max(plPk_[1], std::fabs(r));
        if (bypass) { l = xl; r = xr; }
        out[0][i] = static_cast<float>(l);
        if (nch > 1) out[1][i] = static_cast<float>(r);
    }
    if (std::max(chPk_[0], chPk_[1]) > 1.0) chClip_ = true;
    if (std::max(plPk_[0], plPk_[1]) > 1.0) plClip_ = true;
}

void ChamberPlateEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTChL, static_cast<float>(linToDb(chPk_[0])));
    t.set(kTChR, static_cast<float>(linToDb(chPk_[1])));
    t.set(kTChClip, chClip_ ? 1.0f : 0.0f);
    t.set(kTPlL, static_cast<float>(linToDb(plPk_[0])));
    t.set(kTPlR, static_cast<float>(linToDb(plPk_[1])));
    t.set(kTPlClip, plClip_ ? 1.0f : 0.0f);
    t.set(kTTapeL, static_cast<float>(tapeMs(0)));
    t.set(kTTapeR, static_cast<float>(tapeMs(1)));
    t.set(kTBpm, static_cast<float>(hostBpm_ > 0.0 ? hostBpm_ : 120.0));
    for (auto& p : chPk_) p *= 0.7;
    for (auto& p : plPk_) p *= 0.7;
}

} // namespace hem::chamberplate
