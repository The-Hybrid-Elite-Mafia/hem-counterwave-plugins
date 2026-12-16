// HEM EchoForge - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EchoForgeEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::echoforge {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kMaxMs = 5000.0, kModMaxMs = 4.0;
// transparent under 0.7, then a smooth knee that never passes 1.0 (holds the loop when FEEDBACK > 100 %)
inline double softLimit(double x) {
    const double a = std::fabs(x);
    if (a <= 0.7) return x;
    const double over = (a - 0.7) / 0.3;
    return std::copysign(0.7 + 0.3 * std::tanh(over), x);
}
inline double quant(double x, double steps) { return std::round(x * steps) / steps; }
} // namespace

EchoForgeEngine::EchoForgeEngine() : table_(params()) {}

void EchoForgeEngine::prepare(double fs, int, int) {
    fs_ = fs;
    const int maxD = static_cast<int>(std::ceil((kMaxMs + 2.0 * kModMaxMs + 10.0) * 0.001 * fs)) + 4;
    for (auto& l : line_) l.prepare(maxD);
    for (int s = 0; s < 2; ++s) {
        time_[static_cast<std::size_t>(s)].setTime(60.0, fs);
        time_[static_cast<std::size_t>(s)].snap(timeMs(s) * 0.001 * fs);
    }
    fb_.setTime(20.0, fs);
    mix_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    fb_.snap(P(kFeedback) / 100.0);
    mix_.snap(P(kMix) / 100.0);
    outG_.snap(dbToLin(P(kOutput)));
    dirty_ = true;
    configure();
    reset();
    prepared_ = true;
}

void EchoForgeEngine::reset() {
    for (auto& l : line_) l.reset();
    for (auto& a : filt_)
        for (auto& b : a) b.reset();
    for (auto& a : charF_)
        for (auto& b : a) b.reset();
    crush_ = {};
    crushPh_ = modPh_ = wowPh_ = 0.0;
    pk_ = {};
    pkHold_ = {};
}

double EchoForgeEngine::timeMs(int side) const {
    const int note = side == 0 ? kLeftNote : kRightNote, ms = side == 0 ? kLeftMs : kRightMs;
    const int mode = static_cast<int>(std::lround(P(kSyncMode)));
    if (mode == kSyncMs) return std::clamp(P(ms), 1.0, kMaxMs);
    const double bpm = mode == kSyncHost ? (hostBpm_ > 0.0 ? hostBpm_ : 120.0) : std::clamp(P(kBpm), 40.0, 300.0);
    return std::clamp(noteQuarters(static_cast<int>(std::lround(P(note)))) * 60000.0 / bpm, 1.0, kMaxMs);
}

void EchoForgeEngine::queue(int i, double v) {
    for (int k = 0; k < outN_; ++k)
        if (outQ_[static_cast<std::size_t>(k)].first == i) { outQ_[static_cast<std::size_t>(k)].second = v; return; }
    if (outN_ < static_cast<int>(outQ_.size())) outQ_[static_cast<std::size_t>(outN_++)] = {i, v};
}

bool EchoForgeEngine::outputParam(int& index, double& plain) {
    if (outN_ <= 0) return false;
    index = outQ_[0].first;
    plain = outQ_[0].second;
    for (int k = 1; k < outN_; ++k) outQ_[static_cast<std::size_t>(k - 1)] = outQ_[static_cast<std::size_t>(k)];
    --outN_;
    return true;
}

void EchoForgeEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    // the host (preset, state, automation) has the last word: drop a pending engine move of the same control
    for (int k = 0; k < outN_; ++k)
        if (outQ_[static_cast<std::size_t>(k)].first == i) {
            for (int m = k + 1; m < outN_; ++m) outQ_[static_cast<std::size_t>(m - 1)] = outQ_[static_cast<std::size_t>(m)];
            --outN_;
            break;
        }
    apply(i, v, true);
}

void EchoForgeEngine::apply(int i, double v, bool fromUser) {
    const double old = P(i);
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kFeedback) fb_.target = v / 100.0;
    else if (i == kMix) mix_.target = v / 100.0;
    else if (i == kOutput) outG_.target = dbToLin(v);
    else if (i == kHighPass || i == kLowPass || i == kFilterOff || i == kCharacter) dirty_ = true;
    if (i == kLearn) learnTarget_ = -1;
    if (!prepared_ || !fromUser || old == v) return;
    if (P(kLearn) > 0.5 && learnable(i)) learnTarget_ = i;
}

void EchoForgeEngine::midiCC(int cc, double value) {
    if (cc < 0 || cc > 127) return;
    if (P(kLearn) > 0.5) {
        if (learnTarget_ < 0) return; // move a control first
        int slot = -1;
        for (int s = 0; s < kMapSlots && slot < 0; ++s)
            if (std::lround(P(mapTarget(s))) == learnTarget_ && P(mapCc(s)) > 0.5) slot = s; // re-learn that control
        for (int s = 0; s < kMapSlots && slot < 0; ++s)
            if (std::lround(P(mapCc(s))) == cc + 1) slot = s; // that CC moves to the new control
        for (int s = 0; s < kMapSlots && slot < 0; ++s)
            if (P(mapCc(s)) < 0.5) slot = s;
        if (slot < 0) { slot = learnNext_; learnNext_ = (learnNext_ + 1) % kMapSlots; }
        p_[static_cast<std::size_t>(mapCc(slot))] = cc + 1;
        p_[static_cast<std::size_t>(mapTarget(slot))] = learnTarget_;
        queue(mapCc(slot), cc + 1);
        queue(mapTarget(slot), learnTarget_);
        p_[kLearn] = 0.0;
        queue(kLearn, 0.0);
        learnTarget_ = -1;
        return;
    }
    for (int s = 0; s < kMapSlots; ++s) {
        if (std::lround(P(mapCc(s))) != cc + 1) continue;
        const int t = static_cast<int>(std::lround(P(mapTarget(s))));
        if (!learnable(t)) continue;
        const double plain = table_[static_cast<std::size_t>(t)].toPlain(value);
        apply(t, plain, true);
        queue(t, plain);
    }
}

void EchoForgeEngine::configure() {
    dirty_ = false;
    const bool off = P(kFilterOff) > 0.5;
    const double hp = std::clamp(P(kHighPass), 20.0, 0.45 * fs_), lp = std::clamp(P(kLowPass), 20.0, 0.45 * fs_);
    const Coefs h = off || P(kHighPass) <= kHpOff + 1e-6 ? Coefs{} : bilinear(proto::highPass(0.7071), 2.0 * kPi * hp / fs_);
    const Coefs l = off || P(kLowPass) >= kLpOff - 1e-6 ? Coefs{} : bilinear(proto::lowPass(0.7071), 2.0 * kPi * lp / fs_);
    const int ch = static_cast<int>(std::lround(P(kCharacter)));
    // CHARACTER colour filters: 1 tape LP 10 kHz, 2 bucket-brigade LP 5 kHz + HP 120 Hz, 3 LP 12 kHz, 4 dirty HP 300 Hz + LP 3.5 kHz
    Coefs c0{}, c1{};
    const auto lpAt = [&](double f) { return bilinear(proto::lowPass(0.7071), 2.0 * kPi * std::min(f, 0.45 * fs_) / fs_); };
    const auto hpAt = [&](double f) { return bilinear(proto::highPass(0.7071), 2.0 * kPi * f / fs_); };
    if (ch == kChar1) c0 = lpAt(10000.0);
    else if (ch == kChar2) { c0 = lpAt(5000.0); c1 = hpAt(120.0); }
    else if (ch == kChar3) c0 = lpAt(12000.0); // a 12-bit unit's anti-alias filter
    else if (ch == kChar4) { c0 = lpAt(3500.0); c1 = hpAt(300.0); }
    for (int s = 0; s < 2; ++s) {
        filt_[static_cast<std::size_t>(s)][0].c = h;
        filt_[static_cast<std::size_t>(s)][1].c = l;
        charF_[static_cast<std::size_t>(s)][0].c = c0;
        charF_[static_cast<std::size_t>(s)][1].c = c1;
    }
}

double EchoForgeEngine::shape(int s, double x) {
    const std::size_t si = static_cast<std::size_t>(s);
    x = filt_[si][1].tick(filt_[si][0].tick(x));
    switch (static_cast<int>(std::lround(P(kCharacter)))) {
    case kChar1: x = std::tanh(1.4 * x) / 1.4; break;
    case kChar2: x = std::tanh(2.0 * x + 0.1) / 2.0 - std::tanh(0.1) / 2.0; break;
    case kChar3: x = quant(x, 2048.0); break;
    case kChar4: x = std::tanh(5.0 * x) / 2.5; break;
    default: break;
    }
    return charF_[si][1].tick(charF_[si][0].tick(x));
}

void EchoForgeEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, ping = P(kPingPong) > 0.5, rtl = std::lround(P(kDirection)) == kRtoL;
    const bool lofi = P(kLofi) > 0.5, tape = std::lround(P(kCharacter)) == kChar1;
    const double polL = P(kPolL) > 0.5 ? -1.0 : 1.0, polR = P(kPolR) > 0.5 ? -1.0 : 1.0;
    const double rate = std::clamp(P(kModRate), 0.1, 6000.0);
    // deviation shrinks at audio rates so FM stays musical (+-4 ms at slow rates)
    const double devS = P(kModDepth) / 100.0 * std::min(kModMaxMs * 0.001, 0.25 / (2.0 * kPi * rate)) * fs_;
    const double tgt[2] = {timeMs(0) * 0.001 * fs_, timeMs(1) * 0.001 * fs_};
    time_[0].target = tgt[0];
    time_[1].target = tgt[1];
    if (peakReset_) { pkHold_ = {}; peakReset_ = false; }
    const double crushStep = 11025.0 / fs_;
    for (int i = 0; i < frames; ++i) {
        const double xl = in[0][i], xr = in[nch > 1 ? 1 : 0][i];
        const double fb = fb_.next(), m = mix_.next(), og = outG_.next();
        modPh_ += rate / fs_;
        if (modPh_ >= 1.0) modPh_ -= std::floor(modPh_);
        wowPh_ += 0.7 / fs_;
        if (wowPh_ >= 1.0) wowPh_ -= 1.0;
        const double mod = devS * std::sin(2.0 * kPi * modPh_);
        const double wow = tape ? 0.0004 * fs_ * std::sin(2.0 * kPi * wowPh_) : 0.0;
        double tap[2];
        for (int s = 0; s < 2; ++s) {
            const double d = std::max(1.0, time_[static_cast<std::size_t>(s)].next() + (s == 0 ? mod : -mod) + wow);
            tap[s] = line_[static_cast<std::size_t>(s)].tapf(d - 1.0);
        }
        double e0 = shape(0, tap[0]), e1 = shape(1, tap[1]);
        if (lofi) { // 11 kHz sample-and-hold, 8-bit
            crushPh_ += crushStep;
            if (crushPh_ >= 1.0) { crushPh_ -= 1.0; crush_[0] = quant(e0, 128.0); crush_[1] = quant(e1, 128.0); }
            e0 = crush_[0];
            e1 = crush_[1];
        }
        if (ping) {
            const double mono = 0.5 * (xl + xr);
            // the input enters the start side; each side's echo feeds the other
            const int a = rtl ? 1 : 0, b = 1 - a;
            const double ea = a == 0 ? e0 : e1, eb = a == 0 ? e1 : e0;
            line_[static_cast<std::size_t>(a)].push(static_cast<float>(softLimit(mono + fb * eb)));
            line_[static_cast<std::size_t>(b)].push(static_cast<float>(softLimit(fb * ea)));
        } else {
            line_[0].push(static_cast<float>(softLimit(xl + fb * e0)));
            line_[1].push(static_cast<float>(softLimit(xr + fb * e1)));
        }
        const double wL = e0 * polL, wR = e1 * polR;
        double yl = (xl * (1.0 - m) + wL * m) * og, yr = (xr * (1.0 - m) + wR * m) * og;
        if (bypass) { yl = xl; yr = xr; }
        out[0][i] = static_cast<float>(yl);
        if (nch > 1) out[1][i] = static_cast<float>(yr);
        pk_[0] = std::max(pk_[0], std::fabs(yl));
        pk_[1] = std::max(pk_[1], std::fabs(nch > 1 ? yr : yl));
    }
    pkHold_[0] = std::max(pkHold_[0], pk_[0]);
    pkHold_[1] = std::max(pkHold_[1], pk_[1]);
}

void EchoForgeEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTOutL, static_cast<float>(linToDb(pk_[0])));
    t.set(kTOutR, static_cast<float>(linToDb(pk_[1])));
    t.set(kTHoldL, static_cast<float>(linToDb(pkHold_[0])));
    t.set(kTHoldR, static_cast<float>(linToDb(pkHold_[1])));
    t.set(kTLearn, P(kLearn) > 0.5 ? (learnTarget_ >= 0 ? 2.0f : 1.0f) : 0.0f);
    t.set(kTTimeL, static_cast<float>(timeMs(0)));
    t.set(kTTimeR, static_cast<float>(timeMs(1)));
    t.set(kTTempo, static_cast<float>(hostBpm_));
    int maps = 0;
    for (int s = 0; s < kMapSlots; ++s) maps += P(mapCc(s)) > 0.5 ? 1 : 0;
    t.set(kTMaps, static_cast<float>(maps));
    pk_[0] *= 0.7;
    pk_[1] *= 0.7;
}

} // namespace hem::echoforge
