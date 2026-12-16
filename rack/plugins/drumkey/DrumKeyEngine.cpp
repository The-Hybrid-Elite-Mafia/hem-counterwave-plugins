// HEM DrumKey - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DrumKeyEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::drumkey {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
}

void DrumKeyEngine::prepare(double fs, int, int) {
    fs_ = fs;
    const double k = fs / 48000.0;
    const int w[2] = {std::max(256, static_cast<int>(std::lround(2048.0 * k))), std::max(64, static_cast<int>(std::lround(512.0 * k)))};
    for (int m = 0; m < 2; ++m) {
        for (int c = 0; c < 2; ++c) {
            sh_[m][c].prepare(w[m]);
            dx_[m][c].prepare(sh_[m][c].latency() + 1);
            df_[m][c].prepare(sh_[m][c].latency() + 1);
            dr_[m][c].prepare(sh_[m][c].latency() + 1);
        }
        lat_[static_cast<std::size_t>(m)] = sh_[m][0].latency();
    }
    yin_.prepare(fs);
    an_.prepare(fs);
    an_.setSmoothing(0.7);
    cents_.setTime(20.0, fs);
    trim_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    active_.setTime(30.0, fs);
    active_.snap(isActive() ? 1.0 : 0.0);
    cents_.snap(P(kShift));
    trim_.snap(dbToLin(P(kTrim)));
    outG_.snap(dbToLin(P(kOutput)));
    envRel_ = std::exp(-1.0 / (0.080 * fs));
    dirty_ = true;
    configure();
    reset();
}

void DrumKeyEngine::reset() {
    for (auto& m : sh_)
        for (auto& s : m) s.reset();
    for (auto* set : {&dx_, &df_, &dr_})
        for (auto& m : *set)
            for (auto& d : m) d.reset();
    for (auto& a : bp_)
        for (auto& b : a) b.reset();
    yin_.reset();
    env_ = gate_ = hz_ = 0.0;
    inPk_ = outPk_ = {};
    inClip_ = outClip_ = false;
    lastMode_ = mode();
}

void DrumKeyEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kShift) cents_.target = v;
    else if (i == kTrim) trim_.target = dbToLin(v);
    else if (i == kOutput) outG_.target = dbToLin(v);
    else dirty_ = true;
    active_.target = isActive() ? 1.0 : 0.0;
}

void DrumKeyEngine::configure() {
    dirty_ = false;
    const double lo = std::clamp(P(kFocusLo), 20.0, 0.45 * fs_);
    const double hi = std::clamp(std::max(P(kFocusHi), lo * 1.05), 20.0, 0.45 * fs_);
    const Coefs ll = bilinear(proto::lowPass(0.7071), 2.0 * kPi * lo / fs_), lh = bilinear(proto::highPass(0.7071), 2.0 * kPi * lo / fs_);
    const Coefs hl = bilinear(proto::lowPass(0.7071), 2.0 * kPi * hi / fs_), hh = bilinear(proto::highPass(0.7071), 2.0 * kPi * hi / fs_);
    for (auto& ch : bp_) {
        ch[0].c = ch[1].c = ll;
        ch[2].c = ch[3].c = lh;
        ch[4].c = ch[5].c = hl;
        ch[6].c = ch[7].c = hh;
        ch[8].c = ch[9].c = hl;
        ch[10].c = ch[11].c = hh;
    }
    gateC_ = coefFor(std::clamp(P(kSpeed), 15.0, 50.0), fs_);
}

void DrumKeyEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const int m = mode();
    if (m != lastMode_) { // switching grain size: start the new path clean
        for (auto& s : sh_[static_cast<std::size_t>(m)]) s.reset();
        lastMode_ = m;
    }
    const bool bypass = P(kBypass) > 0.5, monitor = P(kMonitor) > 0.5;
    const double thr = dbToLin(P(kThreshold));
    if (resetIn_) { inClip_ = false; resetIn_ = false; }
    if (resetOut_) { outClip_ = false; resetOut_ = false; }
    auto& sh = sh_[static_cast<std::size_t>(m)];
    auto& dx = dx_[static_cast<std::size_t>(m)];
    auto& df = df_[static_cast<std::size_t>(m)];
    const int L = lat_[static_cast<std::size_t>(m)];
    for (int i = 0; i < frames; ++i) {
        const double ratio = std::exp2(cents_.next() / 1200.0), tg = trim_.next(), og = outG_.next();
        double f[2] = {0.0, 0.0}, rest[2] = {0.0, 0.0};
        const double act = active_.next();
        for (int c = 0; c < nch; ++c) {
            auto& b = bp_[static_cast<std::size_t>(c)];
            const double x = in[c][i];
            const double low = b[1].tick(b[0].tick(x)), up = b[3].tick(b[2].tick(x));
            f[c] = b[5].tick(b[4].tick(up));
            const double high = b[7].tick(b[6].tick(up));
            const double lowM = b[9].tick(b[8].tick(low)) + b[11].tick(b[10].tick(low)); // phase-matched to the upper split
            rest[c] = lowM + high;
        }
        const double fm = nch > 1 ? 0.5 * (f[0] + f[1]) : f[0];
        const double a = std::max(std::fabs(f[0]), std::fabs(f[nch > 1 ? 1 : 0]));
        env_ = std::max(a, env_ * envRel_);
        detPk_ = std::max(detPk_, env_);
        gate_ += ((env_ > thr ? 1.0 : 0.0) - gate_) * gateC_;
        if (yin_.push(fm) && yin_.voiced()) hz_ = yin_.hz();
        an_.push(static_cast<float>(0.5 * (in[0][i] + in[nch > 1 ? 1 : 0][i])));
        for (int c = 0; c < nch; ++c) {
            const std::size_t ci = static_cast<std::size_t>(c);
            const double x = in[c][i];
            dx[ci].push(static_cast<float>(x));
            df[ci].push(static_cast<float>(f[c]));
            dr_[static_cast<std::size_t>(m)][ci].push(static_cast<float>(rest[c]));
            const double xd = dx[ci].tap(L), fd = df[ci].tap(L), rd = dr_[static_cast<std::size_t>(m)][ci].tap(L);
            const double s = sh[ci].tick(f[c], ratio);
            const double proc = (gate_ * s + (1.0 - gate_) * fd) * tg;
            const double band = monitor ? proc : rd + proc;
            double y = (act >= 1.0 ? band : act <= 0.0 ? xd : act * band + (1.0 - act) * xd) * og;
            if (bypass) y = xd;
            inPk_[ci] = std::max(inPk_[ci], std::fabs(x));
            outPk_[ci] = std::max(outPk_[ci], std::fabs(y));
            if (std::fabs(x) > 1.0) inClip_ = true;
            if (std::fabs(y) > 1.0) outClip_ = true;
            out[c][i] = static_cast<float>(y);
        }
        if (nch == 1) { inPk_[1] = inPk_[0]; outPk_[1] = outPk_[0]; }
    }
}

double DrumKeyEngine::gateAfter(int n) const {
    double g = 0.0;
    for (int k = 0; k < n; ++k) g += (1.0 - g) * gateC_;
    return g;
}

void DrumKeyEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTInL, static_cast<float>(linToDb(inPk_[0])));
    t.set(kTInR, static_cast<float>(linToDb(inPk_[1])));
    t.set(kTOutL, static_cast<float>(linToDb(outPk_[0])));
    t.set(kTOutR, static_cast<float>(linToDb(outPk_[1])));
    t.set(kTInClip, inClip_ ? 1.0f : 0.0f);
    t.set(kTOutClip, outClip_ ? 1.0f : 0.0f);
    // DETECTION: 0 = 12 dB under the threshold .. 1 = 24 dB over it
    t.set(kTDetect, static_cast<float>(std::clamp((linToDb(detPk_) - P(kThreshold) + 12.0) / 36.0, 0.0, 1.0)));
    t.set(kTHz, static_cast<float>(hz_));
    t.set(kTGate, static_cast<float>(gate_));
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
    inPk_ = {inPk_[0] * 0.7, inPk_[1] * 0.7};
    outPk_ = {outPk_[0] * 0.7, outPk_[1] * 0.7};
    detPk_ *= 0.6;
}

} // namespace hem::drumkey
