// HEM Elite Rack - shared compressor core: level detector, gain computer and ballistics for the batch-2 compressors
// (Compressor, VCA Compressor, Optical Compressor, Tube Compressor). Written from scratch for the rack.
//
// Gain computer: the usual static curve in the log domain with a quadratic soft knee (Giannoulis, Massberg & Reiss,
// "Digital Dynamic Range Compressor Design - A Tutorial and Analysis", JAES 2012). Ballistics act on the gain
// reduction in dB with smooth branching (attack coefficient while the reduction grows, release while it shrinks).
// Models:
//   Vca    feed-forward, peak detector with a 10 ms hold (a steady tone reads as a flat level, no ripple)
//   Fet    feed-forward, instant peak detector (no hold): fastest grab, a little ripple on lows = the FET bite
//   Opto   feedback (the light cell sees the output), attack slows down for small reductions (the cell needs light to
//          react), two-stage release: a fast part, plus a slow "memory" tail that only builds up under long
//          compression (the cell stays dim after a loud passage)
//   VariMu feed-forward RMS, the ratio itself grows with level: gentle just over the threshold, the full ratio once
//          the signal is 12 dB over (the remote-cutoff tube's curve)
// Feedback mode (any model): the detector sees the compressed output (lvl_in - gr) and asks for (ratio - 1) x its
// overshoot, capped at the static curve: it settles on exactly the same static curve as feed-forward.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "Util.h"

#include <algorithm>
#include <cmath>

namespace hem::dsp {

enum class CompModel { Vca, Fet, Opto, VariMu };

struct CompCore {
    // ---- settings (call configure() after changing any of them)
    CompModel model = CompModel::Vca;
    bool feedback = false;
    double thrDb = 0.0;      // threshold, dBFS
    double ratio = 4.0;      // >= 1; 1000 or more = infinity
    double kneeDb = 0.0;     // knee width, dB
    double attackMs = 10.0;
    double releaseMs = 100.0;
    double fs = 48000.0;

    // ---- state
    double gr = 0.0;         // current gain reduction, dB (>= 0)
    double grFast = 0.0, grSlow = 0.0, lastIn = -240.0;
    double pk = 0.0, ms = 0.0;
    int pkHold = 0;

    void configure() {
        aC_ = coefFor(attackMs, fs);
        rC_ = coefFor(releaseMs, fs);
        rSlow_ = coefFor(releaseMs * 4.0 + 300.0, fs);   // opto memory tail
        aSlow_ = coefFor(400.0, fs);                     // ... builds up over ~0.4 s of compression
        msC_ = coefFor(model == CompModel::VariMu ? 25.0 : 10.0, fs);
        pkHoldLen_ = model == CompModel::Fet ? 0 : static_cast<int>(0.010 * fs);
        pkFall_ = std::exp(-1.0 / (0.003 * fs));
    }
    void reset() {
        gr = grFast = grSlow = 0.0;
        pk = ms = 0.0;
        pkHold = 0;
        lastIn = -240.0;
    }

    // static curve: dB of reduction for a level `over` dB above the threshold
    double curve(double over) const {
        double slope = ratio >= 1000.0 ? 1.0 : 1.0 - 1.0 / std::max(1.0, ratio);
        if (model == CompModel::VariMu) slope *= std::clamp(0.25 + 0.75 * std::max(0.0, over) / 12.0, 0.25, 1.0);
        const double k = std::max(0.0, kneeDb);
        if (k <= 0.0) return over > 0.0 ? slope * over : 0.0;
        if (over <= -k / 2) return 0.0;
        if (over >= k / 2) return slope * over;
        return slope * (over + k / 2) * (over + k / 2) / (2.0 * k);
    }

    // one sample: `det` = linear detector input (stereo-linked |x| or the side-chain key). Returns the gain reduction
    // in dB to apply now.
    inline double tick(double det) {
        const double a = std::fabs(det);
        double lvl;
        if (model == CompModel::VariMu) {
            ms += (a * a - ms) * msC_;
            lvl = 10.0 * std::log10(std::max(2.0 * ms, 1e-18)); // RMS of a sine reads as its peak
        } else {
            if (a >= pk) { pk = a; pkHold = pkHoldLen_; }
            else if (pkHold > 0) --pkHold;
            else pk = std::max(a, pk * pkFall_);
            lvl = 20.0 * std::log10(std::max(pk, 1e-9));
        }
        lastIn = lvl;
        double target;
        if (feedback || model == CompModel::Opto) {
            // the cell / detector sees the output: it asks for (ratio - 1) x the output's overshoot. That is above the
            // current reduction exactly while the reduction is below the static curve, so capping it at the curve
            // keeps the loop stable at any ratio and settles on the same static curve as feed-forward; on the way
            // down the output-side reading lets go sooner (the feedback "breathe")
            const double s = curve(lvl - thrDb);
            const double r = ratio >= 1000.0 ? 50.0 : std::max(1.0, ratio);
            const double fb = (r - 1.0) * std::max(0.0, lvl - gr - thrDb);
            // inside the knee the output barely overshoots, so the knee's own gentle curve applies directly
            target = (lvl - thrDb) < std::max(0.0, kneeDb) / 2 ? s : std::min(s, fb);
        } else {
            target = curve(lvl - thrDb);
        }
        if (model == CompModel::Opto) {
            // light cell: needs light to react (slower attack for small reductions); two-stage release
            const double att = aC_ * (0.35 + 0.65 * std::min(1.0, grFast / 6.0));
            grFast += (target - grFast) * (target > grFast ? att : rC_);
            grSlow += (grFast * 0.6 - grSlow) * (grFast * 0.6 > grSlow ? aSlow_ : rSlow_);
            gr = std::max(grFast, grSlow);
        } else {
            gr += (target - gr) * (target > gr ? aC_ : rC_);
            grFast = grSlow = gr;
        }
        return gr;
    }

private:
    double aC_ = 1, rC_ = 1, rSlow_ = 1, aSlow_ = 1, msC_ = 1, pkFall_ = 0.99;
    int pkHoldLen_ = 480;
};

// Warm saturation with a unity small-signal gain: biased tanh (2nd + 3rd harmonics), anti-aliased (ADAA), DC removed
// by the caller. drive 0 = clean (returns x).
struct Warmth {
    AdaaTanh a;
    double drive = 0.0, bias = 0.1;
    double dcX = 0.0, dcY = 0.0, dcR = 0.9997;
    void prepare(double fs) { dcR = std::exp(-2.0 * 3.14159265358979 * 3.0 / fs); }
    void reset() { a.reset(); dcX = dcY = 0.0; }
    inline double tick(double x) {
        if (drive <= 1e-6) return x;
        const double tb = std::tanh(bias);
        const double norm = 1.0 / (drive * (1.0 - tb * tb));
        const double y = (a.tick(drive * x + bias) - tb) * norm;
        const double o = y - dcX + dcR * dcY;
        dcX = y;
        dcY = o;
        return o;
    }
};

} // namespace hem::dsp
