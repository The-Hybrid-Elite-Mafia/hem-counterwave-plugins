// HEM StackLock - analysis, alignment plan and render (see StackLockCore.h).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StackLockCore.h"

#include "FormantShifter.h"
#include "Yin.h"
#include "dsp/Biquad.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace hem::stacklock {
namespace {

constexpr double kBandHz[kBands] = {150.0, 300.0, 600.0, 1200.0, 2400.0, 4000.0, 6500.0, 10000.0};

// centred moving average, half-width h frames, edges use what exists
std::vector<double> box(const std::vector<double>& x, int h) {
    const int n = static_cast<int>(x.size());
    if (h <= 0 || n == 0) return x;
    std::vector<double> c(static_cast<std::size_t>(n) + 1, 0.0), y(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) c[static_cast<std::size_t>(i) + 1] = c[static_cast<std::size_t>(i)] + x[static_cast<std::size_t>(i)];
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - h), b = std::min(n - 1, i + h);
        y[static_cast<std::size_t>(i)] = (c[static_cast<std::size_t>(b) + 1] - c[static_cast<std::size_t>(a)]) / (b - a + 1);
    }
    return y;
}
// two passes = triangular smoothing
std::vector<double> smooth2(const std::vector<double>& x, int h) { return box(box(x, h), h); }

std::vector<double> median(const std::vector<double>& x, int h) {
    const int n = static_cast<int>(x.size());
    if (h <= 0) return x;
    std::vector<double> y(static_cast<std::size_t>(n)), w;
    for (int i = 0; i < n; ++i) {
        w.assign(x.begin() + std::max(0, i - h), x.begin() + std::min(n, i + h + 1));
        std::nth_element(w.begin(), w.begin() + static_cast<long>(w.size() / 2), w.end());
        y[static_cast<std::size_t>(i)] = w[w.size() / 2];
    }
    return y;
}

// a pitch line (semitones) smoothed over its voiced frames: gaps are bridged first so they don't pull the line
std::vector<double> voicedLine(const std::vector<double>& st, const std::vector<char>& v, int medH, int boxH) {
    const int n = static_cast<int>(st.size());
    std::vector<double> f(st);
    int last = -1;
    for (int i = 0; i < n; ++i) {
        if (!v[static_cast<std::size_t>(i)]) continue;
        if (last < 0) for (int k = 0; k < i; ++k) f[static_cast<std::size_t>(k)] = st[static_cast<std::size_t>(i)];
        else
            for (int k = last + 1; k < i; ++k) {
                const double t = static_cast<double>(k - last) / (i - last);
                f[static_cast<std::size_t>(k)] = st[static_cast<std::size_t>(last)] + t * (st[static_cast<std::size_t>(i)] - st[static_cast<std::size_t>(last)]);
            }
        last = i;
    }
    if (last < 0) return std::vector<double>(static_cast<std::size_t>(n), 0.0);
    for (int k = last + 1; k < n; ++k) f[static_cast<std::size_t>(k)] = st[static_cast<std::size_t>(last)];
    return box(median(f, medH), boxH);
}

inline double cubicAt(const std::vector<float>& x, double pos) {
    const int64_t n = static_cast<int64_t>(x.size());
    const int64_t i = static_cast<int64_t>(std::floor(pos));
    const double f = pos - static_cast<double>(i);
    const auto at = [&](int64_t k) { return (k >= 0 && k < n) ? static_cast<double>(x[static_cast<std::size_t>(k)]) : 0.0; };
    const double xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
    if (f == 0.0) return x0;
    const double c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}
inline double linAt(const std::vector<float>& x, double pos) {
    const int64_t n = static_cast<int64_t>(x.size());
    const int64_t i = static_cast<int64_t>(std::floor(pos));
    if (i < 0 || i + 1 >= n) return (i >= 0 && i < n) ? x[static_cast<std::size_t>(i)] : 0.0;
    const double f = pos - static_cast<double>(i);
    return x[static_cast<std::size_t>(i)] + f * (x[static_cast<std::size_t>(i) + 1] - x[static_cast<std::size_t>(i)]);
}

void overview(const std::vector<float>& a, const std::vector<float>* b, std::vector<float>& mn, std::vector<float>& mx) {
    const std::size_t n = a.size(), m = (n + kOvStep - 1) / kOvStep;
    mn.assign(m, 0.0f);
    mx.assign(m, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        const float v = b ? 0.5f * (a[i] + (*b)[i]) : a[i];
        const std::size_t k = i / kOvStep;
        mn[k] = std::min(mn[k], v);
        mx[k] = std::max(mx[k], v);
    }
}

} // namespace

std::shared_ptr<Capture> analyse(double fs, int64_t origin, int chans, std::array<std::vector<float>, 2> audio, uint64_t version) {
    auto c = std::make_shared<Capture>();
    c->fs = fs;
    c->origin = origin;
    c->chans = std::clamp(chans, 1, 2);
    c->len = static_cast<int64_t>(audio[0].size());
    c->a = std::move(audio);
    if (c->chans == 2 && c->a[1].size() != c->a[0].size()) c->a[1].resize(c->a[0].size(), 0.0f);
    c->version = version;
    c->hop = std::max(16, static_cast<int>(std::lround(fs * 0.005)));
    const int hop = c->hop;
    const int64_t n = c->len;
    const int frames = static_cast<int>(n / hop);
    c->feat.assign(static_cast<std::size_t>(frames), {});
    c->eDb.assign(static_cast<std::size_t>(frames), -120.0f);
    c->f0.assign(static_cast<std::size_t>(frames), 0.0f);
    std::array<hem::dsp::Biquad, kBands> bp{};
    for (int b = 0; b < kBands; ++b) {
        const double w = 2.0 * std::numbers::pi * std::min(kBandHz[b], 0.45 * fs) / fs;
        bp[static_cast<std::size_t>(b)].c = hem::dsp::matched(hem::dsp::proto::bandPass(1.4), w);
    }
    hem::voice::Yin yin;
    yin.prepare(fs);
    const int64_t yinDelay = 2 * (static_cast<int64_t>(fs / 2.0 / 60.0) + hem::voice::Yin::kWin / 2);
    std::vector<std::pair<int, float>> est;
    std::array<double, kBands> acc{};
    double tot = 0.0;
    const auto mono = [&](int64_t i) {
        return c->chans == 2 ? 0.5 * (c->a[0][static_cast<std::size_t>(i)] + c->a[1][static_cast<std::size_t>(i)]) : static_cast<double>(c->a[0][static_cast<std::size_t>(i)]);
    };
    for (int64_t i = 0; i < n; ++i) {
        const double x = mono(i);
        for (int b = 0; b < kBands; ++b) {
            const double y = bp[static_cast<std::size_t>(b)].tick(x);
            acc[static_cast<std::size_t>(b)] += y * y;
        }
        tot += x * x;
        if (yin.push(x)) {
            const int64_t centre = i - yinDelay;
            if (centre >= 0) est.emplace_back(static_cast<int>(centre / hop), yin.voiced() ? static_cast<float>(yin.hz()) : 0.0f);
        }
        if ((i + 1) % hop == 0) {
            const int k = static_cast<int>(i / hop);
            if (k < frames) {
                for (int b = 0; b < kBands; ++b)
                    c->feat[static_cast<std::size_t>(k)][static_cast<std::size_t>(b)] = static_cast<float>(10.0 * std::log10(acc[static_cast<std::size_t>(b)] / hop + 1e-12));
                c->eDb[static_cast<std::size_t>(k)] = static_cast<float>(10.0 * std::log10(tot / hop + 1e-12));
            }
            acc.fill(0.0);
            tot = 0.0;
        }
    }
    // pitch per frame: the nearest estimate
    if (!est.empty()) {
        std::size_t e = 0;
        for (int k = 0; k < frames; ++k) {
            while (e + 1 < est.size() && std::abs(est[e + 1].first - k) <= std::abs(est[e].first - k)) ++e;
            if (std::abs(est[e].first - k) <= 2) c->f0[static_cast<std::size_t>(k)] = est[e].second;
        }
    }
    // noise floor: 10th percentile of the frames that hold anything at all
    std::vector<float> s;
    for (float v : c->eDb)
        if (v > -115.0f) s.push_back(v);
    if (!s.empty()) {
        std::nth_element(s.begin(), s.begin() + static_cast<long>(s.size() / 10), s.end());
        c->floorDb = std::max(-90.0f, s[s.size() / 10]);
    } else {
        c->floorDb = -90.0f;
    }
    // voiced frames under the floor gate are not pitch (breath / bleed)
    for (int k = 0; k < frames; ++k)
        if (!c->active(k)) c->f0[static_cast<std::size_t>(k)] = 0.0f;
    // phrases: active runs, gaps under 150 ms bridged, blips under 50 ms dropped
    const int gap = static_cast<int>(0.150 * fs / hop), blip = static_cast<int>(0.050 * fs / hop);
    int k = 0;
    while (k < frames) {
        while (k < frames && !c->active(k)) ++k;
        if (k >= frames) break;
        const int a = k;
        int last = k;
        while (k < frames) {
            if (c->active(k)) last = k;
            else if (k - last > gap) break;
            ++k;
        }
        if (last - a + 1 >= blip) {
            c->markers.push_back(static_cast<double>(origin + static_cast<int64_t>(a) * hop) / fs);
            c->markers.push_back(static_cast<double>(origin + static_cast<int64_t>(last + 1) * hop) / fs);
        }
    }
    overview(c->a[0], c->chans == 2 ? &c->a[1] : nullptr, c->ovMin, c->ovMax);
    return c;
}

Plan plan(const Capture& dub, const Capture* ref, const Settings& s) {
    Plan p;
    p.hop = dub.hop;
    const int N = dub.frames(), hop = dub.hop;
    const double fs = dub.fs, fh = hop / fs;
    if (ref && (ref->fs != dub.fs || ref->hop != hop || ref->frames() < 4)) ref = nullptr;
    p.src.assign(static_cast<std::size_t>(N), 0.0);
    p.st.assign(static_cast<std::size_t>(N), 0.0f);
    p.fmt.assign(static_cast<std::size_t>(N), 0.0f);
    p.gate.assign(static_cast<std::size_t>(N), 1.0f);
    if (N == 0) return p;
    const auto T = [&](int k) { return (static_cast<double>(dub.origin) + static_cast<double>(k) * hop) / fs; };
    std::vector<char> inReg(static_cast<std::size_t>(N), 0);
    for (int k = 0; k < N; ++k) inReg[static_cast<std::size_t>(k)] = s.hasRegion() && T(k) >= s.regA && T(k) < s.regB;
    const auto bypassed = [&](int k) { return s.regBypass && inReg[static_cast<std::size_t>(k)]; };
    const auto refFrame = [&](int k) { return ref ? static_cast<int>(std::lround((T(k) - ref->startSec()) / fh)) : -1; };

    // ------------------------------------------------------------------ time: banded DTW against the reference
    std::vector<double> delta(static_cast<std::size_t>(N), 0.0);   // seconds: source time - output time
    if (ref) {
        const int pool = s.res == 0 ? 4 : s.res == 1 ? 2 : 1;
        const double ph = fh * pool;
        // features: band levels relative to each take's own average active level (a quieter double still matches)
        const auto pooled = [&](const Capture& c, std::vector<std::array<float, kBands>>& out) {
            double sum = 0.0;
            int cnt = 0;
            for (int k = 0; k < c.frames(); ++k)
                if (c.active(k)) { sum += c.eDb[static_cast<std::size_t>(k)]; ++cnt; }
            const double off = cnt > 0 ? sum / cnt : 0.0, fl = c.floorDb - off;
            const int m = c.frames() / pool;
            out.assign(static_cast<std::size_t>(m), {});
            for (int i = 0; i < m; ++i)
                for (int b = 0; b < kBands; ++b) {
                    double v = 0.0;
                    for (int q = 0; q < pool; ++q) v += c.feat[static_cast<std::size_t>(i * pool + q)][static_cast<std::size_t>(b)];
                    out[static_cast<std::size_t>(i)][static_cast<std::size_t>(b)] = static_cast<float>(std::max(v / pool - off, fl - 6.0));
                }
        };
        std::vector<std::array<float, kBands>> fd, fr;
        pooled(dub, fd);
        pooled(*ref, fr);
        const int Nd = static_cast<int>(fd.size()), Nr = static_cast<int>(fr.size());
        const int B = std::max(2, static_cast<int>(std::lround(1.0 / ph)));
        const int W = 2 * B + 1;
        const double rs = ref->startSec(), ds = dub.startSec();
        const int j0 = std::max(0, static_cast<int>(std::ceil((ds - rs) / ph)));
        const int j1 = std::min(Nr, static_cast<int>(std::floor((ds + Nd * ph - rs) / ph)));
        if (j1 - j0 >= 4 && Nd >= 4) {
            const auto diag = [&](int j) { return static_cast<int>(std::lround((rs + j * ph - ds) / ph)); };
            const double kInf = std::numeric_limits<double>::infinity();
            const int rows = j1 - j0;
            std::vector<double> Dprev(static_cast<std::size_t>(W), kInf), Dcur(static_cast<std::size_t>(W), kInf);
            std::vector<uint8_t> dir(static_cast<std::size_t>(rows) * W, 3);
            const auto cost = [&](int j, int i) {
                double c = 0.0;
                for (int b = 0; b < kBands; ++b)
                    c += std::fabs(static_cast<double>(fd[static_cast<std::size_t>(i)][static_cast<std::size_t>(b)]) - fr[static_cast<std::size_t>(j)][static_cast<std::size_t>(b)]);
                return c / kBands;
            };
            constexpr double kStepPen = 1.5;   // dB: a non-diagonal step must buy at least this much match
            int prevBase = 0;
            for (int r = 0; r < rows; ++r) {
                const int j = j0 + r, base = diag(j) - B;
                std::fill(Dcur.begin(), Dcur.end(), kInf);
                for (int w = 0; w < W; ++w) {
                    const int i = base + w;
                    if (i < 0 || i >= Nd) continue;
                    const double c = cost(j, i);
                    double best = (r == 0 || i == 0) ? c : kInf;   // free start on the first row / first dub frame
                    uint8_t d = 3;
                    if (r > 0) {
                        // (j-1, i-1) diagonal, (j-1, i) the dub holds
                        const int wd = i - 1 - prevBase, wv = i - prevBase;
                        if (wd >= 0 && wd < W && Dprev[static_cast<std::size_t>(wd)] + c < best) { best = Dprev[static_cast<std::size_t>(wd)] + c; d = 0; }
                        if (wv >= 0 && wv < W && Dprev[static_cast<std::size_t>(wv)] + c + kStepPen < best) { best = Dprev[static_cast<std::size_t>(wv)] + c + kStepPen; d = 1; }
                    }
                    // (j, i-1): the dub runs ahead
                    if (w > 0 && Dcur[static_cast<std::size_t>(w) - 1] + c + kStepPen < best) { best = Dcur[static_cast<std::size_t>(w) - 1] + c + kStepPen; d = 2; }
                    Dcur[static_cast<std::size_t>(w)] = best;
                    dir[static_cast<std::size_t>(r) * W + static_cast<std::size_t>(w)] = d;
                }
                std::swap(Dprev, Dcur);
                prevBase = base;
            }
            // end: the best cell of the last row
            int w = 0;
            for (int q = 1; q < W; ++q)
                if (Dprev[static_cast<std::size_t>(q)] < Dprev[static_cast<std::size_t>(w)]) w = q;
            std::vector<double> sumI(static_cast<std::size_t>(rows), 0.0);
            std::vector<int> cntI(static_cast<std::size_t>(rows), 0);
            if (std::isfinite(Dprev[static_cast<std::size_t>(w)])) {
                int r = rows - 1;
                while (r >= 0) {
                    const int base = diag(j0 + r) - B, i = base + w;
                    sumI[static_cast<std::size_t>(r)] += i;
                    ++cntI[static_cast<std::size_t>(r)];
                    const uint8_t d = dir[static_cast<std::size_t>(r) * W + static_cast<std::size_t>(w)];
                    if (d == 3) break;
                    if (d == 2) { --w; continue; }
                    const int pb = r > 0 ? diag(j0 + r - 1) - B : base;
                    w = (d == 0 ? i - 1 : i) - pb;
                    --r;
                    if (w < 0 || w >= W) break;
                }
            }
            // offset per reference frame (seconds); rows the path never reached keep their neighbours' value
            std::vector<double> off(static_cast<std::size_t>(rows), 0.0);
            std::vector<char> have(static_cast<std::size_t>(rows), 0);
            for (int r = 0; r < rows; ++r)
                if (cntI[static_cast<std::size_t>(r)]) {
                    const double i = sumI[static_cast<std::size_t>(r)] / cntI[static_cast<std::size_t>(r)];
                    off[static_cast<std::size_t>(r)] = (ds + i * ph) - (rs + (j0 + r) * ph);
                    have[static_cast<std::size_t>(r)] = 1;
                }
            std::vector<double> tmp(off.size());
            for (std::size_t r = 0; r < off.size(); ++r) tmp[r] = off[r];
            off = std::vector<double>(voicedLine(tmp, have, 0, 0));
            for (int k = 0; k < N; ++k) {
                const double jr = (T(k) - rs) / ph - j0;
                const double jc = std::clamp(jr, 0.0, static_cast<double>(rows - 1));
                const int a = static_cast<int>(jc);
                const int b2 = std::min(rows - 1, a + 1);
                const double f = jc - a;
                double d = off[static_cast<std::size_t>(a)] + f * (off[static_cast<std::size_t>(b2)] - off[static_cast<std::size_t>(a)]);
                if (jr < -1.0 || jr > rows) d = 0.0;   // outside the reference: untouched
                delta[static_cast<std::size_t>(k)] = d;
            }
        }
    }
    {
        const auto hA = static_cast<int>(std::lround(0.015 / fh)), hB = static_cast<int>(std::lround(0.060 / fh));
        const auto dA = smooth2(delta, hA), dB = smooth2(delta, hB);
        std::vector<double> mask(static_cast<std::size_t>(N), 1.0);
        if (s.skipRef && ref)
            for (int k = 0; k < N; ++k) mask[static_cast<std::size_t>(k)] = ref->active(refFrame(k)) ? 1.0 : 0.0;
        mask = box(mask, static_cast<int>(std::lround(0.010 / fh)));
        std::vector<double> d(static_cast<std::size_t>(N));
        for (int k = 0; k < N; ++k) {
            const bool rg = inReg[static_cast<std::size_t>(k)];
            const int mode = rg ? s.regTimeMode : s.timeMode;
            double lock = rg ? s.regTime : (s.timeOn ? s.timeLock : 0.0);
            if (bypassed(k)) lock = 0.0;
            d[static_cast<std::size_t>(k)] = (mode == 0 ? dA : dB)[static_cast<std::size_t>(k)] * lock / 100.0 * mask[static_cast<std::size_t>(k)];
        }
        d = box(d, static_cast<int>(std::lround(0.010 / fh)));
        double sum = 0.0, mx = 0.0;
        for (int k = 0; k < N; ++k) {
            double v = static_cast<double>(k) * hop + d[static_cast<std::size_t>(k)] * fs;
            if (k > 0) v = std::max(v, p.src[static_cast<std::size_t>(k) - 1] + 0.25 * hop);
            v = std::clamp(v, 0.0, static_cast<double>(std::max<int64_t>(0, dub.len - 1)));
            p.src[static_cast<std::size_t>(k)] = v;
            const double sh = std::fabs(v - static_cast<double>(k) * hop) / fs * 1000.0;
            sum += sh;
            mx = std::max(mx, sh);
        }
        p.meanShiftMs = sum / N;
        p.maxShiftMs = mx;
        p.timeUsed = mx > 0.01;
    }

    // ------------------------------------------------------------------ pitch
    std::vector<double> corr(static_cast<std::size_t>(N), 0.0);
    if (ref) {
        std::vector<double> sd(static_cast<std::size_t>(N), 0.0), sr(static_cast<std::size_t>(N), 0.0);
        std::vector<char> vd(static_cast<std::size_t>(N), 0), vr(static_cast<std::size_t>(N), 0);
        std::vector<double> diffs;
        for (int k = 0; k < N; ++k) {
            const int ks = std::clamp(static_cast<int>(std::lround(p.src[static_cast<std::size_t>(k)] / hop)), 0, N - 1);
            const int kr = refFrame(k);
            const float a = dub.f0[static_cast<std::size_t>(ks)];
            const float b = (kr >= 0 && kr < ref->frames()) ? ref->f0[static_cast<std::size_t>(kr)] : 0.0f;
            if (a > 0.0f) { vd[static_cast<std::size_t>(k)] = 1; sd[static_cast<std::size_t>(k)] = 12.0 * std::log2(a / 440.0); }
            if (b > 0.0f) { vr[static_cast<std::size_t>(k)] = 1; sr[static_cast<std::size_t>(k)] = 12.0 * std::log2(b / 440.0); }
            if (a > 0.0f && b > 0.0f) diffs.push_back(sd[static_cast<std::size_t>(k)] - sr[static_cast<std::size_t>(k)]);
        }
        if (!diffs.empty()) {
            std::nth_element(diffs.begin(), diffs.begin() + static_cast<long>(diffs.size() / 2), diffs.end());
            p.interval = static_cast<int>(std::lround(diffs[diffs.size() / 2]));
            const bool natural = s.pitchMode == 0;
            const int medH = natural ? 4 : 1, boxH = natural ? static_cast<int>(std::lround(0.075 / fh)) : 0;
            const auto ld = voicedLine(sd, vd, medH, boxH), lr = voicedLine(sr, vr, medH, boxH);
            for (int k = 0; k < N; ++k) {
                if (!vd[static_cast<std::size_t>(k)] || !vr[static_cast<std::size_t>(k)]) continue;
                const double c = lr[static_cast<std::size_t>(k)] + p.interval - ld[static_cast<std::size_t>(k)];
                if (std::fabs(c) > 7.0) continue;   // a pitch-tracking octave slip: leave it
                const bool rg = inReg[static_cast<std::size_t>(k)];
                double lock = rg ? s.regPitch : (s.pitchOn ? s.pitchLock : 0.0);
                if (bypassed(k)) lock = 0.0;
                corr[static_cast<std::size_t>(k)] = c * lock / 100.0;
            }
            corr = box(corr, static_cast<int>(std::lround(0.010 / fh)));
        }
    }
    double csum = 0.0;
    int ccnt = 0;
    std::vector<double> st(static_cast<std::size_t>(N)), fm(static_cast<std::size_t>(N));
    for (int k = 0; k < N; ++k) {
        const bool rg = inReg[static_cast<std::size_t>(k)];
        const double tr = std::round(rg ? s.regTranspose : s.transpose), fine = rg ? s.regFine : s.fine;
        st[static_cast<std::size_t>(k)] = bypassed(k) ? 0.0 : corr[static_cast<std::size_t>(k)] + tr + fine / 100.0;
        fm[static_cast<std::size_t>(k)] = bypassed(k) ? 0.0 : (rg ? s.regFormant : s.formant);
        if (corr[static_cast<std::size_t>(k)] != 0.0) { csum += std::fabs(corr[static_cast<std::size_t>(k)]) * 100.0; ++ccnt; }
    }
    if (s.hasRegion()) {
        st = box(st, static_cast<int>(std::lround(0.005 / fh)));
        fm = box(fm, static_cast<int>(std::lround(0.005 / fh)));
    }
    p.meanCorrCents = ccnt ? csum / ccnt : 0.0;
    for (int k = 0; k < N; ++k) {
        p.st[static_cast<std::size_t>(k)] = static_cast<float>(st[static_cast<std::size_t>(k)]);
        p.fmt[static_cast<std::size_t>(k)] = static_cast<float>(fm[static_cast<std::size_t>(k)]);
        p.pitchUsed = p.pitchUsed || std::fabs(st[static_cast<std::size_t>(k)]) > 1e-4 || std::fabs(fm[static_cast<std::size_t>(k)]) > 1e-4;
    }

    // ------------------------------------------------------------------ noise filter
    if (s.noise != 2) {
        const double thr = dub.floorDb + (s.noise == 0 ? 8.0 : 14.0), range = s.noise == 0 ? 12.0 : 30.0;
        std::vector<double> g(static_cast<std::size_t>(N), 1.0);
        for (int k = 0; k < N; ++k) {
            if (bypassed(k)) continue;
            const int ks = std::clamp(static_cast<int>(std::lround(p.src[static_cast<std::size_t>(k)] / hop)), 0, N - 1);
            const double e = dub.eDb[static_cast<std::size_t>(ks)];
            if (e < thr) g[static_cast<std::size_t>(k)] = std::pow(10.0, -range * std::min(1.0, (thr - e) / 6.0) / 20.0);
        }
        g = box(g, static_cast<int>(std::lround(0.008 / fh)));
        for (int k = 0; k < N; ++k) p.gate[static_cast<std::size_t>(k)] = static_cast<float>(g[static_cast<std::size_t>(k)]);
    }
    return p;
}

std::shared_ptr<Render> render(const Capture& dub, const Plan& p, int stereo, const std::atomic<bool>* cancel, std::atomic<float>* progress) {
    auto r = std::make_shared<Render>();
    r->origin = dub.origin;
    r->len = dub.len;
    r->chans = dub.chans;
    r->info = p;
    const int64_t N = dub.len;
    const int hop = p.hop, F = static_cast<int>(p.src.size());
    const bool ms = dub.chans == 2 && stereo == 2;
    // signals: SUM mono, DUAL L / R, MID-SIDE M / S
    std::array<std::vector<float>, 2> x;
    x[0] = dub.a[0];
    if (dub.chans == 2) {
        x[1] = dub.a[1];
        if (ms)
            for (int64_t i = 0; i < N; ++i) {
                const float l = x[0][static_cast<std::size_t>(i)], rr = x[1][static_cast<std::size_t>(i)];
                x[0][static_cast<std::size_t>(i)] = 0.5f * (l + rr);
                x[1][static_cast<std::size_t>(i)] = 0.5f * (l - rr);
            }
    }
    std::vector<float> mono = x[0];
    if (dub.chans == 2 && !ms)
        for (int64_t i = 0; i < N; ++i) mono[static_cast<std::size_t>(i)] = 0.5f * (x[0][static_cast<std::size_t>(i)] + x[1][static_cast<std::size_t>(i)]);
    const auto frameVal = [&](const auto& v, double n) {
        const double f = std::clamp(n / hop, 0.0, static_cast<double>(std::max(0, F - 1)));
        const int a = static_cast<int>(f), b = std::min(F - 1, a + 1);
        return static_cast<double>(v[static_cast<std::size_t>(a)]) + (f - a) * (static_cast<double>(v[static_cast<std::size_t>(b)]) - v[static_cast<std::size_t>(a)]);
    };
    const auto srcAt = [&](double n) {
        if (F == 0) return n;
        if (n >= static_cast<double>(F - 1) * hop) return p.src[static_cast<std::size_t>(F) - 1] + (n - static_cast<double>(F - 1) * hop);
        return frameVal(p.src, n);
    };
    for (int c = 0; c < dub.chans; ++c) r->a[static_cast<std::size_t>(c)].assign(static_cast<std::size_t>(N), 0.0f);
    if (F == 0 || N == 0) return r;
    const bool warp = p.timeUsed || p.pitchUsed;
    if (!warp) {
        for (int c = 0; c < dub.chans; ++c) r->a[static_cast<std::size_t>(c)] = x[static_cast<std::size_t>(c)];
    } else {
        // ------------------------------------------------------------ WSOLA with per-grain resampling (pitch)
        const int W = 2 * static_cast<int>(std::lround(512.0 * dub.fs / 48000.0)), Ha = W / 4;
        const int S = static_cast<int>(std::lround(0.006 * dub.fs));
        std::vector<double> win(static_cast<std::size_t>(W));
        for (int j = 0; j < W; ++j) win[static_cast<std::size_t>(j)] = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * j / W);
        const int64_t G = (N + W) / Ha + 1;
        std::vector<double> wsum(static_cast<std::size_t>(N), 0.0);
        std::array<std::vector<double>, 2> acc;
        for (int c = 0; c < dub.chans; ++c) acc[static_cast<std::size_t>(c)].assign(static_cast<std::size_t>(N), 0.0);
        double prevStart = 0.0, prevRatio = 1.0;
        const int L = W / 2;
        for (int64_t g = 0; g < G; ++g) {
            if ((g & 63) == 0) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return nullptr;
                if (progress) progress->store(0.8f * static_cast<float>(g) / static_cast<float>(G), std::memory_order_relaxed);
            }
            const int64_t o = g * Ha - W / 2;
            const double centre = std::clamp(static_cast<double>(g * Ha), 0.0, static_cast<double>(N - 1));
            const double ratio = std::pow(2.0, frameVal(p.st, centre) / 12.0);
            const double target = srcAt(centre) - (W / 2) * ratio;
            double start = target;
            if (g > 0) {
                const double natural = prevStart + Ha * prevRatio;
                // a grain the plan leaves untouched over its whole length (BYPASS REGION, SKIP REF, a part with no
                // move) reads the take exactly where it is, so those parts come out bit-identical
                const double oa = std::clamp(static_cast<double>(o), 0.0, static_cast<double>(N - 1)), ob = std::clamp(static_cast<double>(o + W), 0.0, static_cast<double>(N - 1));
                const bool still = ratio == 1.0 && std::fabs(srcAt(oa) - oa) < 0.5 && std::fabs(srcAt(ob) - ob) < 0.5 && std::fabs(target - static_cast<double>(o)) < 0.5;
                if (still) {
                    start = static_cast<double>(o);
                } else if (std::fabs(target - natural) <= 1.0 && ratio == prevRatio) {
                    start = natural;
                } else {
                    // waveform match: the candidate whose first half best continues the previous grain
                    double ne = 0.0;
                    for (int j = 0; j < L; j += 4) {
                        const double v = linAt(mono, natural + j * prevRatio);
                        ne += v * v;
                    }
                    // under -50 dBFS (a gap between words) any start joins: land exactly on the target
                    if (ne > 1e-5 * (L / 4)) {
                        double best = -2.0, bestOff = 0.0;
                        const auto score = [&](double off) {
                            double xy = 0.0, yy = 1e-12;
                            for (int j = 0; j < L; j += 4) {
                                const double a = linAt(mono, natural + j * prevRatio), b = linAt(mono, target + off + j * ratio);
                                xy += a * b;
                                yy += b * b;
                            }
                            // a slight pull toward the target so the warp settles back on it between moves
                            return xy / std::sqrt(yy * ne) - 0.04 * std::fabs(off) / S;
                        };
                        for (int off = -S; off <= S; off += 4) {
                            const double v = score(off);
                            if (v > best) { best = v; bestOff = off; }
                        }
                        const double c0 = bestOff;
                        for (int off = -3; off <= 3; ++off) {
                            if (off == 0) continue;
                            const double v = score(c0 + off);
                            if (v > best) { best = v; bestOff = c0 + off; }
                        }
                        // the exact target when it joins (almost) as well: the warp then lands back on the
                        // untouched take wherever the plan says "no move"
                        if (score(0.0) >= best - 0.02) bestOff = 0.0;
                        start = target + bestOff;
                    }
                }
            }
            prevStart = start;
            prevRatio = ratio;
            const double centreSrc = start + (W / 2) * ratio;   // where this grain's middle reads
            for (int c = 0; c < dub.chans; ++c) {
                // the side of MID-SIDE is moved in time only
                const bool timeOnly = ms && c == 1;
                const double rr = timeOnly ? 1.0 : ratio, st0 = timeOnly ? centreSrc - W / 2 : start;
                auto& y = acc[static_cast<std::size_t>(c)];
                const auto& xs = x[static_cast<std::size_t>(c)];
                for (int j = 0; j < W; ++j) {
                    const int64_t n = o + j;
                    if (n < 0 || n >= N) continue;
                    y[static_cast<std::size_t>(n)] += win[static_cast<std::size_t>(j)] * cubicAt(xs, st0 + j * rr);
                }
            }
            for (int j = 0; j < W; ++j) {
                const int64_t n = o + j;
                if (n >= 0 && n < N) wsum[static_cast<std::size_t>(n)] += win[static_cast<std::size_t>(j)];
            }
        }
        for (int c = 0; c < dub.chans; ++c)
            for (int64_t n = 0; n < N; ++n) {
                const double w = wsum[static_cast<std::size_t>(n)];
                r->a[static_cast<std::size_t>(c)][static_cast<std::size_t>(n)] = w > 1e-6 ? static_cast<float>(acc[static_cast<std::size_t>(c)][static_cast<std::size_t>(n)] / w) : 0.0f;
            }
        // ------------------------------------------------------------ formants back where the singer had them
        if (p.pitchUsed) {
            const int Lf = hem::voice::FormantShifter::latency();
            for (int c = 0; c < dub.chans; ++c) {
                if (ms && c == 1) continue;
                if (cancel && cancel->load(std::memory_order_relaxed)) return nullptr;
                hem::voice::FormantShifter fsh;
                fsh.prepare();
                auto& y = r->a[static_cast<std::size_t>(c)];
                std::vector<float> out(static_cast<std::size_t>(N), 0.0f);
                // where nothing is shifted (gaps, BYPASS REGION, unvoiced) the take stays exactly as it was: the
                // formant stage is faded in only around the samples that are moved (one STFT frame either side)
                std::vector<double> need(static_cast<std::size_t>(N), 0.0);
                for (int64_t n = 0; n < N; n += 32) {
                    const double m = static_cast<double>(n);
                    if (std::fabs(frameVal(p.st, m)) > 1e-4 || std::fabs(frameVal(p.fmt, m)) > 1e-4)
                        for (int64_t q = std::max<int64_t>(0, n - Lf); q < std::min<int64_t>(N, n + 32 + Lf); ++q) need[static_cast<std::size_t>(q)] = 1.0;
                }
                double last = 1e9;
                for (int64_t n = 0; n < N + Lf; ++n) {
                    if ((n & 31) == 0) {
                        const double m = std::clamp(static_cast<double>(n), 0.0, static_cast<double>(N - 1));
                        const double sh = -frameVal(p.st, m) + frameVal(p.fmt, m);
                        if (sh != last) { fsh.setShift(sh); last = sh; }
                    }
                    const double v = fsh.tick(n < N ? y[static_cast<std::size_t>(n)] : 0.0);
                    if (n >= Lf) {
                        const auto k = static_cast<std::size_t>(n - Lf);
                        out[k] = need[k] > 0.0 ? static_cast<float>(v) : y[k];
                    }
                }
                y.swap(out);
            }
        }
    }
    if (progress) progress->store(0.95f, std::memory_order_relaxed);
    // ---------------------------------------------------------------- noise filter
    for (int64_t n = 0; n < N; ++n) {
        const double g = frameVal(p.gate, static_cast<double>(n));
        if (g >= 1.0) continue;
        for (int c = 0; c < dub.chans; ++c) r->a[static_cast<std::size_t>(c)][static_cast<std::size_t>(n)] *= static_cast<float>(g);
    }
    if (ms)
        for (int64_t n = 0; n < N; ++n) {
            const float m = r->a[0][static_cast<std::size_t>(n)], sd = r->a[1][static_cast<std::size_t>(n)];
            r->a[0][static_cast<std::size_t>(n)] = m + sd;
            r->a[1][static_cast<std::size_t>(n)] = m - sd;
        }
    overview(r->a[0], r->chans == 2 ? &r->a[1] : nullptr, r->ovMin, r->ovMax);
    if (progress) progress->store(1.0f, std::memory_order_relaxed);
    return r;
}

} // namespace hem::stacklock
