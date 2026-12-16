// HEM DepthMatrix - layered delay & reverb engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DepthMatrixCore.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::dmatrix {

namespace {
constexpr double kPi = std::numbers::pi;
constexpr int kChunk = 32;
constexpr double kMaxFeedback = 0.95;
constexpr double kAntiDenormal = 1e-20;

inline std::size_t sz(int i) { return static_cast<std::size_t>(i); }

double softSat(double x) noexcept { return std::tanh(x); }
} // namespace

double delayTimeMs(const DelaySettings& d, int tap, double bpm) noexcept {
    double ms = tap == 0 ? d.time1Ms : d.time2Ms;
    if (d.sync) {
        const int div = std::clamp(tap == 0 ? d.div1 : d.div2, 0, kNumDivisions - 1);
        ms = kDivisionBeats[sz(div)] * 60000.0 / std::clamp(bpm, 20.0, 400.0);
    }
    return std::clamp(ms, kMinDelayMs, kMaxDelayMs);
}

// ------------------------------------------------------------------------------------------------ Biquad
void Biquad::lowpass(double hz, double fs, double q) noexcept {
    const double w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 - c) * 0.5 * n;
    b1 = (1.0 - c) * n;
    b2 = b0;
    a1 = -2.0 * c * n;
    a2 = (1.0 - a) * n;
}
void Biquad::highpass(double hz, double fs, double q) noexcept {
    const double w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w), a = std::sin(w) / (2.0 * q), n = 1.0 / (1.0 + a);
    b0 = (1.0 + c) * 0.5 * n;
    b1 = -(1.0 + c) * n;
    b2 = b0;
    a1 = -2.0 * c * n;
    a2 = (1.0 - a) * n;
}

void Biquad::lowShelf(double hz, double fs, double gainDb) noexcept {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w);
    const double al = std::sin(w) / 2.0 * std::sqrt(2.0), sa = 2.0 * std::sqrt(A) * al;
    const double n = 1.0 / ((A + 1.0) + (A - 1.0) * c + sa);
    b0 = A * ((A + 1.0) - (A - 1.0) * c + sa) * n;
    b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * c) * n;
    b2 = A * ((A + 1.0) - (A - 1.0) * c - sa) * n;
    a1 = -2.0 * ((A - 1.0) + (A + 1.0) * c) * n;
    a2 = ((A + 1.0) + (A - 1.0) * c - sa) * n;
}
void Biquad::highShelf(double hz, double fs, double gainDb) noexcept {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * std::clamp(hz, 10.0, 0.45 * fs) / fs, c = std::cos(w);
    const double al = std::sin(w) / 2.0 * std::sqrt(2.0), sa = 2.0 * std::sqrt(A) * al;
    const double n = 1.0 / ((A + 1.0) - (A - 1.0) * c + sa);
    b0 = A * ((A + 1.0) + (A - 1.0) * c + sa) * n;
    b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c) * n;
    b2 = A * ((A + 1.0) + (A - 1.0) * c - sa) * n;
    a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c) * n;
    a2 = ((A + 1.0) - (A - 1.0) * c - sa) * n;
}

// ------------------------------------------------------------------------------------------------ DelayLine
void DelayLine::allocate(std::size_t samples) {
    buf_.assign(std::max<std::size_t>(samples, 8), 0.0f);
    pos_ = 0;
}
void DelayLine::clear() noexcept {
    std::fill(buf_.begin(), buf_.end(), 0.0f);
    pos_ = 0;
}
float DelayLine::readInt(std::size_t d) const noexcept {
    const std::size_t n = buf_.size();
    d = std::clamp<std::size_t>(d, 1, n - 1);
    return buf_[(pos_ + n - d) % n];
}
float DelayLine::readLinear(double d) const noexcept {
    const std::size_t n = buf_.size();
    d = std::clamp(d, 1.0, static_cast<double>(n - 2));
    const auto i = static_cast<std::size_t>(d);
    const double f = d - static_cast<double>(i);
    const float a = buf_[(pos_ + n - i) % n], b = buf_[(pos_ + n - i - 1) % n];
    return static_cast<float>(a + f * (b - a));
}
float DelayLine::readCubic(double d) const noexcept {
    const std::size_t n = buf_.size();
    d = std::clamp(d, 2.0, static_cast<double>(n - 3));
    const auto i = static_cast<std::size_t>(d);
    const double f = d - static_cast<double>(i);
    // samples around the read point, newest first: y(-1) = d-1, y0 = d, y1 = d+1, y2 = d+2
    const double ym1 = buf_[(pos_ + n - i + 1) % n], y0 = buf_[(pos_ + n - i) % n], y1 = buf_[(pos_ + n - i - 1) % n],
                 y2 = buf_[(pos_ + n - i - 2) % n];
    const double c1 = 0.5 * (y1 - ym1), c2 = ym1 - 2.5 * y0 + 2.0 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym1) + 1.5 * (y0 - y1);
    return static_cast<float>(((c3 * f + c2) * f + c1) * f + y0);
}

// ------------------------------------------------------------------------------------------------ TapeDelay
void TapeDelay::prepare(double fs) {
    fs_ = fs;
    const auto n = static_cast<std::size_t>((kMaxDelayMs + 60.0 + 20.0) * 0.001 * fs) + 16;
    l_.allocate(n);
    r_.allocate(n);
    timeCoef_ = 1.0 - std::exp(-1.0 / (0.08 * fs)); // tap time glides over ~80 ms like a tape machine
    hpR0_ = std::exp(-2.0 * kPi * 80.0 / fs);
    reset();
}

void TapeDelay::reset() noexcept {
    l_.clear();
    r_.clear();
    t1_ = t2_ = -1.0;
    phase_ = flutter_ = flutterLp_ = 0.0;
    toneL_ = toneR_ = hpL_ = hpR_ = hpXL_ = hpXR_ = 0.0;
    for (int k = 0; k < 6; ++k) ensPhase_[sz(k)] = k / 6.0;
}

void TapeDelay::process(DelayKind kind, const DelaySettings& s, int vso, double width, double bpm, double xl, double xr, double gateIn,
                        double& yl, double& yr) noexcept {
    const double fb = std::clamp(s.feedback, 0.0, 1.0) * kMaxFeedback;
    if (kind == kEnsemble) {
        // six voices on one buffer around TIME 1 (5..40 ms), each with its own slow LFO
        // TIME 1 only (SYNC does not apply: the voices sit 5-40 ms behind, far below any note value)
        (void)bpm;
        const double base = std::clamp(s.time1Ms, 5.0, 40.0) * 0.001 * fs_;
        if (t1_ < 0.0) t1_ = base;
        t1_ += timeCoef_ * (base - t1_);
        const double depth = std::min(std::clamp(s.modDepth, 0.0, 1.0) * 0.006 * fs_, t1_ - 2.0);
        static constexpr double kRate[6] = {1.0, 1.13, 0.87, 1.29, 0.79, 1.07};
        static constexpr double kPan[6] = {-1.0, -0.6, -0.2, 0.2, 0.6, 1.0};
        double L = 0.0, R = 0.0;
        double voice[6] = {};
        for (int k = 0; k < 6; ++k) {
            double& ph = ensPhase_[sz(k)];
            ph += std::clamp(s.modRateHz, 0.05, 10.0) * kRate[k] / fs_;
            if (ph >= 1.0) ph -= 1.0;
            const double v = l_.readCubic(t1_ + depth * 0.5 * (1.0 + std::sin(2.0 * kPi * ph)));
            voice[k] = v;
            const double p = kPan[k] * std::clamp(width, 0.0, 1.0);
            L += v * std::sqrt(0.5 * (1.0 - p));
            R += v * std::sqrt(0.5 * (1.0 + p));
        }
        // feedback: the voices' plain average (coherent gain 1) through soft saturation, so the loop gain stays below 0.6
        double sum = 0.0;
        for (int k = 0; k < 6; ++k) sum += voice[k];
        L *= 0.5773502691896258; // 1 / sqrt(3): six uncorrelated voices keep about the input's level
        R *= 0.5773502691896258;
        const double m = 0.5 * (xl + xr) * gateIn + 0.6 * fb * softSat(sum / 6.0);
        l_.write(static_cast<float>(m + kAntiDenormal));
        yl = L;
        yr = R;
        return;
    }
    // ---- tape echoes
    double t1 = delayTimeMs(s, 0, bpm), t2 = (kind == kSlapback) ? t1 : delayTimeMs(s, 1, bpm);
    const double off = std::clamp(s.offsetMs, -50.0, 50.0);
    t1 = std::max(1.0, t1 - 0.5 * off) * 0.001 * fs_;
    t2 = std::max(1.0, t2 + 0.5 * off) * 0.001 * fs_;
    if (t1_ < 0.0) {
        t1_ = t1;
        t2_ = t2;
    }
    t1_ += timeCoef_ * (t1 - t1_);
    t2_ += timeCoef_ * (t2 - t2_);
    // wow (sine at MOD RATE) + flutter (filtered noise), up to 2 ms at MOD DEPTH 100 %
    double wowMs = 2.0, toneHz = 7000.0;
    if (kind == kSlapback) {
        static constexpr double kWow[3] = {1.6, 1.0, 0.5}, kTone[3] = {3000.0, 6500.0, 16000.0};
        wowMs *= kWow[std::clamp(vso, 0, 2)];
        toneHz = kTone[std::clamp(vso, 0, 2)];
    }
    phase_ += std::clamp(s.modRateHz, 0.05, 10.0) / fs_;
    if (phase_ >= 1.0) phase_ -= 1.0;
    rng_ = rng_ * 1664525u + 1013904223u;
    const double noise = (static_cast<double>(rng_ >> 8) / 8388608.0) - 1.0;
    flutterLp_ += (12.0 / fs_) * (noise - flutterLp_) * 2.0 * kPi;
    const double depth = std::clamp(s.modDepth, 0.0, 1.0) * wowMs * 0.001 * fs_;
    const double mL = depth * (std::sin(2.0 * kPi * phase_) * 0.85 + flutterLp_ * 3.0 * 0.15);
    const double mR = depth * (std::sin(2.0 * kPi * phase_ + 0.5 * kPi) * 0.85 - flutterLp_ * 3.0 * 0.15);
    const double rl = l_.readCubic(std::max(2.0, t1_ + mL)), rr = r_.readCubic(std::max(2.0, t2_ + mR));
    // feedback: tape tone (low pass), 80 Hz high pass, soft saturation
    const double c = 1.0 - std::exp(-2.0 * kPi * toneHz / fs_);
    toneL_ += c * (rl - toneL_);
    toneR_ += c * (rr - toneR_);
    const double hl = toneL_ - hpXL_ + hpR0_ * hpL_;
    hpXL_ = toneL_;
    hpL_ = hl;
    const double hr = toneR_ - hpXR_ + hpR0_ * hpR_;
    hpXR_ = toneR_;
    hpR_ = hr;
    l_.write(static_cast<float>(xl * gateIn + fb * softSat(hl) + kAntiDenormal));
    r_.write(static_cast<float>(xr * gateIn + fb * softSat(hr) + kAntiDenormal));
    if (kind == kSlapback) {
        // the first repeat carries the tape colour too
        yl = toneL_;
        yr = toneR_;
    } else {
        yl = rl;
        yr = rr;
    }
}

// ------------------------------------------------------------------------------------------------ FDN reverb
void Fdn::prepare(double fs, ReverbKind kind) {
    fs_ = fs;
    kind_ = kind;
    // line lengths (ms), mutually prime-ish, per type
    static constexpr double kLen[4][N] = {
        {11.3, 13.7, 17.1, 19.9, 23.3, 27.1, 29.9, 33.7},   // plate
        {7.1, 9.1, 11.3, 13.9, 16.1, 19.3, 22.1, 25.7},     // room
        {29.1, 33.3, 37.3, 41.9, 47.1, 53.3, 59.9, 67.1},   // hall
        {61.3, 71.1, 83.3, 97.1, 109.3, 127.1, 139.3, 157.1}, // huge
    };
    static constexpr double kAp[4][4] = {{1.3, 2.1, 3.3, 4.7}, {0.9, 1.7, 2.3, 3.1}, {2.1, 3.7, 5.3, 7.9}, {3.3, 5.9, 8.7, 12.1}};
    static constexpr double kApG[4] = {0.72, 0.55, 0.65, 0.7};
    static constexpr double kMod[4][2] = {{0.0, 0.0}, {0.0, 0.0}, {0.25, 0.31}, {0.8, 0.17}}; // ms depth, Hz
    const int k = static_cast<int>(kind);
    double longest = 0.0;
    for (int i = 0; i < N; ++i) {
        baseLen_[sz(i)] = kLen[k][i] * 0.001 * fs;
        longest = std::max(longest, baseLen_[sz(i)]);
    }
    modDepth_ = kMod[k][0] * 0.001 * fs;
    modRate_ = kMod[k][1];
    for (auto& l : lines_) l.allocate(static_cast<std::size_t>(longest * kMaxSize + modDepth_ * 2.0) + 16);
    for (int c = 0; c < 2; ++c)
        for (int a = 0; a < 4; ++a) {
            // the right channel's diffusers are 7 % longer so the two sides decorrelate
            apLen_[sz(c * 4 + a)] = std::round(kAp[k][a] * (c == 0 ? 1.0 : 1.07) * 0.001 * fs);
            ap_[sz(c * 4 + a)].allocate(static_cast<std::size_t>(apLen_[sz(c * 4 + a)]) + 4);
        }
    apG_ = kApG[k];
    erCount_ = 0;
    if (kind == kRoom) {
        static constexpr double ms[6] = {3.1, 5.7, 8.3, 11.9, 15.1, 19.7}, g[6] = {0.55, 0.45, 0.38, 0.3, 0.24, 0.18};
        for (int i = 0; i < 6; ++i) {
            erMs_[sz(i)] = ms[i];
            erGain_[sz(i)] = g[i];
        }
        erCount_ = 6;
    } else if (kind == kHall) {
        static constexpr double ms[6] = {9.7, 17.3, 23.9, 31.1, 41.3, 52.7}, g[6] = {0.42, 0.36, 0.3, 0.26, 0.2, 0.15};
        for (int i = 0; i < 6; ++i) {
            erMs_[sz(i)] = ms[i];
            erGain_[sz(i)] = g[i];
        }
        erCount_ = 6;
    }
    const auto pre = static_cast<std::size_t>((kMaxPredelayMs + 60.0 * kMaxSize) * 0.001 * fs) + 16;
    preL_.allocate(pre);
    preR_.allocate(pre);
    // output level: about the same loudness for every type at the same decay
    static constexpr double kOut[4] = {0.55, 0.75, 0.5, 0.4};
    outGain_ = kOut[k];
    reset();
}

void Fdn::reset() noexcept {
    for (auto& l : lines_) l.clear();
    for (auto& a : ap_) a.clear();
    preL_.clear();
    preR_.clear();
    for (auto& b : shelfLo_) b.clear();
    for (auto& b : shelfHi_) b.clear();
    len_.fill(-1.0);
    modPhase_ = 0.0;
    lastRt_ = lastLo_ = lastHi_ = lastSize_ = -1.0;
    sizeNow_ = -1.0;
}

void Fdn::updateGains(const ReverbSettings& s) noexcept {
    const double rt = std::clamp(s.rt, kMinRt, kMaxRt), lo = std::clamp(s.rtLow, kMinRt, kMaxRt), hi = std::clamp(s.rtHigh, kMinRt, kMaxRt);
    for (int i = 0; i < N; ++i) {
        const double L = baseLen_[sz(i)] * sizeNow_;
        // -60 dB after rt seconds: per pass of L samples the gain is -60 * L / (rt * fs) dB
        const double dbM = -60.0 * L / (rt * fs_), dbL = -60.0 * L / (lo * fs_), dbH = -60.0 * L / (hi * fs_);
        gM_[sz(i)] = std::pow(10.0, dbM / 20.0);
        shelfLo_[sz(i)].lowShelf(250.0, fs_, dbL - dbM);
        shelfHi_[sz(i)].highShelf(4000.0, fs_, dbH - dbM);
    }
    lastRt_ = s.rt;
    lastLo_ = s.rtLow;
    lastHi_ = s.rtHigh;
    lastSize_ = sizeNow_;
}

void Fdn::process(const ReverbSettings& s, double xl, double xr, double& yl, double& yr) noexcept {
    const double size = std::clamp(s.size, kMinSize, kMaxSize);
    if (sizeNow_ < 0.0) sizeNow_ = size;
    sizeNow_ += 0.0004 * (size - sizeNow_);
    if (s.rt != lastRt_ || s.rtLow != lastLo_ || s.rtHigh != lastHi_ || std::abs(sizeNow_ - lastSize_) > 1e-4) updateGains(s);
    // predelay + early reflections
    preL_.write(static_cast<float>(xl));
    preR_.write(static_cast<float>(xr));
    const auto pd = static_cast<std::size_t>(std::clamp(s.predelayMs, 0.0, kMaxPredelayMs) * 0.001 * fs_) + 1;
    double dl = preL_.readInt(pd), dr = preR_.readInt(pd);
    double el = 0.0, er = 0.0;
    for (int i = 0; i < erCount_; ++i) {
        const auto t = pd + static_cast<std::size_t>(erMs_[sz(i)] * sizeNow_ * 0.001 * fs_);
        el += erGain_[sz(i)] * preL_.readInt(i % 2 ? t + 7 : t);
        er += erGain_[sz(i)] * preR_.readInt(i % 2 ? t : t + 7);
    }
    // input diffusion (Schroeder all-passes)
    for (int c = 0; c < 2; ++c) {
        double& x = c == 0 ? dl : dr;
        for (int a = 0; a < 4; ++a) {
            DelayLine& ap = ap_[sz(c * 4 + a)];
            const double v = ap.readInt(static_cast<std::size_t>(apLen_[sz(c * 4 + a)]));
            const double w = x + apG_ * v;
            ap.write(static_cast<float>(w + kAntiDenormal));
            x = -apG_ * w + v;
        }
    }
    // the network
    modPhase_ += modRate_ / fs_;
    if (modPhase_ >= 1.0) modPhase_ -= 1.0;
    std::array<double, N> v{};
    for (int i = 0; i < N; ++i) {
        const double target = baseLen_[sz(i)] * sizeNow_;
        double& L = len_[sz(i)];
        if (L < 0.0) L = target;
        L += 0.0004 * (target - L);
        // whole-sample reads keep the highs (a fractional read is a low pass on every pass); the modulated lines of
        // HALL / HUGE use cubic interpolation
        double x = 0.0;
        if (modDepth_ > 0.0 && i < 4)
            x = lines_[sz(i)].readCubic(L + modDepth_ * (1.0 + std::sin(2.0 * kPi * (modPhase_ + 0.25 * i))));
        else
            x = lines_[sz(i)].readInt(static_cast<std::size_t>(L + 0.5));
        // three-band decay
        v[sz(i)] = gM_[sz(i)] * shelfHi_[sz(i)].run(shelfLo_[sz(i)].run(x));
    }
    const double outL = (v[0] - v[1] + v[2] - v[3] + v[4] - v[5] + v[6] - v[7]);
    const double outR = (v[0] + v[1] - v[2] - v[3] + v[4] + v[5] - v[6] - v[7]);
    // Hadamard 8 (fast transform), energy preserving
    for (int h = 1; h < N; h <<= 1)
        for (int i = 0; i < N; i += h << 1)
            for (int j = i; j < i + h; ++j) {
                const double a = v[sz(j)], b = v[sz(j + h)];
                v[sz(j)] = a + b;
                v[sz(j + h)] = a - b;
            }
    constexpr double kNorm = 0.35355339059327373; // 1 / sqrt(8)
    for (int i = 0; i < N; ++i) lines_[sz(i)].write(static_cast<float>(v[sz(i)] * kNorm + (i % 2 == 0 ? dl : dr) * 0.5 + kAntiDenormal));
    yl = (outL * kNorm + el) * outGain_;
    yr = (outR * kNorm + er) * outGain_;
}

// ------------------------------------------------------------------------------------------------ engine
void DepthMatrixCore::prepare(double sampleRate, int channels) {
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    channels_ = std::clamp(channels, 1, kMaxChannels);
    for (auto& d : delays_) d.prepare(fs_);
    for (int r = 0; r < kReverbs; ++r) reverbs_[sz(r)].prepare(fs_, static_cast<ReverbKind>(r));
    reset();
}

void DepthMatrixCore::reset() noexcept {
    for (auto& d : delays_) d.reset();
    for (auto& r : reverbs_) r.reset();
    for (auto& s : hp_)
        for (auto& b : s) b.clear();
    for (auto& s : lp_)
        for (auto& b : s) b.clear();
    hpSet_.fill(-1.0);
    lpSet_.fill(-1.0);
    envFast_ = envSlow_ = gate_ = 0.0;
    hold_ = 0;
    armed_ = true;
    primed_ = false;
    wasActive_.fill(true); // reset() already cleared every engine
    for (auto& p : inPeak_) p.store(0.0f);
    for (auto& p : outPeak_) p.store(0.0f);
}

void DepthMatrixCore::process(const float* const* in, float* const* out, int channels, int frames, const Settings& s) noexcept {
    const int ch = std::clamp(std::min(channels, channels_), 1, kMaxChannels);
    bool anySolo = false;
    for (const auto& st : s.strip) anySolo = anySolo || (st.solo && st.enabled);
    // targets
    std::array<double, kStrips> stripT{};
    std::array<bool, kStrips> active{};
    for (int k = 0; k < kStrips; ++k) {
        const StripSettings& st = s.strip[sz(k)];
        active[sz(k)] = st.enabled;
        stripT[sz(k)] = (st.enabled && !st.mute && (!anySolo || st.solo)) ? std::max(0.0, st.gain) : 0.0;
    }
    std::array<std::array<double, kSends>, kDelays> sendT{};
    for (int d = 0; d < kDelays; ++d)
        for (int c = 0; c < kSends; ++c) {
            const StripSettings& st = s.strip[sz(d)];
            const bool reverbOn = c == kSends - 1 || s.strip[sz(kDelays + c)].enabled;
            sendT[sz(d)][sz(c)] = (st.enabled && !st.mute && reverbOn) ? std::max(0.0, s.send[sz(d)][sz(c)]) : 0.0;
        }
    const double inT = std::pow(10.0, std::clamp(s.inputDb, -24.0, 24.0) / 20.0);
    const double outT = std::pow(10.0, std::clamp(s.outputDb, -24.0, 24.0) / 20.0);
    const double wetT = std::clamp(s.wet, 0.0, 1.0), byT = s.bypass ? 1.0 : 0.0;
    if (!primed_) {
        stripGain_ = stripT;
        send_ = sendT;
        inGain_ = inT;
        outGain_ = outT;
        wet_ = wetT;
        by_ = byT;
        primed_ = true;
    }
    // strip filters (coefficients only when a setting moved; state kept)
    for (int k = 0; k < kStrips; ++k) {
        const StripSettings& st = s.strip[sz(k)];
        if (st.hpHz != hpSet_[sz(k)]) {
            for (auto& b : hp_[sz(k)]) b.highpass(std::clamp(st.hpHz, 20.0, 1000.0), fs_);
            hpSet_[sz(k)] = st.hpHz;
        }
        if (st.lpHz != lpSet_[sz(k)]) {
            for (auto& b : lp_[sz(k)]) b.lowpass(std::clamp(st.lpHz, 1000.0, 20000.0), fs_);
            lpSet_[sz(k)] = st.lpHz;
        }
    }
    // engines switched on again start from silence (no stale tail)
    for (int k = 0; k < kStrips; ++k) {
        if (active[sz(k)] && !wasActive_[sz(k)]) {
            if (k < kDelays) delays_[sz(k)].reset();
            else reverbs_[sz(k - kDelays)].reset();
            for (auto& b : hp_[sz(k)]) b.clear();
            for (auto& b : lp_[sz(k)]) b.clear();
        }
        wasActive_[sz(k)] = active[sz(k)];
    }
    int run = 0;
    for (int k = 0; k < kStrips; ++k) run += active[sz(k)] ? 1 : 0;
    enginesRun_ = run;

    const double rampDiv = 1.0 / kChunk;
    float inPk[2] = {0.0f, 0.0f}, outPk[2] = {0.0f, 0.0f};
    const double attack = 1.0 - std::exp(-1.0 / (0.003 * fs_)), release = 1.0 - std::exp(-1.0 / (0.04 * fs_));
    const double slowC = 1.0 - std::exp(-1.0 / (0.12 * fs_)), fastAtt = 1.0 - std::exp(-1.0 / (0.0005 * fs_)),
                 fastRel = 1.0 - std::exp(-1.0 / (0.015 * fs_));
    const int holdLen = static_cast<int>(0.15 * fs_);
    bool lamp = false;
    for (int p0 = 0; p0 < frames; p0 += kChunk) {
        const int n = std::min(kChunk, frames - p0);
        // per-chunk linear ramps toward the targets (about 20 ms to settle)
        const double k = std::min(1.0, 1.0 - std::exp(-static_cast<double>(n) / (0.02 * fs_)));
        std::array<double, kStrips> gS0 = stripGain_, gSi{};
        for (int j = 0; j < kStrips; ++j) {
            const double t = stripGain_[sz(j)] + k * (stripT[sz(j)] - stripGain_[sz(j)]);
            const double tt = std::abs(t - stripT[sz(j)]) < 1e-6 ? stripT[sz(j)] : t;
            gSi[sz(j)] = (tt - gS0[sz(j)]) * rampDiv;
            stripGain_[sz(j)] = tt;
        }
        std::array<std::array<double, kSends>, kDelays> sd0 = send_, sdi{};
        for (int d = 0; d < kDelays; ++d)
            for (int c = 0; c < kSends; ++c) {
                const double t = send_[sz(d)][sz(c)] + k * (sendT[sz(d)][sz(c)] - send_[sz(d)][sz(c)]);
                const double tt = std::abs(t - sendT[sz(d)][sz(c)]) < 1e-6 ? sendT[sz(d)][sz(c)] : t;
                sdi[sz(d)][sz(c)] = (tt - sd0[sz(d)][sz(c)]) * rampDiv;
                send_[sz(d)][sz(c)] = tt;
            }
        const auto step = [&](double& cur, double target, double& inc) {
            const double t = cur + k * (target - cur);
            const double tt = std::abs(t - target) < 1e-7 ? target : t;
            inc = (tt - cur) * rampDiv;
            const double start = cur;
            cur = tt;
            return start;
        };
        double inI = 0, outI = 0, wetI = 0, byI = 0;
        double inG = step(inGain_, inT, inI), outG = step(outGain_, outT, outI), wet = step(wet_, wetT, wetI);
        // bypass: linear 10 ms crossfade
        const double byStep = 1.0 / (0.01 * fs_);
        double by = by_;
        (void)byI;
        for (int i = 0; i < n; ++i) {
            const int idx = p0 + i;
            const double dryL = in[0][idx], dryR = in[ch > 1 ? 1 : 0][idx];
            inG += inI;
            outG += outI;
            wet += wetI;
            if (by < byT) by = std::min(byT, by + byStep);
            else if (by > byT) by = std::max(byT, by - byStep);
            for (int j = 0; j < kStrips; ++j) gS0[sz(j)] += gSi[sz(j)];
            for (int d = 0; d < kDelays; ++d)
                for (int c = 0; c < kSends; ++c) sd0[sz(d)][sz(c)] += sdi[sz(d)][sz(c)];
            const double xl = dryL * inG, xr = dryR * inG;
            inPk[0] = std::max(inPk[0], static_cast<float>(std::abs(xl)));
            inPk[1] = std::max(inPk[1], static_cast<float>(std::abs(xr)));
            // trigger echo gate
            double gateT = 1.0;
            if (s.trigEnable) {
                if (s.trigAuto) {
                    // a hit = the short-term level jumps 6 dB over the recent level; re-armed once it falls back
                    // under +2.5 dB (steady noise, held notes and slow swells never fire it)
                    const double a = std::max(std::abs(xl), std::abs(xr));
                    envFast_ += (a > envFast_ ? fastAtt : fastRel) * (a - envFast_);
                    envSlow_ += slowC * (a - envSlow_);
                    const double ratio = envFast_ / (envSlow_ + 1e-5);
                    if (armed_ && ratio > 2.0 && envFast_ > 0.005) {
                        hold_ = holdLen;
                        armed_ = false;
                    } else if (!armed_ && ratio < 1.33) {
                        armed_ = true;
                    }
                    gateT = hold_ > 0 ? 1.0 : 0.0;
                    if (hold_ > 0) --hold_;
                } else {
                    gateT = s.trigManual ? 1.0 : 0.0;
                }
            }
            gate_ += (gateT > gate_ ? attack : release) * (gateT - gate_);
            lamp = lamp || (s.trigEnable && gate_ > 0.5);
            double wl = 0.0, wr = 0.0;
            std::array<std::array<double, 2>, kReverbs> rin{};
            for (int d = 0; d < kDelays; ++d) {
                if (!active[sz(d)]) continue;
                double yl = 0.0, yr = 0.0;
                delays_[sz(d)].process(static_cast<DelayKind>(d), s.delay[sz(d)], s.vso, s.ensembleWidth, s.tempoBpm, xl, xr,
                                       d == kTriggerEcho ? gate_ : 1.0, yl, yr);
                yl = lp_[sz(d)][0].run(hp_[sz(d)][0].run(yl));
                yr = lp_[sz(d)][1].run(hp_[sz(d)][1].run(yr));
                const double toOut = sd0[sz(d)][kSends - 1] * gS0[sz(d)];
                wl += yl * toOut;
                wr += yr * toOut;
                for (int r = 0; r < kReverbs; ++r) {
                    const double g = sd0[sz(d)][sz(r)];
                    rin[sz(r)][0] += yl * g;
                    rin[sz(r)][1] += yr * g;
                }
            }
            for (int r = 0; r < kReverbs; ++r) {
                const int st = kDelays + r;
                if (!active[sz(st)]) continue;
                double yl = 0.0, yr = 0.0;
                reverbs_[sz(r)].process(s.reverb[sz(r)], rin[sz(r)][0], rin[sz(r)][1], yl, yr);
                yl = lp_[sz(st)][0].run(hp_[sz(st)][0].run(yl));
                yr = lp_[sz(st)][1].run(hp_[sz(st)][1].run(yr));
                wl += yl * gS0[sz(st)];
                wr += yr * gS0[sz(st)];
            }
            // WET / DRY, equal power; at 0 % the dry path is untouched
            double ol = dryL, orr = dryR;
            if (wet > 0.0 || inG != 1.0) {
                const double dg = std::cos(0.5 * kPi * wet), wg = std::sin(0.5 * kPi * wet);
                ol = xl * dg + wl * wg;
                orr = xr * dg + wr * wg;
            }
            if (outG != 1.0) {
                ol *= outG;
                orr *= outG;
            }
            if (by > 0.0) {
                ol += by * (dryL - ol);
                orr += by * (dryR - orr);
            }
            if (ch == 1) {
                out[0][idx] = static_cast<float>(0.5 * (ol + orr));
            } else {
                out[0][idx] = static_cast<float>(ol);
                out[1][idx] = static_cast<float>(orr);
            }
            outPk[0] = std::max(outPk[0], std::abs(out[0][idx]));
            outPk[1] = std::max(outPk[1], std::abs(out[ch > 1 ? 1 : 0][idx]));
        }
        by_ = by;
    }
    for (int c = 0; c < 2; ++c) {
        if (inPk[c] > inPeak_[sz(c)].load(std::memory_order_relaxed)) inPeak_[sz(c)].store(inPk[c], std::memory_order_relaxed);
        if (outPk[c] > outPeak_[sz(c)].load(std::memory_order_relaxed)) outPeak_[sz(c)].store(outPk[c], std::memory_order_relaxed);
    }
    gateLamp_.store(lamp, std::memory_order_relaxed);
}

float DepthMatrixCore::takeInputPeak(int ch) noexcept { return inPeak_[sz(std::clamp(ch, 0, 1))].exchange(0.0f, std::memory_order_relaxed); }
float DepthMatrixCore::takeOutputPeak(int ch) noexcept { return outPeak_[sz(std::clamp(ch, 0, 1))].exchange(0.0f, std::memory_order_relaxed); }

} // namespace hem::dmatrix
