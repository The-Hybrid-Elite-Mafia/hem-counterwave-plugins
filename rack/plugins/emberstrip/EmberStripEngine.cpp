// HEM EmberStrip - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "EmberStripEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::emberstrip {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
Coefs at(Proto p, double f, double fs) { return bilinear(p, 2.0 * kPi * std::clamp(f, 5.0, 0.45 * fs) / fs); }
int idx(double v) { return static_cast<int>(std::lround(v)); }
} // namespace

void EmberStripEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& w : warm_) w.prepare(fs);
    comp_.fs = fs;
    sens_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    sens_.snap(dbToLin(P(kSensitivity)));
    outG_.snap(dbToLin(P(kOutput)));
    vuC_ = coefFor(300.0, fs); // VU ballistics
    expA_ = coefFor(1.0, fs);
    expFall_ = std::exp(-1.0 / (0.005 * fs));
    dirty_ = true;
    configure();
    reset();
}

void EmberStripEngine::reset() {
    for (auto& ch : eq_)
        for (auto& q : ch) q.reset();
    for (auto& w : warm_) w.reset();
    comp_.reset();
    expEnv_ = expGr_ = hold_ = 0.0;
    vu_ = outPk_ = 0.0;
    clip_ = false;
}

void EmberStripEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kSensitivity) sens_.target = dbToLin(v);
    else if (i == kOutput) outG_.target = dbToLin(v);
    else dirty_ = true;
}

void EmberStripEngine::action(int id) {
    if (id == 1) { clip_ = false; outPk_ = 0.0; }
}

void EmberStripEngine::configure() {
    dirty_ = false;
    const int hp = idx(P(kHp));
    hpOn_ = hp != kHpOff;
    for (auto& ch : eq_) {
        ch[0].c = hpOn_ ? at(proto::highPass(0.7071), hp == kHp60 ? 60.0 : 110.0, fs_) : Coefs{};
        ch[1].c = std::fabs(P(kBass)) < 1e-6 ? Coefs{}
                  : idx(P(kBassShape)) == kBell ? at(proto::peak(P(kBass), 0.9), 100.0, fs_)
                                                : at(proto::lowShelf(P(kBass), 0.7071), 100.0, fs_);
        ch[2].c = std::fabs(P(kMidGain)) < 1e-6 ? Coefs{} : at(proto::peak(P(kMidGain), 1.0), P(kMidFreq), fs_);
        ch[3].c = std::fabs(P(kHigh)) < 1e-6 ? Coefs{}
                  : idx(P(kHighShape)) == kBell ? at(proto::peak(P(kHigh), 0.9), 10000.0, fs_)
                                                : at(proto::highShelf(P(kHigh), 0.7071), 10000.0, fs_);
    }
    // DRIVE 0 = clean; 100 = heavy: the Warmth core keeps small-signal gain at 1
    for (auto& w : warm_) w.drive = P(kDrive) <= 0.0 ? 0.0 : 0.1 + 4.9 * std::pow(P(kDrive) / 100.0, 1.5);
    const bool aggr = P(kAggressive) > 0.5;
    const double a = P(kCompress) / 100.0;
    comp_.model = CompModel::Vca;
    comp_.thrDb = compThreshold();
    comp_.ratio = aggr ? 4.0 + 4.0 * a : 2.0 + 2.0 * a;
    comp_.kneeDb = aggr ? 3.0 : 8.0;
    comp_.attackMs = aggr ? 1.0 : 10.0;
    comp_.releaseMs = aggr ? 80.0 : 200.0;
    comp_.configure();
    // half the reduction a -12 dBFS peak would get comes back as makeup
    makeup_ = P(kCompress) > 0.0 ? dbToLin(0.5 * comp_.curve(-12.0 - comp_.thrDb)) : 1.0;
    const bool gate = idx(P(kExpMode)) == kGate;
    expR_ = coefFor(gate ? 120.0 : 250.0, fs_);
}

void EmberStripEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, pol = P(kPolarity) > 0.5;
    const bool expOn = P(kExpand) > 0.0, compOn = P(kCompress) > 0.0;
    const bool gate = idx(P(kExpMode)) == kGate, dynFirst = idx(P(kOrder)) == kDynFirst;
    const double eThr = expanderThreshold(), eRatio = gate ? 10.0 : 2.0, eRange = gate ? 80.0 : 20.0;
    const int holdLen = static_cast<int>(0.05 * fs_);
    for (int i = 0; i < frames; ++i) {
        double s[2] = {in[0][i], in[nch > 1 ? 1 : 0][i]};
        const double x0 = s[0], x1 = s[1];
        const double sg = sens_.next(), og = outG_.next();
        for (int c = 0; c < 2; ++c) {
            auto& q = eq_[static_cast<std::size_t>(c)];
            double v = pol ? -s[c] : s[c];
            if (hpOn_) v = q[0].tick(v);
            v = warm_[static_cast<std::size_t>(c)].tick(v * sg);
            s[c] = v;
        }
        const auto eq = [&]() {
            for (int c = 0; c < 2; ++c) {
                auto& q = eq_[static_cast<std::size_t>(c)];
                s[c] = q[3].tick(q[2].tick(q[1].tick(s[c])));
            }
        };
        const auto dyn = [&]() {
            const double det = std::max(std::fabs(s[0]), std::fabs(s[1]));
            if (expOn) {
                expEnv_ = det > expEnv_ ? det : expEnv_ * expFall_;
                const double lv = linToDb(expEnv_);
                double target = 0.0;
                if (lv < eThr) target = std::min(eRange, (eThr - lv) * (eRatio - 1.0));
                if (gate) {
                    if (target <= 0.0) hold_ = holdLen;
                    else if (hold_ > 0) { --hold_; target = 0.0; }
                }
                expGr_ += (target - expGr_) * (target < expGr_ ? expA_ : expR_);
                const double g = dbToLin(-expGr_);
                s[0] *= g;
                s[1] *= g;
            } else expGr_ = 0.0;
            if (compOn) {
                const double g = dbToLin(-comp_.tick(std::max(std::fabs(s[0]), std::fabs(s[1])))) * makeup_;
                s[0] *= g;
                s[1] *= g;
            } else comp_.gr = 0.0;
        };
        if (dynFirst) { dyn(); eq(); }
        else { eq(); dyn(); }
        double y0 = s[0] * og, y1 = s[1] * og;
        if (bypass) { y0 = x0; y1 = x1; }
        out[0][i] = static_cast<float>(y0);
        if (nch > 1) out[1][i] = static_cast<float>(y1);
        const double pk = std::max(std::fabs(y0), std::fabs(y1));
        outPk_ = std::max(outPk_, pk);
        if (pk > 1.0) clip_ = true;
        vu_ += (0.5 * (y0 * y0 + y1 * y1) - vu_) * vuC_;
    }
}

void EmberStripEngine::publish(hem::rack::Telemetry& t) {
    // VU: a sine peaking at CALIBRATION dBFS reads 0 VU
    t.set(kTVu, static_cast<float>(10.0 * std::log10(std::max(2.0 * vu_, 1e-20)) - P(kCalibration)));
    t.set(kTExp, static_cast<float>(expGr_));
    t.set(kTComp, static_cast<float>(comp_.gr));
    t.set(kTClip, clip_ ? 1.0f : 0.0f);
    t.set(kTOutPk, static_cast<float>(linToDb(outPk_)));
    outPk_ *= 0.7;
}

} // namespace hem::emberstrip
