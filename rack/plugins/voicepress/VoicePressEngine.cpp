// HEM VoicePress - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VoicePressEngine.h"

#include <algorithm>
#include <cmath>

namespace hem::voicepress {
using namespace hem::dsp;

void VoicePressEngine::prepare(double fs, int, int) {
    fs_ = fs;
    comp_.fs = fs;
    keyFall_ = std::exp(-1.0 / (0.002 * fs));
    gOpenC_ = coefFor(0.5, fs);
    gCloseC_ = std::pow(10.0, -60.0 / 20.0 / (0.150 * fs));
    holdLen_ = static_cast<int>(0.040 * fs);
    limRel_ = coefFor(60.0, fs);
    mFall_ = std::exp(-1.0 / (0.300 * fs));
    makeup_.setTime(30.0, fs);
    dirty_ = true;
    configure();
    makeup_.snap(makeup_.target);
    reset();
}

void VoicePressEngine::reset() {
    comp_.reset();
    key_ = 0.0;
    gateG_ = 1.0;
    open_ = true;
    hold_ = 0;
    limG_ = 1.0;
    inPk_ = inHold_ = 0.0;
    outPk_[0] = outPk_[1] = outHold_[0] = outHold_[1] = 0.0;
}

void VoicePressEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    dirty_ = true;
}

void VoicePressEngine::action(int id) {
    if (id == 1) inHold_ = 0.0;
    if (id == 2) outHold_[0] = outHold_[1] = 0.0;
}

void VoicePressEngine::configure() {
    dirty_ = false;
    comp_.model = CompModel::Vca;
    comp_.thrDb = P(kComp);
    comp_.ratio = kRatio;
    comp_.kneeDb = kKnee;
    comp_.attackMs = 5.0;
    comp_.releaseMs = 100.0;
    comp_.configure();
    const bool compOn = P(kCompOn) > 0.5 && P(kComp) < -0.05;
    makeup_.target = P(kLink) > 0.5 ? dbToLin(linkMakeupDb(compOn ? P(kComp) : 0.0, P(kCeiling))) : 1.0;
}

void VoicePressEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool gateOn = P(kGateOn) > 0.5 && P(kGate) > kGateOff + 0.05;
    const bool compOn = P(kCompOn) > 0.5 && P(kComp) < -0.05;
    const bool limOn = P(kLimitOn) > 0.5;
    const double gOpen = dbToLin(P(kGate)), gClose = dbToLin(P(kGate) - 4.0), floor = dbToLin(-60.0);
    const double ceil = dbToLin(P(kCeiling));
    for (int i = 0; i < frames; ++i) {
        const double x0 = in[0][i], x1 = in[nch > 1 ? 1 : 0][i];
        const double a = std::max(std::fabs(x0), std::fabs(x1));
        inPk_ = std::max(a, inPk_ * mFall_);
        inHold_ = std::max(inHold_, a);
        double y0 = x0, y1 = x1;
        // ---- GATE
        if (gateOn) {
            key_ = std::max(a, key_ * keyFall_);
            if (key_ >= gOpen) { open_ = true; hold_ = holdLen_; }
            else if (key_ < gClose) {
                if (hold_ > 0) --hold_;
                else open_ = false;
            } else if (hold_ > 0) hold_ = holdLen_; // inside the hysteresis band: stay as is, refresh the hold
            // opens fast (0.5 ms), closes as a straight 60 dB fade in dB over 150 ms (a natural tail, then silence)
            if (open_) gateG_ += (1.0 - gateG_) * gOpenC_;
            else gateG_ = std::max(floor, gateG_ * gCloseC_);
            y0 *= gateG_;
            y1 *= gateG_;
        } else {
            gateG_ = 1.0;
            open_ = true;
        }
        // ---- COMPRESS
        if (compOn) {
            const double g = dbToLin(-comp_.tick(std::max(std::fabs(y0), std::fabs(y1))));
            y0 *= g;
            y1 *= g;
        } else comp_.gr = 0.0;
        const double mk = makeup_.next();
        y0 *= mk;
        y1 *= mk;
        // ---- LIMIT (zero latency: never lets a sample past the ceiling)
        if (limOn) {
            const double pk = std::max(std::fabs(y0), std::fabs(y1));
            const double need = pk > ceil ? ceil / pk : 1.0;
            limG_ = std::min(need, limG_ + (1.0 - limG_) * limRel_);
            if (limG_ > 1.0 - 1e-12 && need >= 1.0) limG_ = 1.0;
            y0 *= limG_;
            y1 *= limG_;
        } else limG_ = 1.0;
        if (bypass) { y0 = x0; y1 = x1; }
        out[0][i] = static_cast<float>(y0);
        if (nch > 1) out[1][i] = static_cast<float>(y1);
        const double o[2] = {std::fabs(y0), std::fabs(y1)};
        for (int c = 0; c < 2; ++c) {
            outPk_[c] = std::max(o[c], outPk_[c] * mFall_);
            outHold_[c] = std::max(outHold_[c], o[c]);
        }
    }
}

void VoicePressEngine::publish(hem::rack::Telemetry& t) {
    const double g = gateGr(), c = comp_.gr, l = limGr();
    t.set(kTIn, static_cast<float>(toDb(inPk_)));
    t.set(kTInHold, static_cast<float>(toDb(inHold_)));
    t.set(kTGate, static_cast<float>(g));
    t.set(kTComp, static_cast<float>(c));
    t.set(kTLim, static_cast<float>(l));
    t.set(kTTotal, static_cast<float>(g + c + l));
    t.set(kTOutL, static_cast<float>(toDb(outPk_[0])));
    t.set(kTOutR, static_cast<float>(toDb(outPk_[1])));
    t.set(kTOutHoldL, static_cast<float>(toDb(outHold_[0])));
    t.set(kTOutHoldR, static_cast<float>(toDb(outHold_[1])));
}

} // namespace hem::voicepress
