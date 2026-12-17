// HEM MonitorSphere - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "MonitorSphereEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::monitorsphere {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi, kDeg = kPi / 180.0, kSound = 343.0, kNorm = 0.5, kBlock = 32;
inline double toDb(double a) { return 20.0 * std::log10(std::max(a, 1e-12)); }
inline double wrap180(double d) {
    while (d > 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;
    return d;
}
} // namespace

void MonitorSphereEngine::prepare(double fs, int, int) {
    fs_ = fs;
    for (auto& l : line_) l.prepare(static_cast<int>(0.002 * fs) + 4);
    sideD_.prepare(static_cast<int>(0.03 * fs) + 4);
    sideLp_.c = bilinear(proto::lowPass(0.7071), 2.0 * kPi * 7000.0 / fs);
    lfeLp_.c = bilinear(proto::lowPass(0.7071), 2.0 * kPi * 120.0 / fs);
    room_.prepare(fs);
    room_.set(0.45, 6000.0);
    amb_.setTime(30.0, fs);
    outL_.setTime(20.0, fs);
    outR_.setTime(20.0, fs);
    amb_.snap(P(kAmbience) / 100.0);
    outL_.snap(dbToLin(P(kOutL)));
    outR_.snap(dbToLin(P(kOutR)));
    pkFall_ = std::exp(-1.0 / (0.5 * fs));
    scene_ = I(kScene);
    slot_ = I(kUserSlot);
    pendingScene_ = pendingSlot_ = -1;
    dirty_ = true;
    configure();
    reset();
}

void MonitorSphereEngine::reset() {
    for (auto& l : line_) l.reset();
    for (auto& s : shadow_) for (auto& f : s) f.z = 0.0;
    for (auto& f : pinna_) f.z = 0.0;
    sideD_.reset();
    sideLp_.reset();
    lfeLp_.reset();
    room_.reset();
    for (auto& e : hpEq_) for (auto& b : e) b.reset();
    pkL_ = pkR_ = 0.0;
    feedPk_.fill(0.0);
    snapPose_ = true;
}

void MonitorSphereEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    const double old = p_[static_cast<std::size_t>(i)];
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kAmbience) amb_.target = v / 100.0;
    else if (i == kOutL) outL_.target = dbToLin(v);
    else if (i == kOutR) outR_.target = dbToLin(v);
    else if (i == kScene) { if (std::lround(v) != std::lround(old)) pendingScene_ = static_cast<int>(std::lround(v)); }
    else if (i == kUserSlot) { if (std::lround(v) != std::lround(old)) pendingSlot_ = static_cast<int>(std::lround(v)); }
    else if (i >= kSceneData) restoring_ = true; // hidden storage only changes when a project / preset is loaded
    dirty_ = true;
}

void MonitorSphereEngine::action(int id) { act_.store(id); }

void MonitorSphereEngine::midiCC(int cc, double value) {
    if (I(kTracking) == 0) return;
    const int dev = I(kDevice);
    if (dev == kDevHost) return;
    const int base = dev == kDevCc16 ? 16 : 1;
    const int axis = cc - base;
    if (axis < 0 || axis > 2) return;
    cc_[static_cast<std::size_t>(axis)] = axis == 0 ? value * 360.0 - 180.0 : value * 180.0 - 90.0;
    ccNew_ = true;
}

void MonitorSphereEngine::queue(int idx, double v) {
    if (outN_ >= static_cast<int>(outQ_.size())) return;
    outQ_[static_cast<std::size_t>(outN_++)] = {idx, v};
    p_[static_cast<std::size_t>(idx)] = v;
}

bool MonitorSphereEngine::outputParam(int& index, double& plain) {
    if (outRd_ >= outN_) {
        outN_ = outRd_ = 0;
        return false;
    }
    index = outQ_[static_cast<std::size_t>(outRd_)].first;
    plain = outQ_[static_cast<std::size_t>(outRd_)].second;
    ++outRd_;
    return true;
}

void MonitorSphereEngine::sceneSwitch(int from, int to) {
    // keep what the old scene looked like, then bring the new one back (if it was ever used)
    for (int v = 0; v < kSceneVals; ++v) queue(kSceneData + from * kSceneVals + v, P(kSceneParams[static_cast<std::size_t>(v)]));
    queue(kSceneUsed + from, 1.0);
    if (P(kSceneUsed + to) > 0.5)
        for (int v = 0; v < kSceneVals; ++v) queue(kSceneParams[static_cast<std::size_t>(v)], P(kSceneData + to * kSceneVals + v));
}

void MonitorSphereEngine::configure() {
    dirty_ = false;
    const int sys = I(kSystem);
    const double f = P(kFrontSpread), sd = P(kSideSpread), rr = P(kRearSpread);
    az_ = {f, -f, 0.0, 0.0, sd, -sd, rr, -rr};
    bool anySolo = false;
    for (int s = 0; s < kSpk; ++s) anySolo = anySolo || P(kSolo0 + s) > 0.5;
    for (int s = 0; s < kSpk; ++s) {
        const bool exists = sys == kSys71 || (sys == kSys51 && s < kLr) || (sys == kSys20 && s <= kR);
        const bool heard = exists && P(kMute0 + s) < 0.5 && (!anySolo || P(kSolo0 + s) > 0.5);
        on_[static_cast<std::size_t>(s)] = heard;
        gain_[static_cast<std::size_t>(s)] = heard ? dbToLin(P(kLevel0 + s) + (s == kC ? P(kCenterTrim) : 0.0)) : 0.0;
    }
    // head radius: the average of circumference / 2 pi and the ear-to-ear arc / pi
    radius_ = 0.5 * (P(kHeadSize) / (2.0 * kPi) + P(kEarToEar) / kPi) * 0.01;
    // headphone correction (generic curves for the type, not a measured headphone)
    const auto w = [&](double hz) { return 2.0 * kPi * hz / fs_; };
    Coefs a, b;
    switch (I(kHpProfile)) {
    case kHpClosed: a = matched(proto::peak(-2.0, 0.8), w(120.0)); b = matched(proto::peak(-3.0, 2.0), w(8000.0)); break;
    case kHpInEar: a = bilinear(proto::lowShelf(-3.0, 0.7071), w(100.0)); b = matched(proto::peak(3.0, 1.0), w(3000.0)); break;
    case kHpOnEar: a = bilinear(proto::lowShelf(3.0, 0.7071), w(60.0)); b = matched(proto::peak(-2.0, 1.5), w(3500.0)); break;
    default: a = bilinear(proto::lowShelf(2.0, 0.7071), w(80.0)); b = matched(proto::peak(-2.0, 2.0), w(6000.0)); break;
    }
    for (int c = 0; c < 2; ++c) {
        hpEq_[0][static_cast<std::size_t>(c)].c = a;
        hpEq_[1][static_cast<std::size_t>(c)].c = b;
    }
}

// head pose -> per speaker / per ear delay targets and filters (once per 32-sample block)
void MonitorSphereEngine::orient(int frames) {
    double ty = 0.0, tp = 0.0, tr = 0.0;
    if (I(kTracking) == 1) {
        if (I(kDevice) == kDevHost) { ty = P(kTrackYaw); tp = P(kTrackPitch); tr = P(kTrackRoll); }
        else { ty = cc_[0]; tp = cc_[1]; tr = cc_[2]; }
        rawYaw_ = ty;
        rawPitch_ = tp;
        rawRoll_ = tr;
        ty = P(kLockY) > 0.5 ? 0.0 : wrap180(ty - P(kCenterYaw));
        tp = P(kLockX) > 0.5 ? 0.0 : tp - P(kCenterPitch);
        tr = P(kLockZ) > 0.5 ? 0.0 : tr - P(kCenterRoll);
    }
    const double yawT = wrap180(P(kRotation) + ty);
    const double k = snapPose_ ? 1.0 : 1.0 - std::exp(-frames / (P(kRate) * 0.001 * fs_));
    snapPose_ = false;
    yaw_ = wrap180(yaw_ + wrap180(yawT - yaw_) * k);
    pitch_ += (tp - pitch_) * k;
    roll_ += (tr - roll_) * k;
    // head rotation R = Rz(yaw) Ry(pitch) Rx(roll); a world direction u is seen in the head frame as R^T u
    const double cy = std::cos(yaw_ * kDeg), sy = std::sin(yaw_ * kDeg), cp = std::cos(pitch_ * kDeg), sp = std::sin(pitch_ * kDeg);
    const double cr = std::cos(roll_ * kDeg), sr = std::sin(roll_ * kDeg);
    const double R[3][3] = {{cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr},
                            {sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr},
                            {-sp, cp * sr, cp * cr}};
    const double a = radius_, w0 = kSound / a;
    for (int s = 0; s < kSpk; ++s) {
        const auto ss = static_cast<std::size_t>(s);
        const double u[3] = {std::cos(az_[ss] * kDeg), std::sin(az_[ss] * kDeg), 0.0};
        double v[3];
        for (int r = 0; r < 3; ++r) v[r] = R[0][r] * u[0] + R[1][r] * u[1] + R[2][r] * u[2];
        for (int e = 0; e < 2; ++e) {
            // angle between the source and this ear's axis (left ear = +y)
            const double ce = std::clamp(e == 0 ? v[1] : -v[1], -1.0, 1.0);
            const double th = std::acos(ce);
            const double itd = th < kPi / 2 ? a / kSound * (1.0 - std::cos(th)) : a / kSound * (1.0 + th - kPi / 2);
            dlyT_[ss][static_cast<std::size_t>(e)] = itd * fs_;
            const double alpha = 1.05 + 0.95 * std::cos(th / kDeg / 150.0 * kPi);
            shadow_[ss][static_cast<std::size_t>(e)].design(alpha / (2.0 * w0), 1.0, 1.0 / (2.0 * w0), 1.0, fs_);
        }
        // pinna: behind = darker (up to -4 dB above 3 kHz), above = a little brighter (+2 dB)
        const double db = (v[0] < 0.0 ? 4.0 * v[0] : 0.0) + 2.0 * v[2];
        const double g = dbToLin(db), wc = 2.0 * kPi * 3000.0;
        pinna_[ss].design(g / wc, 1.0, 1.0 / wc, 1.0, fs_);
    }
}

void MonitorSphereEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    // user actions (from the faceplate)
    switch (act_.exchange(0)) {
    case 1: pkL_ = pkR_ = 0.0; break;
    case 2: // RESTART: forget the centre calibration and the smoothing
        queue(kCenterYaw, 0.0); queue(kCenterPitch, 0.0); queue(kCenterRoll, 0.0);
        cc_ = {};
        snapPose_ = true;
        break;
    case 3: // CENTER CALIBRATE: the current pose becomes straight ahead
        queue(kCenterYaw, rawYaw_); queue(kCenterPitch, rawPitch_); queue(kCenterRoll, rawRoll_);
        break;
    case 4: // SAVE the head model into the selected slot
        queue(kSlotData + 2 * slot_, P(kHeadSize)); queue(kSlotData + 2 * slot_ + 1, P(kEarToEar)); queue(kSlotUsed + slot_, 1.0);
        break;
    case 5: // DELETE the selected slot
        queue(kSlotUsed + slot_, 0.0);
        break;
    default: break;
    }
    if (pendingScene_ >= 0) {
        if (!restoring_) sceneSwitch(scene_, pendingScene_);
        scene_ = pendingScene_;
        pendingScene_ = -1;
    }
    if (pendingSlot_ >= 0) {
        slot_ = pendingSlot_;
        if (!restoring_ && P(kSlotUsed + slot_) > 0.5) {
            queue(kHeadSize, P(kSlotData + 2 * slot_));
            queue(kEarToEar, P(kSlotData + 2 * slot_ + 1));
        }
        pendingSlot_ = -1;
    }
    restoring_ = false;
    if (dirty_) configure();

    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, eqOnly = P(kEqOnly) > 0.5, corr = P(kCorrection) > 0.5, solo = P(kCorrSolo) > 0.5;
    const int fmt = I(kFormat), sys = I(kSystem);
    const double sideDelay = 0.012 * fs_, rearDelay = 0.020 * fs_;
    for (int i0 = 0; i0 < frames; i0 += static_cast<int>(kBlock)) {
        const int n = std::min(static_cast<int>(kBlock), frames - i0);
        const auto dlyStart = dly_;
        orient(n);
        for (int j = 0; j < n; ++j) {
            const int i = i0 + j;
            const double l = in[0][i], r = in[nch > 1 ? 1 : 0][i];
            double yl, yr;
            if (eqOnly) {
                yl = l;
                yr = r;
            } else {
                // speaker feeds
                std::array<double, kSpk> f{};
                const double m = 0.5 * (l + r), s = 0.5 * (l - r);
                sideD_.push(static_cast<float>(sideLp_.tick(s)));
                const double lfe = lfeLp_.tick(m);
                switch (fmt) {
                case kFmtMono: f[kC] = 2.0 * m; break; // one speaker reaches the ears half as loud as a phantom pair
                case kFmtSurround: {
                    const double c = 0.6 * m, sd = sideD_.tapf(sideDelay), rd = sideD_.tapf(rearDelay);
                    f = {l - 0.3 * m, r - 0.3 * m, c, 0.5 * lfe, 0.7 * sd, -0.7 * sd, 0.5 * rd, -0.5 * rd};
                } break;
                case kFmtAmbix: {
                    const int nsp = sys == kSys20 ? 2 : sys == kSys51 ? 5 : 7;
                    const double g = 2.0 / nsp;
                    for (int k = 0; k < kSpk; ++k)
                        if (k != kLfe) f[static_cast<std::size_t>(k)] = g * (l + r * std::sin(az_[static_cast<std::size_t>(k)] * kDeg));
                } break;
                default: f[kL] = l; f[kR] = r; break;
                }
                // fold what the system lacks into its neighbours
                constexpr double h = 0.70710678118654752;
                if (sys != kSys71) { f[kLs] += h * f[kLr]; f[kRs] += h * f[kRr]; f[kLr] = f[kRr] = 0.0; }
                if (sys == kSys20) {
                    // the centre is coherent in both speakers: half each keeps its level
                    f[kL] += 0.5 * f[kC] + h * f[kLs] + 0.5 * f[kLfe];
                    f[kR] += 0.5 * f[kC] + h * f[kRs] + 0.5 * f[kLfe];
                    f[kC] = f[kLs] = f[kRs] = f[kLfe] = 0.0;
                }
                yl = yr = 0.0;
                double roomIn = 0.0;
                const double fr = (j + 1.0) / n;
                for (int k = 0; k < kSpk; ++k) {
                    const auto kk = static_cast<std::size_t>(k);
                    const double x = f[kk] * gain_[kk];
                    feedPk_[kk] = std::fabs(x) > feedPk_[kk] ? std::fabs(x) : feedPk_[kk] * pkFall_;
                    if (k == kLfe) { // the sub is heard equally by both ears
                        yl += x;
                        yr += x;
                        continue;
                    }
                    const double p = pinna_[kk].tick(x);
                    line_[kk].push(static_cast<float>(p));
                    roomIn += x;
                    for (int e = 0; e < 2; ++e) {
                        const auto ee = static_cast<std::size_t>(e);
                        const double d = dlyStart[kk][ee] + (dlyT_[kk][ee] - dlyStart[kk][ee]) * fr;
                        const double y = shadow_[kk][ee].tick(d < 1e-9 ? p : static_cast<double>(line_[kk].tapf(d)));
                        (e == 0 ? yl : yr) += y;
                    }
                }
                yl *= kNorm;
                yr *= kNorm;
                const double am = amb_.next();
                if (am > 0.0) {
                    double wl = roomIn * kNorm, wr = roomIn * kNorm;
                    room_.tick(wl, wr);
                    yl += am * 0.6 * wl;
                    yr += am * 0.6 * wr;
                }
            }
            if (corr || eqOnly || solo) {
                const double cl = hpEq_[1][0].tick(hpEq_[0][0].tick(yl)), cr = hpEq_[1][1].tick(hpEq_[0][1].tick(yr));
                if (solo) { yl = cl - yl; yr = cr - yr; }
                else if (corr || eqOnly) { yl = cl; yr = cr; }
            }
            yl *= outL_.next();
            yr *= outR_.next();
            if (bypass) { yl = l; yr = r; }
            if (nch > 1) {
                out[0][i] = static_cast<float>(yl);
                out[1][i] = static_cast<float>(yr);
            } else out[0][i] = static_cast<float>(0.5 * (yl + yr));
            pkL_ = std::fabs(yl) > pkL_ ? std::fabs(yl) : pkL_ * pkFall_;
            pkR_ = std::fabs(yr) > pkR_ ? std::fabs(yr) : pkR_ * pkFall_;
        }
        dly_ = dlyT_;
    }
    // a tracker on MIDI: show its pose on the TRACK controls (and let the host record it)
    if (ccNew_) {
        ccNew_ = false;
        queue(kTrackYaw, cc_[0]);
        queue(kTrackPitch, cc_[1]);
        queue(kTrackRoll, cc_[2]);
    }
}

void MonitorSphereEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTOutL, static_cast<float>(toDb(pkL_)));
    t.set(kTOutR, static_cast<float>(toDb(pkR_)));
    t.set(kTYaw, static_cast<float>(yaw_));
    t.set(kTPitch, static_cast<float>(pitch_));
    t.set(kTRoll, static_cast<float>(roll_));
    t.set(kTRadius, static_cast<float>(radius_ * 100.0));
    for (int s = 0; s < kSpk; ++s) {
        t.set(kTAz + s, static_cast<float>(wrap180(az_[static_cast<std::size_t>(s)] - yaw_)));
        t.set(kTLvl + s, static_cast<float>(toDb(feedPk_[static_cast<std::size_t>(s)])));
        t.set(kTOn + s, on_[static_cast<std::size_t>(s)] ? 1.0f : 0.0f);
    }
}

} // namespace hem::monitorsphere
