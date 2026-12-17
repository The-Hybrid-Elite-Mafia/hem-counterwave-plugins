// HEM ChoirForge - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChoirForgeEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::choirforge {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kMaxDelayS = 1.05;
constexpr int kModBlock = 32;
int idx(double v) { return static_cast<int>(std::lround(v)); }
double spreadValue(int v) { return (v % 2 ? 1.0 : -1.0) * (0.3 + 0.7 * (v / 2) / 3.0); }
} // namespace

int ChoirForgeEngine::snapToScale(int note, int key, unsigned mask) {
    if ((mask & 0xFFF) == 0) return note;
    for (int d = 0; d < 12; ++d)
        for (int s : {d, -d}) {
            const int pc = (((note + s - key) % 12) + 12) % 12;
            if (mask & (1u << pc)) return note + s;
        }
    return note;
}

int ChoirForgeEngine::scaleStep(int note, int steps, int key, unsigned mask) {
    int n = snapToScale(note, key, mask);
    const int dir = steps > 0 ? 1 : -1;
    for (int k = 0; k < std::abs(steps); ++k) {
        do n += dir;
        while (!(mask & (1u << ((((n - key) % 12) + 12) % 12))));
    }
    return n;
}

double ChoirForgeEngine::noteMs(double ms, double bpm) {
    if (ms <= 0.0) return 0.0;
    static constexpr double kBeats[] = {1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 3.0 / 16, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0, 3.0 / 2, 2.0};
    const double beat = 60000.0 / std::clamp(bpm, 20.0, 400.0);
    double best = ms, bd = 1e9;
    for (double b : kBeats) {
        const double t = b * beat;
        if (t > 1000.0) continue;
        const double d = std::fabs(std::log(t / ms));
        if (d < bd) { bd = d; best = t; }
    }
    return best;
}

unsigned ChoirForgeEngine::mask() const {
    const int key = idx(P(kKey));
    double rel[12];
    for (int k = 0; k < 12; ++k) rel[k] = P(kScaleNote0 + (k + key) % 12);
    return scaleMask(idx(P(kScale)), rel);
}

double ChoirForgeEngine::voiceNote(int v, int held) const {
    const int fx = idx(V(v, kFixed));
    if (fx > 0) return fx + kFixedOff;
    const int mode = idx(P(kMapMode));
    if (mode == kMidiNotes) {
        int k = 0;
        for (int n = 0; n < 128; ++n)
            if (keys_[static_cast<std::size_t>(n)]) {
                if (k == v) return n;
                ++k;
            }
        return -1.0;
    }
    const int key = idx(P(kKey));
    const unsigned m = mask();
    const int pitch = idx(V(v, kPitch));
    if (mode == kScaleSteps) return scaleStep(held, pitch, key, m);
    const int t = held + pitch;
    return P(kLock) > 0.5 ? snapToScale(t, key, m) : t;
}

void ChoirForgeEngine::prepare(double fs, int, int) {
    fs_ = fs;
    yin_.prepare(fs);
    for (auto& s : srcShift_) s.prepare(kGrain);
    const int L = latencySamples();
    for (auto& d : srcAlign_) d.prepare(hem::voice::FormantShifter::latency() + 2);
    for (auto& d : byDelay_) d.prepare(L + 2);
    for (auto& v : v_) {
        v.shift.prepare(kGrain);
        v.formant.prepare();
        v.delay.prepare(static_cast<int>(kMaxDelayS * fs) + 4);
    }
    srcGain_.setTime(20.0, fs);
    outGain_.setTime(20.0, fs);
    srcGain_.snap(P(kSourceIn) <= -59.95 ? 0.0 : dbToLin(P(kSourceIn)));
    outGain_.snap(P(kOutput) <= -59.95 ? 0.0 : dbToLin(P(kOutput)));
    dirty_ = true;
    reset();
}

void ChoirForgeEngine::reset() {
    yin_.reset();
    for (auto& s : srcShift_) s.reset();
    for (auto& d : srcAlign_) d.reset();
    for (auto& d : byDelay_) d.reset();
    for (auto& v : v_) {
        v.shift.reset();
        v.formant.reset();
        v.delay.reset();
        v.filter.reset();
        v.interval = v.gain = v.target = 0.0;
        v.awake = false;
        v.peak = 0.0;
        v.note = -1.0;
        v.lastFilterHz = -1.0;
    }
    held_ = cand_ = -1;
    candCount_ = 0;
    voiced_ = false;
    midiIn_ = 60.0;
    corr_ = 0.0;
    lfoPh_ = {};
    lfoSh_ = {};
    env_ = {};
    loud_ = 0.0;
    modCount_ = 0;
    inPk_ = 0.0;
    outPk_ = {};
    hist_.fill(-90.0f);
    histPos_ = histCount_ = 0;
    histPk_ = 0.0;
}

void ChoirForgeEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    const double old = p_[static_cast<std::size_t>(i)];
    p_[static_cast<std::size_t>(i)] = v;
    if (i == kSourceIn) srcGain_.target = v <= -59.95 ? 0.0 : dbToLin(v);
    else if (i == kOutput) outGain_.target = v <= -59.95 ? 0.0 : dbToLin(v);
    else if (i == kSnapshot) {
        if (idx(v) != idx(old)) pendingRecall_ = true;
    } else if (i < kG && (i % kPerVoice == kPitch || i % kPerVoice == kFixed)) pitchTouched_ = true;
    dirty_ = true;
}

void ChoirForgeEngine::midiEvent(int, int note, float velocity, bool on) {
    if (note < 0 || note > 127) return;
    keys_[static_cast<std::size_t>(note)] = on && velocity > 0.0f;
}

void ChoirForgeEngine::action(int id) {
    if (id >= 1000 && id < 1128) midiEvent(0, id - 1000, 0.8f, true);
    else if (id >= 2000 && id < 2128) midiEvent(0, id - 2000, 0.0f, false);
}

bool ChoirForgeEngine::outputParam(int& index, double& plain) {
    if (outR_ >= outN_) return false;
    index = outQ_[static_cast<std::size_t>(outR_)].first;
    plain = outQ_[static_cast<std::size_t>(outR_)].second;
    ++outR_;
    return true;
}

void ChoirForgeEngine::configure() { dirty_ = false; }

// block-rate: modulation sources, each voice's target interval, formant, delay, filter, pan and gain targets
void ChoirForgeEngine::modulate() {
    const double dt = kModBlock / fs_;
    std::array<double, kModSources> src{};
    for (int l = 0; l < 4; ++l) {
        double& ph = lfoPh_[static_cast<std::size_t>(l)];
        ph += P(kLfoRate0 + l) * dt;
        if (ph >= 1.0) {
            ph -= std::floor(ph);
            rng_ = rng_ * 1664525u + 1013904223u;
            lfoSh_[static_cast<std::size_t>(l)] = static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0;
        }
        double y = 0.0;
        switch (idx(P(kLfoShape0 + l))) {
        case kTriangle: y = 1.0 - 4.0 * std::fabs(ph - 0.5); break;
        case kSquare: y = ph < 0.5 ? 1.0 : -1.0; break;
        case kSampleHold: y = lfoSh_[static_cast<std::size_t>(l)]; break;
        default: y = std::sin(2.0 * kPi * ph);
        }
        src[static_cast<std::size_t>(l)] = y;
    }
    for (int e = 0; e < 2; ++e) src[static_cast<std::size_t>(kEnv1 + e)] = std::clamp((linToDb(env_[static_cast<std::size_t>(e)]) + 60.0) / 60.0, 0.0, 1.0);
    src[kLoud] = std::clamp((linToDb(std::sqrt(loud_)) + 60.0) / 60.0, 0.0, 1.0);
    src[kTrack] = std::clamp((midiIn_ - 60.0) / 24.0, -1.0, 1.0);
    for (auto& v : v_) v.modPitch = v.modFormant = v.modPan = v.modLevel = v.modDelay = v.modFilter = 0.0;
    for (int s = 0; s < kModSources; ++s) {
        const int t = idx(P(kModTarget0 + s));
        const double d = P(kModDepth0 + s) / 100.0;
        if (t == kTOff || d == 0.0) continue;
        for (int vo = 0; vo < kVoices; ++vo) {
            const double a = d * (s == kSpreadSrc ? spreadValue(vo) : src[static_cast<std::size_t>(s)]);
            Voice& v = v_[static_cast<std::size_t>(vo)];
            switch (t) {
            case kTAllPitch: v.modPitch += a; break;
            case kTAllFormant: v.modFormant += a; break;
            case kTAllPan: v.modPan += a; break;
            case kTAllLevel: v.modLevel += a; break;
            case kTAllDelay: v.modDelay += a; break;
            case kTAllFilter: v.modFilter += a; break;
            default:
                if (t >= kTVoicePitch0 && t < kTVoicePitch0 + 8 && t - kTVoicePitch0 == vo) v.modPitch += a;
                else if (t >= kTVoicePan0 && t < kTVoicePan0 + 8 && t - kTVoicePan0 == vo) v.modPan += a;
                else if (t >= kTVoiceLevel0 && t < kTVoiceLevel0 + 8 && t - kTVoiceLevel0 == vo) v.modLevel += a;
            }
        }
    }
    const int held = held_ >= 0 ? held_ : static_cast<int>(std::lround(midiIn_));
    const double bpm = hostBpm_ > 0.0 ? hostBpm_ : 120.0;
    for (int vo = 0; vo < kVoices; ++vo) {
        Voice& v = v_[static_cast<std::size_t>(vo)];
        const double note = voiceNote(vo, held);
        v.note = note;
        const bool absolute = idx(V(vo, kFixed)) > 0 || idx(P(kMapMode)) == kMidiNotes;
        const double base = note < 0.0 ? 0.0 : (absolute ? note - midiIn_ : note - held);
        v.delayS = (V(vo, kDelaySync) > 0.5 ? noteMs(V(vo, kDelay), bpm) : V(vo, kDelay)) * std::max(0.0, 1.0 + 0.5 * v.modDelay) * 0.001 * fs_;
        v.delayS = std::clamp(v.delayS, 0.0, kMaxDelayS * fs_ - 4.0);
        // the interval the glide runs toward (per sample)
        v.target = base + V(vo, kFine) / 100.0 + idx(P(kGlobalPitch)) + 12.0 * v.modPitch;
        const double fShift = V(vo, kFormant) + P(kGlobalFormant) + 12.0 * v.modFormant - P(kFormantComp) / 100.0 * v.interval;
        v.formant.setShift(std::clamp(fShift, -24.0, 24.0));
        const double pan = std::clamp(V(vo, kPan) / 100.0 + P(kSpread) / 100.0 * spreadValue(vo) + v.modPan, -1.0, 1.0);
        v.gl = pan > 0.0 ? 1.0 - pan : 1.0;
        v.gr = pan < 0.0 ? 1.0 + pan : 1.0;
        // filter
        const int ft = idx(V(vo, kFilterType));
        const double hz = std::clamp(V(vo, kFilter) * std::pow(2.0, 3.0 * v.modFilter), 20.0, 0.45 * fs_);
        const bool open = ft == kLp && hz >= 19900.0 && v.modFilter == 0.0;
        if (open) {
            if (v.lastFilterHz >= 0.0) { v.filter.c = Coefs{}; v.lastFilterHz = -1.0; }
        } else if (v.lastFilterHz < 0.0 || std::fabs(hz / v.lastFilterHz - 1.0) > 0.005 || dirty_) {
            const Proto pr = ft == kHp ? proto::highPass(0.7071) : ft == kBp ? proto::bandPass(1.4) : proto::lowPass(0.7071);
            v.filter.c = bilinear(pr, 2.0 * kPi * hz / fs_);
            v.lastFilterHz = hz;
        }
    }
    dirty_ = false;
}

void ChoirForgeEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    started_ = true;
    if (pendingRecall_) {
        const int s = std::clamp(idx(P(kSnapshot)), 0, kSnaps - 1);
        if (!pitchTouched_ && P(kSnapUsed + s) > 0.5) {
            outN_ = outR_ = 0;
            for (int vo = 0; vo < kVoices; ++vo) {
                const double pv = P(snapIdx(s, vo, 0)), fv = std::round(P(snapIdx(s, vo, 1)));
                p_[static_cast<std::size_t>(vp(vo, kPitch))] = pv;
                p_[static_cast<std::size_t>(vp(vo, kFixed))] = fv;
                outQ_[static_cast<std::size_t>(outN_++)] = {vp(vo, kPitch), pv};
                outQ_[static_cast<std::size_t>(outN_++)] = {vp(vo, kFixed), fv};
            }
        }
        pendingRecall_ = false;
    }
    pitchTouched_ = false;
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const int L = latencySamples(), FL = hem::voice::FormantShifter::latency();
    const int corrMode = idx(P(kCorrection));
    const double corrAmt = corrMode == kSoft ? 0.6 : corrMode == kCorrOff ? 0.0 : 1.0;
    const double corrK = coefFor(corrMode == kSoft ? 80.0 : corrMode == kStrong ? 8.0 : 15.0, fs_);
    const double glideMs = P(kGlideSync) > 0.5 ? noteMs(P(kGlide), hostBpm_ > 0.0 ? hostBpm_ : 120.0) : P(kGlide);
    const double glideK = glideMs <= 0.0 ? 1.0 : coefFor(glideMs, fs_);
    const double gainK = coefFor(10.0, fs_);
    const double tolSamples = P(kTimeTol) * 0.001 * fs_, tolCents = 50.0 + P(kCentsTol);
    std::array<double, 2> envA{}, envR{};
    for (int e = 0; e < 2; ++e) {
        envA[static_cast<std::size_t>(e)] = coefFor(P(kEnvAttack0 + e), fs_);
        envR[static_cast<std::size_t>(e)] = coefFor(P(kEnvRelease0 + e), fs_);
    }
    const double loudK = coefFor(50.0, fs_);
    bool anySolo = false;
    for (int vo = 0; vo < kVoices; ++vo) anySolo = anySolo || V(vo, kSolo) > 0.5;
    const int histHop = std::max(1, static_cast<int>(fs_ * 0.025));
    for (int i = 0; i < frames; ++i) {
        if (modCount_-- <= 0) {
            modCount_ = kModBlock - 1;
            modulate();
        }
        const double xl = in[0][i], xr = in[nch > 1 ? 1 : 0][i];
        const double m = 0.5 * (xl + xr), am = std::fabs(m);
        inPk_ = std::max(inPk_, std::max(std::fabs(xl), std::fabs(xr)));
        histPk_ = std::max(histPk_, am);
        if (++histCount_ >= histHop) {
            hist_[static_cast<std::size_t>(histPos_)] = static_cast<float>(linToDb(histPk_));
            histPos_ = (histPos_ + 1) % kHistPoints;
            histCount_ = 0;
            histPk_ = 0.0;
        }
        for (int e = 0; e < 2; ++e) {
            double& en = env_[static_cast<std::size_t>(e)];
            en += (am - en) * (am > en ? envA[static_cast<std::size_t>(e)] : envR[static_cast<std::size_t>(e)]);
        }
        loud_ += (m * m - loud_) * loudK;
        // ---------------- pitch tracking + the held note
        ++candCount_;
        if (yin_.push(m)) {
            voiced_ = yin_.voiced();
            if (voiced_ && yin_.hz() > 0.0) {
                midiIn_ = 69.0 + 12.0 * std::log2(yin_.hz() / 440.0);
                const int c = static_cast<int>(std::lround(midiIn_));
                if (held_ < 0) held_ = c;
                else if (std::fabs(midiIn_ - held_) * 100.0 > tolCents) {
                    if (c != cand_) { cand_ = c; candCount_ = 0; }
                    if (candCount_ >= tolSamples) held_ = c;
                } else cand_ = -1;
            }
        }
        // ---------------- the lead (+ CORRECTION)
        double corrTarget = 0.0;
        if (corrMode != kCorrOff && voiced_) {
            if (corrMode == kToNotes) {
                int best = -1;
                for (int n = 0; n < 128; ++n)
                    if (keys_[static_cast<std::size_t>(n)] && (best < 0 || std::fabs(n - midiIn_) < std::fabs(best - midiIn_))) best = n;
                if (best >= 0) corrTarget = best - midiIn_;
                while (corrTarget > 6.0) corrTarget -= 12.0; // the nearest octave of the key
                while (corrTarget < -6.0) corrTarget += 12.0;
            } else corrTarget = (snapToScale(static_cast<int>(std::lround(midiIn_)), idx(P(kKey)), mask()) - midiIn_) * corrAmt;
        }
        corr_ += (corrTarget - corr_) * corrK;
        const double srcRatio = corrMode == kCorrOff && std::fabs(corr_) < 1e-9 ? 1.0 : std::pow(2.0, corr_ / 12.0);
        double sl = srcShift_[0].tick(xl, srcRatio), sr = srcShift_[1].tick(xr, srcRatio);
        srcAlign_[0].push(static_cast<float>(sl));
        srcAlign_[1].push(static_cast<float>(sr));
        sl = srcAlign_[0].tap(FL);
        sr = srcAlign_[1].tap(FL);
        const double sg = srcGain_.next();
        double yl = sl * sg, yr = sr * sg;
        // ---------------- voices
        for (int vo = 0; vo < kVoices; ++vo) {
            Voice& v = v_[static_cast<std::size_t>(vo)];
            const double h = V(vo, kHarmony);
            const bool gate = V(vo, kOn) > 0.5 && (!anySolo || V(vo, kSolo) > 0.5) && h > -59.95 && v.note >= 0.0;
            const double tg = gate ? dbToLin(std::clamp(V(vo, kLevel) + 12.0 * v.modLevel, -60.0, 12.0) + h) : 0.0;
            if (tg > 0.0 && !v.awake) {
                v.shift.reset();
                v.formant.reset();
                v.delay.reset();
                v.filter.reset();
                v.interval = v.target;
                v.awake = true;
            }
            if (!v.awake) continue;
            v.gain += (tg - v.gain) * gainK;
            if (tg == 0.0 && v.gain < 1e-6) {
                v.awake = false;
                v.gain = 0.0;
                continue;
            }
            v.interval += (v.target - v.interval) * glideK;
            double y = v.formant.tick(v.shift.tick(m, std::pow(2.0, std::clamp(v.interval, -36.0, 36.0) / 12.0)));
            if (v.delayS >= 1.0) {
                const double z = v.delay.tapf(v.delayS - 1.0);
                v.delay.push(static_cast<float>(std::clamp(y + V(vo, kFeedback) / 100.0 * z, -4.0, 4.0)));
                y = z;
            }
            y = v.filter.tick(y) * v.gain;
            v.peak = std::max(v.peak, std::fabs(y));
            yl += y * v.gl;
            yr += y * v.gr;
        }
        const double og = outGain_.next();
        yl *= og;
        yr *= og;
        byDelay_[0].push(static_cast<float>(xl));
        byDelay_[1].push(static_cast<float>(xr));
        if (bypass) {
            yl = byDelay_[0].tap(L);
            yr = byDelay_[1].tap(L);
        }
        out[0][i] = static_cast<float>(yl);
        if (nch > 1) out[1][i] = static_cast<float>(yr);
        outPk_[0] = std::max(outPk_[0], std::fabs(yl));
        outPk_[1] = std::max(outPk_[1], std::fabs(yr));
    }
}

void ChoirForgeEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTIn, static_cast<float>(linToDb(inPk_)));
    t.set(kTOutL, static_cast<float>(linToDb(outPk_[0])));
    t.set(kTOutR, static_cast<float>(linToDb(outPk_[1])));
    t.set(kTHz, voiced_ ? static_cast<float>(440.0 * std::pow(2.0, (midiIn_ - 69.0) / 12.0)) : 0.0f);
    t.set(kTHeld, static_cast<float>(held_));
    for (int vo = 0; vo < kVoices; ++vo) {
        Voice& v = v_[static_cast<std::size_t>(vo)];
        t.set(kTVoiceDb0 + vo, static_cast<float>(v.awake ? linToDb(v.peak) : -120.0));
        t.set(kTVoiceNote0 + vo, static_cast<float>(v.awake ? (v.note < 0 ? -1.0 : (held_ >= 0 ? held_ : 60) + v.target) : -1.0));
        v.peak *= 0.7;
    }
    for (int n = 0; n < 128; ++n) t.set(kTKeys + n, keys_[static_cast<std::size_t>(n)] ? 1.0f : 0.0f);
    for (int k = 0; k < kHistPoints; ++k) t.set(kTHist + k, hist_[static_cast<std::size_t>((histPos_ + k) % kHistPoints)]);
    inPk_ *= 0.7;
    outPk_[0] *= 0.7;
    outPk_[1] *= 0.7;
}

} // namespace hem::choirforge
