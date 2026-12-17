// HEM ImpactGuide - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ImpactGuideEngine.h"

#include <algorithm>
#include <cmath>

namespace hem::impactguide {
using namespace hem::dsp;

namespace {
int idx(double v) { return static_cast<int>(std::lround(v)); }
inline double toDb(double a) { return 20.0 * std::log10(std::max(a, 1e-12)); }
} // namespace

void ImpactGuideEngine::prepare(double fs, int, int) {
    fs_ = fs;
    fft2048_.prepare(2048);
    fft512_.prepare(512);
    win2048_ = hem::rt::hannPeriodic(2048);
    win512_ = hem::rt::hannPeriodic(512);
    for (int c = 0; c < 2; ++c) {
        in_[static_cast<std::size_t>(c)].assign(kMaxN, 0.0);
        out_[static_cast<std::size_t>(c)].assign(2 * kMaxN, 0.0);
        spec_[static_cast<std::size_t>(c)].assign(kMaxN, {});
        dry_[static_cast<std::size_t>(c)].prepare(kMaxN + 1);
    }
    db_.assign(kMaxN / 2 + 1, -200.0);
    pre_.assign(kMaxN / 2 + 2, 0.0);
    gr_.assign(kMaxN / 2 + 1, 0.0);
    grS_.assign(kMaxN / 2 + 1, 0.0);
    weight_.assign(kMaxN / 2 + 1, 0.0);
    an_.prepare(fs);
    for (auto* s : {&wetSel_, &mix_, &outG_}) s->setTime(20.0, fs);
    autoG_.setTime(200.0, fs);
    mix_.snap(P(kMix) / 100.0);
    outG_.snap(dbToLin(P(kOutput)));
    wetSel_.snap(P(kThreshold) < 0.0 ? 1.0 : 0.0);
    autoG_.snap(1.0);
    cVu_ = coefFor(300.0, fs);
    cPow_ = coefFor(1000.0, fs);
    pkFall_ = std::exp(-1.0 / (0.5 * fs));
    mode_ = -1;
    dirty_ = true;
    configure();
    reset();
}

void ImpactGuideEngine::reset() {
    for (int c = 0; c < 2; ++c) {
        std::fill(in_[static_cast<std::size_t>(c)].begin(), in_[static_cast<std::size_t>(c)].end(), 0.0);
        std::fill(out_[static_cast<std::size_t>(c)].begin(), out_[static_cast<std::size_t>(c)].end(), 0.0);
        dry_[static_cast<std::size_t>(c)].reset();
    }
    std::fill(gr_.begin(), gr_.end(), 0.0);
    std::fill(grS_.begin(), grS_.end(), 0.0);
    grDisp_.fill(0.0f);
    pos_ = count_ = outPos_ = 0;
    msIn_ = msOut_ = pkIn_ = pkOut_ = 0.0;
    powIn_ = powWet_ = powOut_ = 0.0;
    autoDb_ = 0.0;
    clipIn_ = clipOut_ = false;
}

void ImpactGuideEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kMix) mix_.target = v / 100.0;
    else if (i == kOutput) outG_.target = dbToLin(v);
    else dirty_ = true;
}

void ImpactGuideEngine::action(int id) {
    if (id == 1) {
        clipIn_ = clipOut_ = false;
        pkIn_ = pkOut_ = 0.0;
    } else if (id == 2) matchReq_.store(true);
}

bool ImpactGuideEngine::outputParam(int& index, double& plain) {
    if (!matchReq_.exchange(false)) return false;
    // LEVEL MATCH: move OUTPUT GAIN so the output's power equals the input's
    const double diff = 10.0 * std::log10((powIn_ + 1e-20) / (powOut_ + 1e-20));
    index = kOutput;
    plain = std::clamp(P(kOutput) + diff, -24.0, 24.0);
    return powIn_ > 1e-12;
}

void ImpactGuideEngine::configure() {
    dirty_ = false;
    const int mode = idx(P(kMode));
    if (mode != mode_) {
        mode_ = mode;
        n_ = fftSize(mode);
        hop_ = n_ / 4;
        for (int c = 0; c < 2; ++c) {
            std::fill(in_[static_cast<std::size_t>(c)].begin(), in_[static_cast<std::size_t>(c)].end(), 0.0);
            std::fill(out_[static_cast<std::size_t>(c)].begin(), out_[static_cast<std::size_t>(c)].end(), 0.0);
        }
        std::fill(gr_.begin(), gr_.end(), 0.0);
        std::fill(grS_.begin(), grS_.end(), 0.0);
        pos_ = count_ = outPos_ = 0;
        for (int i = 0; i < Analyzer::kPoints; ++i)
            dispBin_[static_cast<std::size_t>(i)] = std::clamp(static_cast<int>(std::lround(Analyzer::freqOf(i) / fs_ * n_)), 1, n_ / 2 - 1);
    }
    depth_ = -P(kThreshold);
    kneeW_ = kneeDb(idx(P(kKnee)));
    const double tau = speedMs(P(kSpeed)) * 0.001 * fs_ / hop_; // in frames
    cR_ = 1.0 - std::exp(-1.0 / std::max(tau, 0.05));
    cA_ = 1.0 - std::exp(-4.0 / std::max(tau, 0.05));
    // per-bin weighting: FOCUS + TILT (both make a bin more (+) or less (-) likely to be turned down)
    const int H = n_ / 2;
    const double tilt = P(kTilt) / 100.0 * 3.0;
    for (int k = 1; k < H; ++k) {
        const double f = k * fs_ / n_;
        weight_[static_cast<std::size_t>(k)] = focusDb(f, P(kFocusFreq), P(kFocusGain), idx(P(kFocusShape))) - tilt * std::log2(f / 1000.0);
    }
    wetSel_.target = depth_ > 0.0 ? 1.0 : 0.0;
}

void ImpactGuideEngine::frame() {
    const int N = n_, H = N / 2;
    auto& fft = N == 2048 ? fft2048_ : fft512_;
    const auto& win = N == 2048 ? win2048_ : win512_;
    for (int c = 0; c < 2; ++c) {
        auto& s = spec_[static_cast<std::size_t>(c)];
        const auto& in = in_[static_cast<std::size_t>(c)];
        for (int i = 0; i < N; ++i) s[static_cast<std::size_t>(i)] = {in[static_cast<std::size_t>((pos_ + i) % N)] * win[static_cast<std::size_t>(i)], 0.0};
        fft.forward(s.data());
    }
    // stereo-linked level per bin (dBFS: a full-scale sine reads 0)
    const double norm = 2.0 / (N * 0.5);
    for (int k = 0; k <= H; ++k) {
        const double p = std::max(std::norm(spec_[0][static_cast<std::size_t>(k)]), std::norm(spec_[1][static_cast<std::size_t>(k)]));
        db_[static_cast<std::size_t>(k)] = 10.0 * std::log10(p * norm * norm + 1e-24);
    }
    // smoothed outline: mean of the dB values over about +-1/4 octave (prefix sums)
    pre_[0] = 0.0;
    for (int k = 0; k <= H; ++k) pre_[static_cast<std::size_t>(k + 1)] = pre_[static_cast<std::size_t>(k)] + db_[static_cast<std::size_t>(k)];
    const double margin = 3.0;
    for (int k = 1; k < H; ++k) {
        const int w = std::max(3, static_cast<int>(k * 0.19));
        const int a = std::max(1, k - w), b = std::min(H - 1, k + w);
        const double outline = (pre_[static_cast<std::size_t>(b + 1)] - pre_[static_cast<std::size_t>(a)]) / (b - a + 1);
        const double d = db_[static_cast<std::size_t>(k)];
        double target = 0.0;
        if (depth_ > 0.0 && d > -100.0) {
            const double ex = d - outline - margin + weight_[static_cast<std::size_t>(k)];
            double kn;
            if (kneeW_ <= 0.0) kn = std::max(0.0, ex);
            else if (ex <= -kneeW_ / 2) kn = 0.0;
            else if (ex >= kneeW_ / 2) kn = ex;
            else kn = (ex + kneeW_ / 2) * (ex + kneeW_ / 2) / (2.0 * kneeW_);
            target = std::min(depth_, 0.8 * kn);
        }
        double& g = gr_[static_cast<std::size_t>(k)];
        g += (target - g) * (target > g ? cA_ : cR_);
    }
    // a light smear across neighbouring bins keeps the reduction from ringing
    for (int k = 1; k < H; ++k)
        grS_[static_cast<std::size_t>(k)] = 0.25 * gr_[static_cast<std::size_t>(k - 1)] + 0.5 * gr_[static_cast<std::size_t>(k)] +
                                            0.25 * gr_[static_cast<std::size_t>(std::min(k + 1, H - 1))];
    for (int c = 0; c < 2; ++c) {
        auto& s = spec_[static_cast<std::size_t>(c)];
        for (int k = 1; k < H; ++k) {
            const double g = std::pow(10.0, -grS_[static_cast<std::size_t>(k)] / 20.0);
            s[static_cast<std::size_t>(k)] *= g;
            s[static_cast<std::size_t>(N - k)] = std::conj(s[static_cast<std::size_t>(k)]);
        }
        fft.inverse(s.data());
        auto& out = out_[static_cast<std::size_t>(c)];
        const int L = 2 * N;
        for (int i = 0; i < N; ++i) out[static_cast<std::size_t>((outPos_ + i) % L)] += s[static_cast<std::size_t>(i)].real() * win[static_cast<std::size_t>(i)] / 1.5;
    }
    for (int i = 0; i < Analyzer::kPoints; ++i) {
        const float v = static_cast<float>(grS_[static_cast<std::size_t>(dispBin_[static_cast<std::size_t>(i)])]);
        float& d = grDisp_[static_cast<std::size_t>(i)];
        d = v > d ? v : d * 0.8f + v * 0.2f;
    }
}

double ImpactGuideEngine::grAt(double f) const {
    const int k = std::clamp(static_cast<int>(std::lround(f / fs_ * n_)), 1, n_ / 2 - 1);
    return grS_[static_cast<std::size_t>(k)];
}

void ImpactGuideEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5, autoOn = P(kAutoGain) > 0.5;
    const int N = n_, L = 2 * N;
    for (int i = 0; i < frames; ++i) {
        const double x[2] = {in[0][i], in[nch > 1 ? 1 : 0][i]};
        double w[2], d[2];
        for (int c = 0; c < 2; ++c) {
            const auto cc = static_cast<std::size_t>(c);
            in_[cc][static_cast<std::size_t>(pos_)] = x[c];
            dry_[cc].push(static_cast<float>(x[c]));
            d[c] = dry_[cc].tap(N);
            w[c] = out_[cc][static_cast<std::size_t>(outPos_)];
            out_[cc][static_cast<std::size_t>(outPos_)] = 0.0;
        }
        pos_ = (pos_ + 1) % N;
        outPos_ = (outPos_ + 1) % L;
        if (++count_ >= hop_) {
            count_ = 0;
            frame();
        }
        an_.push(static_cast<float>(0.5 * (x[0] + x[1])));
        // the wet path's lost power (for AUTO GAIN)
        powIn_ += (0.5 * (d[0] * d[0] + d[1] * d[1]) - powIn_) * cPow_;
        powWet_ += (0.5 * (w[0] * w[0] + w[1] * w[1]) - powWet_) * cPow_;
        autoDb_ = autoOn && wetSel_.target > 0.0 ? std::clamp(10.0 * std::log10((powIn_ + 1e-20) / (powWet_ + 1e-20)), 0.0, 12.0) : 0.0;
        autoG_.target = dbToLin(autoDb_);
        const double ag = autoG_.next(), ws = wetSel_.next(), m = mix_.next(), og = outG_.next();
        double y[2];
        for (int c = 0; c < 2; ++c) {
            const double wet = d[c] + (w[c] * ag - d[c]) * ws; // THRESHOLD 0: exactly the time-aligned dry
            y[c] = (d[c] + (wet - d[c]) * m) * og;
            if (bypass) y[c] = d[c];
        }
        out[0][i] = static_cast<float>(y[0]);
        if (nch > 1) out[1][i] = static_cast<float>(y[1]);
        // meters
        msIn_ += (0.5 * (x[0] * x[0] + x[1] * x[1]) - msIn_) * cVu_;
        msOut_ += (0.5 * (y[0] * y[0] + y[1] * y[1]) - msOut_) * cVu_;
        powOut_ += (0.5 * (y[0] * y[0] + y[1] * y[1]) - powOut_) * cPow_;
        const double ai = std::max(std::fabs(x[0]), std::fabs(x[1])), ao = std::max(std::fabs(y[0]), std::fabs(y[1]));
        pkIn_ = ai > pkIn_ ? ai : pkIn_ * pkFall_;
        pkOut_ = ao > pkOut_ ? ao : pkOut_ * pkFall_;
        if (ai > 1.0) clipIn_ = true;
        if (ao > 1.0) clipOut_ = true;
    }
}

void ImpactGuideEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTVuIn, static_cast<float>(10.0 * std::log10(2.0 * msIn_ + 1e-20) + 18.0));
    t.set(kTVuOut, static_cast<float>(10.0 * std::log10(2.0 * msOut_ + 1e-20) + 18.0));
    t.set(kTPkIn, static_cast<float>(toDb(pkIn_)));
    t.set(kTPkOut, static_cast<float>(toDb(pkOut_)));
    t.set(kTClipIn, clipIn_ ? 1.0f : 0.0f);
    t.set(kTClipOut, clipOut_ ? 1.0f : 0.0f);
    t.set(kTAuto, static_cast<float>(autoDb_));
    float mx = 0.0f;
    for (int i = 0; i < Analyzer::kPoints; ++i) {
        t.set(kTSpec + i, an_.db(i));
        t.set(kTGr + i, grDisp_[static_cast<std::size_t>(i)]);
        mx = std::max(mx, grDisp_[static_cast<std::size_t>(i)]);
    }
    t.set(kTMaxGr, mx);
}

} // namespace hem::impactguide
