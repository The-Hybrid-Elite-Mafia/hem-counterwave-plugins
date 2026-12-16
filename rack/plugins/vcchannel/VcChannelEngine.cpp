// HEM VoiceCircuit Vocal Channel - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VcChannelEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::vcch {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kGateFloorDb = -80.0, kGateHyst = 4.0, kGateHoldMs = 50.0;
constexpr int kCtrl = 64;
constexpr double kErMs[2][6] = {{7.1, 11.3, 17.2, 23.9, 31.4, 41.7}, {8.3, 13.1, 19.6, 27.2, 33.8, 43.3}};
constexpr double kErG[6] = {0.52, 0.43, 0.35, 0.27, 0.21, 0.15};
constexpr int kLineBase[8] = {1031, 1327, 1523, 1871, 2053, 2311, 2539, 2803};
// scale steps from the key note (bit n = semitone n allowed)
constexpr unsigned kScaleMask[7] = {0x000, 0xFFF, 0xAB5, 0x5AD, 0x295, 0x4A9, 0x4E9};
constexpr double kRangeLo[3] = {60.0, 80.0, 150.0}, kRangeHi[3] = {350.0, 700.0, 1100.0};

hem::eqs::BandCoefs bandOrWire(int shape, double f, double g, double q, double fs) {
    if (std::fabs(g) < 1e-9) return hem::eqs::BandCoefs{};
    hem::eqs::BandSpec s;
    s.shape = shape;
    s.f = f;
    s.g = g;
    s.q = q;
    s.order = 2;
    return hem::eqs::design(s, fs);
}
std::array<hem::eqs::BandCoefs, VcChannelEngine::kTone> toneCoefs(const std::array<double, kNumParams>& v, double fs) {
    const auto P = [&](int k) { return v[static_cast<std::size_t>(k)]; };
    const double cl = P(kClarity) / 100.0;
    return {bandOrWire(hem::eqs::kLowShelf, kLowHz, P(kEqLow), 0.7071, fs),
            bandOrWire(hem::eqs::kHighShelf, kHighHz, P(kEqHigh), 0.7071, fs),
            bandOrWire(hem::eqs::kBell, kBodyHz, P(kBody), 0.8, fs),
            bandOrWire(hem::eqs::kBell, kPresHz, P(kPresence), 0.9, fs),
            bandOrWire(hem::eqs::kBell, kMudHz, -9.0 * cl, 1.0, fs),
            bandOrWire(hem::eqs::kBell, kClearHz, 3.0 * cl, 0.8, fs)};
}
} // namespace

double VcChannelEngine::toneDb(const std::array<double, kNumParams>& v, double f, double fs) {
    double db = 0.0;
    for (const auto& c : toneCoefs(v, fs)) db += hem::eqs::bandDb(c, f, fs);
    return db;
}

void VcChannelEngine::prepare(double fs, int, int) {
    fs_ = fs;
    comp_.fs = fs;
    inG_.setTime(20.0, fs);
    outG_.setTime(20.0, fs);
    active_.setTime(10.0, fs);
    for (auto& g : grain_) g.prepare(kGrain);
    for (auto& f : formant_) f.prepare();
    for (auto& d : shiftDry_) d.prepare(kShiftLat + 2);
    yin_.prepare(fs);
    fadeStep_ = 1.0 / (0.02 * fs);
    for (auto& w : sat_) w.prepare(2.0 * fs);
    for (auto& o : ovs_) o.setFactorLog2(1);
    for (auto& d : satDry_) d.prepare(kOvsLat + 2);
    for (auto& d : byp_) d.prepare(kLatency + 2);
    for (auto& m : inM_) m.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    an_.prepare(fs);
    gFall_ = std::exp(-1.0 / (0.005 * fs));
    dsEnvC_ = coefFor(2.0, fs);
    dsAtt_ = coefFor(1.0, fs);
    dsRel_ = coefFor(60.0, fs);
    for (int c = 0; c < 2; ++c) {
        er_[static_cast<std::size_t>(c)].prepare(static_cast<int>(0.05 * fs) + 2);
        for (int k = 0; k < 6; ++k) erT_[static_cast<std::size_t>(c)][static_cast<std::size_t>(k)] = static_cast<int>(kErMs[c][k] * 0.001 * fs);
    }
    erC_ = 1.0 - std::exp(-2.0 * kPi * 6000.0 / fs);
    haas_.prepare(static_cast<int>(0.012 * fs) + 2);
    haasHp_.c = bilinear(proto::highPass(0.7071), 2.0 * kPi * 300.0 / fs);
    for (auto& b : fxBuf_) b.prepare(static_cast<int>(1.05 * fs) + 4);
    fxLpC_ = 1.0 - std::exp(-2.0 * kPi * 6000.0 / fs);
    for (int k = 0; k < 8; ++k) {
        lineLen_[static_cast<std::size_t>(k)] = std::max(16, static_cast<int>(std::lround(kLineBase[k] * fs / 48000.0)));
        line_[static_cast<std::size_t>(k)].prepare(lineLen_[static_cast<std::size_t>(k)] + 2);
    }
    pre_.prepare(static_cast<int>(0.125 * fs) + 2);
    revDampC_ = 1.0 - std::exp(-2.0 * kPi * 7000.0 / fs);
    dirty_ = true;
    configure();
    inG_.snap(dbToLin(P(kInput)));
    outG_.snap(dbToLin(P(kOutput)));
    active_.snap(P(kActive) > 0.5 ? 1.0 : 0.0);
    reset();
}

void VcChannelEngine::reset() {
    comp_.reset();
    for (auto& g : grain_) g.reset();
    for (auto& f : formant_) f.reset();
    for (auto& d : shiftDry_) d.reset();
    yin_.reset();
    shiftRun_ = false;
    shiftFade_ = 0.0;
    warm_ = 0;
    ctrl_ = 0;
    corr_ = corrTarget_ = 0.0;
    for (auto& b : dsHp_) b.reset();
    for (auto& s : dsShelf_) { s.set(0, hem::eqs::BandCoefs{}); s.reset(); }
    dsEnv_ = dsCut_ = dsShown_ = 0.0;
    dsCount_ = 0;
    for (auto& t : tone_) t.reset();
    for (auto& w : sat_) w.reset();
    for (auto& o : ovs_) o.reset();
    for (auto& d : satDry_) d.reset();
    for (auto& t : satTone_) t.reset();
    for (auto& b : airHp_) b.reset();
    for (auto& b : airHp2_) b.reset();
    for (auto& s : airShelf_) s.reset();
    for (auto& d : er_) d.reset();
    erLp_ = {};
    haas_.reset();
    haasHp_.reset();
    for (auto& b : fxBuf_) b.reset();
    fxFb_ = {};
    fxLp_ = {};
    for (auto& l : line_) l.reset();
    lineLp_ = {};
    pre_.reset();
    for (auto& d : byp_) d.reset();
    gateEnv_ = 0.0;
    gateGain_ = P(kGateThr) <= kGateOff + 0.01 ? 1.0 : 0.0;
    gateOpen_ = false;
    gateHold_ = 0;
}

void VcChannelEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    v_[static_cast<std::size_t>(i)] = v;
    if (i == kInput) inG_.target = dbToLin(v);
    else if (i == kOutput) outG_.target = dbToLin(v);
    else if (i == kActive) active_.target = v > 0.5 ? 1.0 : 0.0;
    dirty_ = true;
}

void VcChannelEngine::configure() {
    dirty_ = false;
    gAtt_ = coefFor(P(kGateAttack), fs_);
    gRel_ = coefFor(P(kGateRelease), fs_);
    comp_.model = CompModel::Vca;
    comp_.thrDb = P(kCompThr);
    comp_.ratio = P(kCompRatio);
    comp_.kneeDb = 6.0;
    comp_.attackMs = 5.0;
    comp_.releaseMs = 120.0;
    comp_.configure();
    compGain_ = dbToLin(P(kCompGain));
    const Coefs hp = bilinear(proto::highPass(0.7071), 2.0 * kPi * P(kDsFreq) / fs_);
    for (auto& b : dsHp_) b.c = hp;
    const auto tc = toneCoefs(v_, fs_);
    for (auto& t : tone_)
        for (int k = 0; k < kTone; ++k) t.set(k, tc[static_cast<std::size_t>(k)]);
    // saturation: drive, output trim (fundamental of a -12 dBFS peak sine held), tone shelf on the driven sound
    const double drive = dbToLin(24.0 * P(kSatDrive) / 100.0);
    constexpr double kBias = 0.15;
    for (auto& w : sat_) { w.drive = drive; w.bias = kBias; }
    satTrim_ = 1.0;
    if (P(kSatDrive) > 0.0) {
        constexpr double A = 0.25;
        constexpr int N = 64;
        const double tb = std::tanh(kBias);
        double a1 = 0.0;
        for (int n = 0; n < N; ++n) {
            const double s = std::sin(2.0 * kPi * n / N);
            a1 += (std::tanh(drive * A * s + kBias) - tb) / (drive * (1.0 - tb * tb)) * s;
        }
        a1 *= 2.0 / N;
        satTrim_ = a1 > 1e-9 ? A / a1 : 1.0;
    }
    const auto st = bandOrWire(hem::eqs::kHighShelf, 3000.0, 6.0 * P(kSatTone) / 100.0, 0.7071, fs_);
    for (auto& t : satTone_) t.set(0, st);
    satMix_ = P(kSatMix) / 100.0;
    // air
    const Coefs ah = bilinear(proto::highPass(0.7071), 2.0 * kPi * std::min(P(kAirFreq) * 0.5, 0.45 * fs_) / fs_);
    const Coefs ah2 = bilinear(proto::highPass(0.7071), 2.0 * kPi * std::min(P(kAirFreq), 0.45 * fs_) / fs_);
    for (auto& b : airHp_) b.c = ah;
    for (auto& b : airHp2_) b.c = ah2;
    const auto as = bandOrWire(hem::eqs::kHighShelf, std::min(P(kAirFreq), 0.45 * fs_), 10.0 * P(kAirAmount) / 100.0, 0.7071, fs_);
    for (auto& s : airShelf_) s.set(0, as);
    airExc_ = 0.35 * P(kAirAmount) / 100.0;
    airMix_ = P(kAirMix) / 100.0;
    // FX
    const int type = static_cast<int>(std::lround(P(kFxType)));
    if (type != fxType_) {
        for (auto& b : fxBuf_) b.reset();
        for (auto& l : line_) l.reset();
        pre_.reset();
        fxFb_ = {};
        fxLp_ = {};
        lineLp_ = {};
    }
    fxType_ = type;
    if (type == kReverb) {
        const double rt = fxTimeValue(kReverb, P(kFxTime));
        for (int k = 0; k < 8; ++k)
            lineG_[static_cast<std::size_t>(k)] = std::pow(10.0, -3.0 * lineLen_[static_cast<std::size_t>(k)] / (rt * fs_));
    }
    pfMix_ = P(kPfMix) / 100.0;
}

void VcChannelEngine::control() {
    const double dt = kCtrl / fs_;
    const int scale = static_cast<int>(std::lround(P(kScale)));
    corrTarget_ = 0.0;
    if (scale != kScaleOff && yin_.voiced()) {
        const int rg = std::clamp(static_cast<int>(std::lround(P(kRange))), 0, 2);
        const double f = yin_.hz();
        if (f >= kRangeLo[rg] && f <= kRangeHi[rg]) {
            hz_ = f;
            const double m = 69.0 + 12.0 * std::log2(f / referenceHz(P(kReference)));
            const int key = static_cast<int>(std::lround(P(kKey)));
            const unsigned mask = kScaleMask[scale];
            double best = std::round(m), bd = 1e9;
            for (int n = static_cast<int>(std::floor(m)) - 6; n <= static_cast<int>(std::ceil(m)) + 6; ++n) {
                const int step = ((n - key) % 12 + 12) % 12;
                if (!(mask >> step & 1u)) continue;
                if (std::fabs(n - m) < bd) { bd = std::fabs(n - m); best = n; }
            }
            note_ = best;
            corrTarget_ = best - m;
        }
    } else if (scale == kScaleOff) {
        hz_ = 0.0;
    }
    corr_ += (corrTarget_ - corr_) * (1.0 - std::exp(-dt / (corrTarget_ != 0.0 ? 0.015 : 0.05)));
    const double pitch = std::clamp(P(kPitch) + corr_, -24.0, 24.0);
    const double form = P(kFormant) + (P(kLink) > 0.5 ? P(kPitch) : 0.0);
    ratioTarget_ = std::pow(2.0, pitch / 12.0);
    for (auto& f : formant_) f.setShift(std::clamp(form - pitch, -36.0, 36.0));
}

double VcChannelEngine::satTick(int c, double x) {
    return sat_[static_cast<std::size_t>(c)].tick(x) * satTrim_;
}

double VcChannelEngine::reverbTick(double inL, double inR, double& outR) {
    pre_.push(static_cast<float>(0.5 * (inL + inR)));
    const int pd = static_cast<int>(fxRateValue(kReverb, P(kFxRate)) * 0.001 * fs_);
    const double x = pre_.tap(std::max(0, pd));
    double o[8];
    for (int k = 0; k < 8; ++k) {
        const std::size_t s = static_cast<std::size_t>(k);
        double v = line_[s].tap(lineLen_[s] - 1);
        lineLp_[s] += (v - lineLp_[s]) * revDampC_;
        o[k] = lineLp_[s] * lineG_[s];
    }
    // Hadamard mix (lossless), scaled by 1/sqrt(8)
    double h[8];
    for (int k = 0; k < 8; ++k) h[k] = o[k];
    for (int s = 1; s < 8; s <<= 1)
        for (int k = 0; k < 8; k += 2 * s)
            for (int j = k; j < k + s; ++j) {
                const double a = h[j], b = h[j + s];
                h[j] = a + b;
                h[j + s] = a - b;
            }
    constexpr double kNorm = 0.35355339059327373;
    for (int k = 0; k < 8; ++k) line_[static_cast<std::size_t>(k)].push(static_cast<float>(h[k] * kNorm + x * (k % 2 ? -0.5 : 0.5)));
    outR = 0.6 * (o[1] - o[2] + o[5] - o[6]);
    return 0.6 * (o[0] + o[3] - o[4] + o[7]);
}

void VcChannelEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool gateOn = P(kGateThr) > kGateOff + 0.01;
    const double gThr = P(kGateThr);
    const int holdLen = static_cast<int>(kGateHoldMs * 0.001 * fs_);
    const double floorLin = dbToLin(kGateFloorDb);
    const bool shiftWant = std::fabs(P(kPitch)) > 1e-9 || std::fabs(P(kFormant)) > 1e-9 || std::lround(P(kScale)) != kScaleOff;
    const bool scaleOn = std::lround(P(kScale)) != kScaleOff;
    const bool dsOn = P(kDsRange) > 0.0;
    const double dsThr = P(kDsThr), dsMax = P(kDsRange);
    const bool satOn = P(kSatDrive) > 0.0;
    const bool airOn = P(kAirAmount) > 0.0;
    const double depth = P(kDepth) / 100.0;
    const double width = P(kWidth) / 100.0;
    const double fxMix = P(kFxMix) / 100.0;
    const bool fxOn = fxMix > 0.0;
    const double fxDry = std::min(1.0, 2.0 * (1.0 - fxMix)), fxWet = std::min(1.0, 2.0 * fxMix);
    if (fxOn && !fxWas_) {
        for (auto& b : fxBuf_) b.reset();
        for (auto& l : line_) l.reset();
        pre_.reset();
        fxFb_ = {};
        fxLp_ = {};
        lineLp_ = {};
    }
    fxWas_ = fxOn;
    const double chRate = fxRateValue(kChorus, P(kFxRate)), chMs = fxTimeValue(kChorus, P(kFxTime));
    const double dlSamp = std::min(fxTimeValue(kDelay, P(kFxTime)) * 0.001 * fs_, 1.0 * fs_), dlFb = fxRateValue(kDelay, P(kFxRate)) / 100.0;
    for (int i = 0; i < frames; ++i) {
        const double xl0 = in[0][i], xr0 = nch > 1 ? in[1][i] : xl0;
        inM_[0].push(static_cast<float>(xl0));
        inM_[1].push(static_cast<float>(xr0));
        byp_[0].push(static_cast<float>(xl0));
        byp_[1].push(static_cast<float>(xr0));
        if (bypass) {
            const float bl = byp_[0].tap(kLatency), br = byp_[1].tap(kLatency);
            out[0][i] = bl;
            if (nch > 1) out[1][i] = br;
            outM_[0].push(bl);
            outM_[1].push(br);
            an_.push(0.5f * (bl + br));
            continue;
        }
        const double ig = inG_.next();
        double l = xl0 * ig, r = xr0 * ig;
        // ---- GATE
        gateEnv_ = std::max(std::max(std::fabs(l), std::fabs(r)), gateEnv_ * gFall_);
        if (gateOn) {
            const double lvl = linToDb(gateEnv_);
            if (lvl > gThr) { gateOpen_ = true; gateHold_ = holdLen; }
            else if (lvl < gThr - kGateHyst) {
                if (gateHold_ > 0) --gateHold_;
                else gateOpen_ = false;
            }
            const double target = gateOpen_ ? 1.0 : floorLin;
            gateGain_ += (target - gateGain_) * (target > gateGain_ ? gAtt_ : gRel_);
        } else {
            gateGain_ = 1.0;
        }
        l *= gateGain_;
        r *= gateGain_;
        // ---- PITCH / FORMANT (+ correction). Idle = the dry, delayed by the same 1536 samples.
        if (scaleOn) yin_.push(0.5 * (l + r));
        if (++ctrl_ >= kCtrl) { ctrl_ = 0; control(); }
        shiftDry_[0].push(static_cast<float>(l));
        shiftDry_[1].push(static_cast<float>(r));
        const double dl = shiftDry_[0].tap(kShiftLat), dr = shiftDry_[1].tap(kShiftLat);
        if (shiftWant && !shiftRun_) {
            for (auto& g : grain_) g.reset();
            for (auto& f : formant_) f.reset();
            shiftRun_ = true;
            warm_ = kShiftLat; // let the shifter fill before it is heard
        }
        if (shiftRun_) {
            ratio_ += (ratioTarget_ - ratio_) * 0.002;
            const double wl = formant_[0].tick(grain_[0].tick(l, ratio_));
            const double wr = nch > 1 ? formant_[1].tick(grain_[1].tick(r, ratio_)) : wl;
            if (warm_ > 0) --warm_;
            const double target = shiftWant && warm_ == 0 ? 1.0 : 0.0;
            shiftFade_ = target > shiftFade_ ? std::min(target, shiftFade_ + fadeStep_) : std::max(target, shiftFade_ - fadeStep_);
            const double m = shiftFade_ * pfMix_;
            l = dl + m * (wl - dl);
            r = dr + m * (wr - dr);
            if (!shiftWant && shiftFade_ <= 0.0) shiftRun_ = false;
        } else {
            l = dl;
            r = dr;
            ratio_ = ratioTarget_;
        }
        // ---- COMPRESSOR (stereo-linked) + GAIN
        const double cg = dbToLin(-comp_.tick(std::max(std::fabs(l), std::fabs(r)))) * compGain_;
        l *= cg;
        r *= cg;
        // ---- DE-ESSER
        if (dsOn) {
            const double hl = dsHp_[0].tick(l), hr = dsHp_[1].tick(r);
            dsEnv_ += (std::max(hl * hl, hr * hr) - dsEnv_) * dsEnvC_;
            const double lvl = 10.0 * std::log10(std::max(2.0 * dsEnv_, 1e-18));
            const double want = std::clamp((lvl - dsThr) * 0.75, 0.0, dsMax);
            dsCut_ += (want - dsCut_) * (want > dsCut_ ? dsAtt_ : dsRel_);
            if (++dsCount_ >= 16) {
                dsCount_ = 0;
                if (std::fabs(dsCut_ - dsShown_) > 0.05) {
                    dsShown_ = dsCut_;
                    const auto bc = bandOrWire(hem::eqs::kHighShelf, P(kDsFreq) * 0.8, dsShown_ < 0.05 ? 0.0 : -dsShown_, 0.7071, fs_);
                    for (auto& sh : dsShelf_) sh.set(0, bc);
                }
            }
            l = dsShelf_[0].tick(l, 1);
            r = dsShelf_[1].tick(r, 1);
        } else if (dsShown_ != 0.0 || dsCut_ != 0.0) {
            dsCut_ = dsShown_ = 0.0;
            for (auto& sh : dsShelf_) { sh.set(0, hem::eqs::BandCoefs{}); sh.reset(); }
        }
        // ---- EQ (TONE) + VOICE SHAPER
        l = tone_[0].tick(l, kTone);
        r = tone_[1].tick(r, kTone);
        // ---- SATURATION (2x oversampled; the clean path delayed by the same 32 samples)
        satDry_[0].push(static_cast<float>(l));
        satDry_[1].push(static_cast<float>(r));
        const double sdl = satDry_[0].tap(kOvsLat), sdr = satDry_[1].tap(kOvsLat);
        if (satOn && !satWas_) {
            for (auto& o : ovs_) o.reset();
            for (auto& w : sat_) w.reset();
            for (auto& t : satTone_) t.reset();
        }
        satWas_ = satOn;
        if (satOn) {
            const double wl = satTone_[0].tick(ovs_[0].tick(l, [this](double u) { return satTick(0, u); }), 1);
            const double wr = satTone_[1].tick(ovs_[1].tick(r, [this](double u) { return satTick(1, u); }), 1);
            satPk_ = std::max(satPk_, std::fabs(wl - sdl));
            l = sdl + satMix_ * (wl - sdl);
            r = sdr + satMix_ * (wr - sdr);
        } else {
            l = sdl;
            r = sdr;
        }
        // ---- AIR
        if (airOn) {
            const double hl = airHp_[0].tick(l), hr = airHp_[1].tick(r);
            const double el = airHp2_[0].tick(std::tanh(4.0 * hl) * 0.25), er = airHp2_[1].tick(std::tanh(4.0 * hr) * 0.25);
            const double al = airShelf_[0].tick(l, 1) + airExc_ * el, ar = airShelf_[1].tick(r, 1) + airExc_ * er;
            l += airMix_ * (al - l);
            r += airMix_ * (ar - r);
        }
        // ---- DEPTH (early reflections)
        er_[0].push(static_cast<float>(l));
        er_[1].push(static_cast<float>(r));
        if (depth > 0.0) {
            double el = 0.0, err = 0.0;
            for (int k = 0; k < 6; ++k) {
                el += kErG[k] * er_[0].tap(erT_[0][static_cast<std::size_t>(k)]);
                err += kErG[k] * er_[1].tap(erT_[1][static_cast<std::size_t>(k)]);
            }
            erLp_[0] += (el - erLp_[0]) * erC_;
            erLp_[1] += (err - erLp_[1]) * erC_;
            l = l * (1.0 - 0.3 * depth) + 0.7 * depth * erLp_[0];
            r = r * (1.0 - 0.3 * depth) + 0.7 * depth * erLp_[1];
        }
        // ---- WIDTH
        {
            const double m = 0.5 * (l + r);
            double s = 0.5 * (l - r) * width;
            haas_.push(static_cast<float>(haasHp_.tick(m)));
            if (width > 1.0) s += (width - 1.0) * 0.35 * haas_.tap(static_cast<int>(0.012 * fs_));
            if (std::fabs(width - 1.0) > 1e-9) {
                l = m + s;
                r = m - s;
            }
        }
        // ---- FX
        if (fxOn) {
            double wl = 0.0, wr = 0.0;
            fxBuf_[0].push(static_cast<float>(l));
            fxBuf_[1].push(static_cast<float>(r));
            if (fxType_ == kChorus) {
                lfo_ += chRate / fs_;
                if (lfo_ >= 1.0) lfo_ -= 1.0;
                const double base = chMs * 0.001 * fs_, dep = (1.5 + 3.0 * P(kFxTime) / 100.0) * 0.001 * fs_;
                const double a = 2.0 * kPi * lfo_;
                wl = 0.5 * (fxBuf_[0].tapf(base + dep * std::sin(a)) + fxBuf_[0].tapf(base + dep * std::sin(a + kPi)));
                wr = 0.5 * (fxBuf_[1].tapf(base + dep * std::sin(a + 0.5 * kPi)) + fxBuf_[1].tapf(base + dep * std::sin(a + 1.5 * kPi)));
            } else if (fxType_ == kDelay) {
                // the feedback is written back into the same line (repeats darken through a 6 kHz low-pass)
                const double tl = fxBuf_[0].tapf(dlSamp), tr = fxBuf_[1].tapf(dlSamp);
                fxLp_[0] += (tl - fxLp_[0]) * fxLpC_;
                fxLp_[1] += (tr - fxLp_[1]) * fxLpC_;
                wl = fxLp_[0];
                wr = fxLp_[1];
                const std::size_t p0 = static_cast<std::size_t>((fxBuf_[0].pos - 1 + static_cast<int>(fxBuf_[0].buf.size())) % static_cast<int>(fxBuf_[0].buf.size()));
                fxBuf_[0].buf[p0] = static_cast<float>(l + dlFb * wl);
                fxBuf_[1].buf[p0] = static_cast<float>(r + dlFb * wr);
            } else {
                wl = reverbTick(l, r, wr);
            }
            l = fxDry * l + fxWet * wl;
            r = fxDry * r + fxWet * wr;
        }
        // ---- OUTPUT + ACTIVE
        const double og = outG_.next() * active_.next();
        l *= og;
        r *= og;
        out[0][i] = static_cast<float>(nch > 1 ? l : 0.5 * (l + r));
        if (nch > 1) out[1][i] = static_cast<float>(r);
        outM_[0].push(static_cast<float>(l));
        outM_[1].push(static_cast<float>(r));
        an_.push(static_cast<float>(0.5 * (l + r)));
    }
    gateDb_ = linToDb(gateGain_);
}

void VcChannelEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTGate, static_cast<float>(gateDb_));
    t.set(kTGr, static_cast<float>(comp_.gr));
    t.set(kTDs, static_cast<float>(dsCut_));
    t.set(kTSat, static_cast<float>(linToDb(satPk_)));
    satPk_ *= 0.7;
    t.set(kTHz, static_cast<float>(hz_));
    t.set(kTNote, static_cast<float>(note_));
    t.set(kTCorr, static_cast<float>(corr_ * 100.0));
    t.set(kTVoiced, yin_.voiced() && hz_ > 0.0 ? 1.0f : 0.0f);
    const int type = static_cast<int>(std::lround(P(kFxType)));
    t.set(kTFxRate, static_cast<float>(fxRateValue(type, P(kFxRate))));
    t.set(kTFxTime, static_cast<float>(fxTimeValue(type, P(kFxTime))));
    t.set(kTPitchNow, static_cast<float>(P(kPitch) + corr_));
    for (int i = 0; i < hem::dsp::Analyzer::kPoints; ++i) t.set(kTSpec + i, an_.db(i));
}

} // namespace hem::vcch
