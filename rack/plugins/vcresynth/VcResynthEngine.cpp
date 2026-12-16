// HEM VoiceCircuit Vocal Resynthesis Engine - engine.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "VcResynthEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hem::vcrs {
using namespace hem::dsp;

namespace {
constexpr double kPi = std::numbers::pi;
constexpr double kLimCeil = 0.9660508789898133; // -0.3 dBFS
constexpr double kBandLo = 100.0, kBandHi = 8000.0;
inline double mtof(double m) { return 440.0 * std::pow(2.0, (m - 69.0) / 12.0); }
inline double blep(double t, double dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
    return 0.0;
}
hem::eqs::BandCoefs shelf(int shape, double f, double g, double fs) {
    if (std::fabs(g) < 1e-9) return hem::eqs::BandCoefs{};
    hem::eqs::BandSpec s;
    s.shape = shape;
    s.f = f;
    s.g = g;
    s.q = 0.7071;
    s.order = 2;
    return hem::eqs::design(s, fs);
}
} // namespace

unsigned VcResynthEngine::allowedMask() const {
    unsigned rel = 0;
    const int sc = static_cast<int>(std::lround(P(kScale)));
    if (sc == kCustom) {
        unsigned m = 0;
        for (int k = 0; k < 12; ++k)
            if (P(kMap0 + k) > 0.5) m |= 1u << k;
        return m ? m : 0xFFFu; // all off would leave nothing to play: treat as chromatic
    }
    rel = scaleMask(sc);
    const int root = static_cast<int>(std::lround(P(kRoot)));
    unsigned m = 0;
    for (int k = 0; k < 12; ++k)
        if (rel >> k & 1u) m |= 1u << ((k + root) % 12);
    return m;
}

int VcResynthEngine::snapNote(double m, unsigned mask) const {
    int best = static_cast<int>(std::lround(m));
    double bd = 1e9;
    for (int n = static_cast<int>(std::floor(m)) - 7; n <= static_cast<int>(std::ceil(m)) + 7; ++n)
        if (mask >> (((n % 12) + 12) % 12) & 1u)
            if (std::fabs(n - m) < bd) { bd = std::fabs(n - m); best = n; }
    return best;
}

int VcResynthEngine::scaleStep(int note, int steps, unsigned mask) const {
    int n = note, s = 0;
    while (s < steps && n < note + 24) {
        ++n;
        if (mask >> (((n % 12) + 12) % 12) & 1u) ++s;
    }
    return n;
}

void VcResynthEngine::prepare(double fs, int, int) {
    fs_ = fs;
    yin_.prepare(fs);
    envAtt_ = coefFor(5.0, fs);
    envRel_ = coefFor(120.0, fs);
    glide_ = coefFor(10.0, fs);
    evAtt_ = coefFor(2.0, fs);
    ecC_ = coefFor(30.0, fs);
    ecAtt_ = coefFor(1.0, fs);
    limRel_ = coefFor(80.0, fs);
    gAtt_ = coefFor(1.0, fs);
    gRel_ = coefFor(100.0, fs);
    gFall_ = std::exp(-1.0 / (0.005 * fs));
    breathHp_.c = bilinear(proto::highPass(0.7071), 2.0 * kPi * 4500.0 / fs);
    chorus_.prepare(fs);
    delay_.prepare(fs, 2.1);
    reverb_.prepare(fs);
    for (auto& m : outM_) m.prepare(fs);
    for (auto& m : inM_) m.prepare(fs);
    dirty_ = true;
    configure();
    reset();
}

void VcResynthEngine::reset() {
    for (auto& v : v_) { v = Voice{}; }
    held_ = {};
    inN_ = 0;
    outN_ = outRead_ = 0;
    yin_.reset();
    heard_ = false;
    ctrl_ = 0;
    arpPhase_ = 0.0;
    arpStep_ = 0;
    arpDirSign_ = 1;
    arpNote_ = -1;
    for (auto& e : filt_)
        for (auto& f : e) f = Svf{};
    for (auto& b : anaBp_)
        for (auto& q : b) q.reset();
    for (auto& b : synBp_)
        for (auto& c : b)
            for (auto& q : c) q.reset();
    ev_ = {};
    ec_ = {};
    ecTot_ = 0.0;
    breathHp_.reset();
    for (auto& t : tone_)
        for (auto& c : t) c.reset();
    chorus_.reset();
    delay_.reset();
    reverb_.reset();
    for (auto& d : drTone_) d.reset();
    limG_ = 1.0;
    gateEnv_ = 0.0;
    gateGain_ = P(kVoiceGate) <= kGateOff + 0.01 ? 1.0 : 0.0;
    gateOpen_ = false;
    gateHold_ = 0;
    control();
    for (auto& v : v_) v.note = v.target; // start on pitch
}

void VcResynthEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    p_[static_cast<std::size_t>(i)] = v;
    dirty_ = true;
}

void VcResynthEngine::midiEvent(int offset, int note, float velocity, bool on) {
    if (inN_ >= static_cast<int>(inQ_.size()) || note < 0 || note > 127) return;
    inQ_[static_cast<std::size_t>(inN_++)] = MidiEv{offset, note, velocity, on};
}

void VcResynthEngine::action(int id) {
    if (id >= 1000 && id < 1128) midiEvent(0, id - 1000, 0.8f, true);
    else if (id >= 2000 && id < 2128) midiEvent(0, id - 2000, 0.0f, false);
}

bool VcResynthEngine::midiOutEvent(int& offset, int& note, float& velocity, bool& on) {
    if (outRead_ >= outN_) { outN_ = outRead_ = 0; return false; }
    const MidiEv& e = outQ_[static_cast<std::size_t>(outRead_++)];
    offset = e.offset;
    note = e.note;
    velocity = e.vel;
    on = e.on;
    return true;
}

int VcResynthEngine::soundingCount() const {
    int n = 0;
    for (const auto& v : v_) n += v.on ? 1 : 0;
    return n;
}

void VcResynthEngine::configure() {
    dirty_ = false;
    nb_ = bandCount(P(kBands));
    const double focus = P(kFocus) / 100.0;
    const double spacing = std::log2(kBandHi / kBandLo) / (nb_ - 1);
    const double bw = spacing * (2.0 - 1.6 * focus); // octaves
    const double q = 1.0 / (2.0 * std::sinh(std::log(2.0) / 2.0 * bw));
    const double shift = std::pow(2.0, P(kShift) / 12.0);
    const double cl = P(kClarity) / 100.0;
    for (int k = 0; k < nb_; ++k) {
        const double f = kBandLo * std::pow(kBandHi / kBandLo, static_cast<double>(k) / (nb_ - 1));
        const Coefs a = bilinear(proto::bandPass(q), 2.0 * kPi * f / fs_);
        const double fsyn = std::min(f * shift, 0.45 * fs_);
        const Coefs s = bilinear(proto::bandPass(q), 2.0 * kPi * fsyn / fs_);
        for (auto& b : anaBp_[static_cast<std::size_t>(k)]) b.c = a;
        for (auto& c : synBp_[static_cast<std::size_t>(k)])
            for (auto& b : c) b.c = s;
        // CLARITY: up to +9 dB at the top band, 0 at the bottom; a 4th-order band of this width passes ~1/q of the
        // power, so the band gain is made up with sqrt(q)
        w_[static_cast<std::size_t>(k)] = dbToLin(9.0 * cl * k / (nb_ - 1)) * std::sqrt(q);
    }
    evRel_ = coefFor(P(kSpeed), fs_);
    dynP_ = 1.0 + P(kDynamics) / 100.0;
    for (int m = 0; m < 3; ++m) {
        const double t = P(m == 0 ? kToneVoice : m == 1 ? kToneSynth : kToneProc) / 100.0;
        const auto lo = shelf(hem::eqs::kLowShelf, 250.0, -6.0 * t, fs_), hi = shelf(hem::eqs::kHighShelf, 2500.0, 6.0 * t, fs_);
        for (auto& c : tone_[static_cast<std::size_t>(m)]) { c.set(0, lo); c.set(1, hi); }
    }
    delay_.setFilter(P(kDlFilter));
    reverb_.set(P(kRvDecay), P(kRvDamp));
    const auto dt = shelf(hem::eqs::kHighShelf, 2500.0, 6.0 * P(kDrTone) / 100.0, fs_);
    for (auto& d : drTone_) d.set(0, dt);
    gAtt_ = coefFor(1.0, fs_);
}

void VcResynthEngine::want(int id, double note, double vel) {
    if (wantN_ >= static_cast<int>(wantId_.size())) return;
    wantId_[static_cast<std::size_t>(wantN_)] = id;
    wantNote_[static_cast<std::size_t>(wantN_)] = note;
    wantVel_[static_cast<std::size_t>(wantN_)] = vel;
    ++wantN_;
}

// every kCtrl samples: notes -> wanted voices -> voice allocation, MIDI out
void VcResynthEngine::control() {
    const unsigned mask = allowedMask();
    const double harm = P(kHarmonics) / 100.0;
    const int minNote = kMinNoteLo + static_cast<int>(std::lround(P(kMinNote)));
    wantN_ = 0;
    // base notes (integer for MIDI; AUTO carries a fractional target for the bends CORRECTION lets through)
    std::array<int, 16> base{};
    int nBase = 0;
    double autoBend = 0.0;
    if (std::lround(P(kNoteSrc)) == kAutoNotes) {
        if (yin_.voiced()) {
            const double hz = yin_.hz();
            double m = 69.0 + 12.0 * std::log2(hz / 440.0);
            while (m < minNote - 0.5) m += 12.0;
            autoHz_ = hz;
            const double tol = 0.5 + P(kTolerance) / 100.0;
            if (!heard_ || std::fabs(m - snapped_) > tol || !(mask >> (((snapped_ % 12) + 12) % 12) & 1u)) snapped_ = snapNote(m, mask);
            heard_ = true;
            autoTarget_ = m + P(kCorrection) / 100.0 * (snapped_ - m);
        } else if (!heard_) {
            const int root = static_cast<int>(std::lround(P(kRoot)));
            int n = minNote + ((root - minNote) % 12 + 12) % 12;
            snapped_ = snapNote(n, mask);
            autoTarget_ = snapped_;
        }
        autoBend = autoTarget_ - snapped_;
        base[static_cast<std::size_t>(nBase++)] = snapped_;
    } else {
        const bool lock = P(kLock) > 0.5;
        for (int n = 0; n < 128 && nBase < 8; ++n) {
            if (!held_[static_cast<std::size_t>(n)]) continue;
            const int s = lock ? snapNote(n, mask) : n;
            bool dup = false;
            for (int k = 0; k < nBase; ++k) dup |= base[static_cast<std::size_t>(k)] == s;
            if (!dup) base[static_cast<std::size_t>(nBase++)] = s;
        }
    }
    const auto velOf = [&](int n) {
        if (std::lround(P(kNoteSrc)) == kAutoNotes) return 1.0;
        float v = 0.0f;
        for (int k = 0; k < 128; ++k)
            if (held_[static_cast<std::size_t>(k)]) v = std::max(v, heldVel_[static_cast<std::size_t>(k)]);
        (void)n;
        return static_cast<double>(std::max(0.2f, v));
    };
    if (P(kArpOn) > 0.5 && nBase > 0) {
        // sequence: base notes + harmony notes, over RANGE octaves, ascending
        std::array<int, 16> pool{};
        int np = 0;
        for (int k = 0; k < nBase; ++k) {
            const int b = base[static_cast<std::size_t>(k)];
            pool[static_cast<std::size_t>(np++)] = b;
            if (harm > 0.0 && np < 15) {
                pool[static_cast<std::size_t>(np++)] = scaleStep(b, 2, mask);
                pool[static_cast<std::size_t>(np++)] = scaleStep(b, 4, mask);
            }
        }
        std::sort(pool.begin(), pool.begin() + np);
        np = static_cast<int>(std::unique(pool.begin(), pool.begin() + np) - pool.begin());
        const int oct = 1 + static_cast<int>(std::lround(P(kArpRange)));
        arpLen_ = 0;
        for (int o = 0; o < oct; ++o)
            for (int k = 0; k < np && arpLen_ < 64; ++k) arpSeq_[static_cast<std::size_t>(arpLen_++)] = pool[static_cast<std::size_t>(k)] + 12 * o;
        double rate = P(kArpRate);
        if (P(kArpSync) > 0.5) rate = 1.0 / (divisionBeats(nearestDivision(1.0 / rate, bpm_)) * 60.0 / bpm_);
        arpPhase_ += rate * kCtrl / fs_;
        if (arpPhase_ >= 1.0 || arpNote_ < 0) {
            arpPhase_ -= std::floor(arpPhase_);
            const int dir = static_cast<int>(std::lround(P(kArpDir)));
            if (arpNote_ >= 0) {
                if (dir == kUp) arpStep_ = (arpStep_ + 1) % arpLen_;
                else if (dir == kDown) arpStep_ = (arpStep_ - 1 + arpLen_) % arpLen_;
                else if (dir == kUpDown) {
                    if (arpLen_ > 1) {
                        if (arpStep_ + arpDirSign_ >= arpLen_ || arpStep_ + arpDirSign_ < 0) arpDirSign_ = -arpDirSign_;
                        arpStep_ += arpDirSign_;
                    }
                } else {
                    arpStep_ = static_cast<int>((rnd() * 0.5 + 0.5) * arpLen_) % arpLen_;
                }
            } else {
                arpStep_ = dir == kDown ? arpLen_ - 1 : 0;
            }
            arpStep_ = std::clamp(arpStep_, 0, arpLen_ - 1);
            arpNote_ = (arpNote_ + 1) & 0xFFFF;
        }
        want(300 + (arpNote_ & 1), arpSeq_[static_cast<std::size_t>(arpStep_)] + autoBend, velOf(0));
    } else {
        arpNote_ = -1;
        for (int k = 0; k < nBase; ++k) {
            const int b = base[static_cast<std::size_t>(k)];
            const double v = velOf(b);
            want(1000 + b, b + autoBend, v);
            if (harm > 0.0) {
                want(2000 + b, scaleStep(b, 2, mask) + autoBend, v * harm);
                want(3000 + b, scaleStep(b, 4, mask) + autoBend, v * harm);
            }
        }
    }
    // voices: keep the ones still wanted, release the rest, start the new ones
    for (auto& v : v_) {
        bool keep = false;
        for (int k = 0; k < wantN_; ++k)
            if (v.on && wantId_[static_cast<std::size_t>(k)] == v.id) { // a released voice is never revived
                keep = true;
                v.target = wantNote_[static_cast<std::size_t>(k)];
                v.vel = wantVel_[static_cast<std::size_t>(k)];
            }
        if (!keep) v.on = false;
        else v.on = true;
    }
    for (int k = 0; k < wantN_; ++k) {
        bool have = false;
        for (const auto& v : v_) have |= v.on && v.id == wantId_[static_cast<std::size_t>(k)];
        if (have) continue;
        Voice* pick = nullptr;
        for (auto& v : v_)
            if (!v.on && (!pick || v.env < pick->env)) pick = &v;
        if (!pick) break;
        pick->on = true;
        pick->id = wantId_[static_cast<std::size_t>(k)];
        pick->note = pick->target = wantNote_[static_cast<std::size_t>(k)];
        pick->vel = wantVel_[static_cast<std::size_t>(k)];
        for (auto& e : pick->ph)
            for (auto& x : e) x = rnd() * 0.5 + 0.5;
    }
    // MIDI OUT: note-ons / offs for the notes now sounding
    std::array<bool, 128> now{};
    if (P(kMidiOut) > 0.5)
        for (const auto& v : v_)
            if (v.on) now[static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(v.target)), 0, 127))] = true;
    for (int n = 0; n < 128; ++n) {
        const std::size_t s = static_cast<std::size_t>(n);
        if (now[s] == sent_[s] || outN_ >= static_cast<int>(outQ_.size())) continue;
        outQ_[static_cast<std::size_t>(outN_++)] = MidiEv{0, n, now[s] ? 0.8f : 0.0f, now[s]};
        sent_[s] = now[s];
    }
    keys_ = {};
    for (const auto& v : v_)
        if (v.on) keys_[static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(v.target)), 0, 127))] = 1.0f;
}

// one oscillator sample of engine e, unison voice u (advances the phase)
double VcResynthEngine::osc(int e, Voice& v, int u, double dt) {
    double& ph = v.ph[static_cast<std::size_t>(e)][static_cast<std::size_t>(u)];
    ph += dt;
    if (ph >= 1.0) ph -= 1.0;
    const double x = P(eng(e, kOscX)) / 100.0;
    const double saw = 2.0 * ph - 1.0 - blep(ph, dt);
    double y;
    if (x <= 0.0) {
        y = saw;
    } else {
        const double pw = x <= 0.5 ? 0.5 : 0.5 - 0.4 * (x - 0.5) / 0.5;
        double t2 = ph + 1.0 - pw;
        if (t2 >= 1.0) t2 -= 1.0;
        const double sq = (ph < pw ? 1.0 : -1.0) + blep(ph, dt) - blep(t2, dt);
        y = x < 0.5 ? saw + (sq - saw) * (x / 0.5) : sq;
    }
    const double h = P(eng(e, kHarm)) / 100.0;
    if (h > 0.0 && dt * 4.0 < 0.45) {
        const double a = 2.0 * kPi * ph;
        y += h * (0.5 * std::sin(2.0 * a) + 0.33 * std::sin(3.0 * a) + 0.25 * std::sin(4.0 * a));
    }
    const double c = P(eng(e, kCharacter)) / 100.0;
    if (c > 0.0) {
        const double d = 1.0 + 6.0 * c;
        y = std::tanh(d * y) / std::tanh(d);
    }
    const double nz = P(eng(e, kOscY)) / 100.0;
    if (nz > 0.0) y = y * (1.0 - 0.6 * nz) + 0.6 * nz * rnd();
    return y;
}

void VcResynthEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) {
    if (dirty_) configure();
    const int nch = std::clamp(channels, 1, 2);
    const bool bypass = P(kBypass) > 0.5;
    const bool voiceFromSide = std::lround(P(kVoiceSrc)) == kSideVoice;
    const bool external = std::lround(P(kCarrierSrc)) == kExternal;
    const bool autoMode = std::lround(P(kNoteSrc)) == kAutoNotes;
    const double vGain = dbToLin(P(kVoiceGain)), cGain = dbToLin(P(kCarrierGain));
    const double cDrive = 1.0 + 9.0 * P(kCarrierDrive) / 100.0, cDriveNorm = P(kCarrierDrive) > 0.0 ? 0.25 / std::tanh(cDrive * 0.25) : 1.0;
    const bool gateOn = P(kVoiceGate) > kGateOff + 0.01;
    const double gThr = P(kVoiceGate);
    const int holdLen = static_cast<int>(0.05 * fs_);
    const bool engOn[2] = {P(engA(kEnable)) > 0.5, P(engB(kEnable)) > 0.5};
    const bool series = std::lround(P(kRouting)) == kSeries;
    const bool toMix[2] = {P(kAToMix) > 0.5, P(kBToMix) > 0.5};
    double fG[2], fK[2], eGain[2];
    int uni[2];
    for (int e = 0; e < 2; ++e) {
        fG[e] = std::tan(kPi * std::min(P(eng(e, kFilter)), 0.45 * fs_) / fs_);
        fK[e] = 2.0 - 1.9 * P(eng(e, kReso)) / 100.0;
        eGain[e] = dbToLin(P(eng(e, kEngGain)));
        uni[e] = 1 + static_cast<int>(std::lround(P(eng(e, kUnison))));
    }
    const double breath = P(kBreath) / 100.0;
    const double fmtG = dbToLin(P(kFmtGain));
    const double pan = P(kPan) / 100.0;
    const double panL = std::cos((pan + 1.0) * kPi / 4.0) * std::sqrt(2.0), panR = std::sin((pan + 1.0) * kPi / 4.0) * std::sqrt(2.0);
    const double mixV = P(kMixVoice) / 100.0, mixS = P(kMixSynth) / 100.0, mixP = P(kMixProc) / 100.0;
    const double mix = P(kMix) / 100.0, outG = dbToLin(P(kOutput));
    const bool chOn = P(kChOn) > 0.5, dlOn = P(kDlOn) > 0.5, rvOn = P(kRvOn) > 0.5, drOn = P(kDrOn) > 0.5;
    const auto wetLaw = [](double m, double& d, double& w) { d = std::min(1.0, 2.0 * (1.0 - m)); w = std::min(1.0, 2.0 * m); };
    double chD, chW, dlD, dlW, rvD, rvW;
    wetLaw(P(kChMix) / 100.0, chD, chW);
    wetLaw(P(kDlMix) / 100.0, dlD, dlW);
    wetLaw(P(kRvMix) / 100.0, rvD, rvW);
    double dlSec = P(kDlTime) / 1000.0;
    if (P(kDlSync) > 0.5) dlSec = divisionBeats(nearestDivision(dlSec, bpm_)) * 60.0 / bpm_;
    const double dlSamp = std::min(dlSec, 2.0) * fs_, dlFb = P(kDlFeedback) / 100.0;
    const double drG = 1.0 + 15.0 * P(kDrDrive) / 100.0, drNorm = 0.25 / std::tanh(drG * 0.25), drMix = P(kDrMix) / 100.0;
    const bool limOn = P(kLimiter) > 0.5;
    const double ecFloor = 1e-3;
    int qi = 0;
    for (int i = 0; i < frames; ++i) {
        // MIDI notes due at this sample
        while (qi < inN_ && inQ_[static_cast<std::size_t>(qi)].offset <= i) {
            const MidiEv& e = inQ_[static_cast<std::size_t>(qi++)];
            held_[static_cast<std::size_t>(e.note)] = e.on;
            if (e.on) heldVel_[static_cast<std::size_t>(e.note)] = e.vel;
            ctrl_ = kCtrl; // re-plan the voices now
        }
        const double inL = in[0][i], inR = nch > 1 ? in[1][i] : inL;
        double sL = 0.0, sR = 0.0;
        if (side && sideCh > 0) { sL = side[0][i]; sR = sideCh > 1 ? side[1][i] : sL; }
        inM_[0].push(static_cast<float>(inL));
        inM_[1].push(static_cast<float>(inR));
        double voice = (voiceFromSide ? 0.5 * (sL + sR) : 0.5 * (inL + inR)) * vGain;
        // ---- voice gate
        gateEnv_ = std::max(std::fabs(voice), gateEnv_ * gFall_);
        if (gateOn) {
            const double lvl = linToDb(gateEnv_);
            if (lvl > gThr) { gateOpen_ = true; gateHold_ = holdLen; }
            else if (lvl < gThr - 4.0) {
                if (gateHold_ > 0) --gateHold_;
                else gateOpen_ = false;
            }
            const double t = gateOpen_ ? 1.0 : 0.0;
            gateGain_ += (t - gateGain_) * (t > gateGain_ ? gAtt_ : gRel_);
            voice *= gateGain_;
        } else {
            gateGain_ = 1.0;
        }
        pkVoice_ = std::max(pkVoice_, std::fabs(voice));
        if (autoMode) yin_.push(voice);
        if (++ctrl_ >= kCtrl) { ctrl_ = 0; control(); }
        // ---- carrier
        double cL = 0.0, cR = 0.0;
        if (external) {
            cL = voiceFromSide ? inL : sL;
            cR = voiceFromSide ? inR : sR;
        } else {
            double eo[2][2] = {{0.0, 0.0}, {0.0, 0.0}};
            for (auto& v : v_) {
                v.env += ((v.on ? 1.0 : 0.0) - v.env) * (v.on ? envAtt_ : envRel_);
                if (!v.on && v.env < 1e-5) { v.env = 0.0; continue; }
                v.note += (v.target - v.note) * glide_;
                const double amp = v.env * v.vel;
                for (int e = 0; e < 2; ++e) {
                    if (!engOn[e]) continue;
                    const double f0 = mtof(v.note + P(eng(e, kCoarse)) + P(eng(e, kFine)) / 100.0);
                    const int U = uni[e];
                    const double sp = P(eng(e, kSpread)) / 100.0, un = 1.0 / std::sqrt(static_cast<double>(U));
                    for (int u = 0; u < U; ++u) {
                        const double pos = U > 1 ? 2.0 * u / (U - 1) - 1.0 : 0.0;
                        const double dt = std::min(0.45, f0 * std::pow(2.0, sp * 0.5 * pos / 12.0) / fs_);
                        const double y = osc(e, v, u, dt) * amp * un;
                        const double pl = 1.0 - std::max(0.0, pos * sp), pr = 1.0 + std::min(0.0, pos * sp);
                        eo[e][0] += y * pl;
                        eo[e][1] += y * pr;
                    }
                }
            }
            for (int c = 0; c < 2; ++c) {
                double a = engOn[0] ? filt_[0][static_cast<std::size_t>(c)].lp(eo[0][c], fG[0], fK[0]) * eGain[0] : 0.0;
                double b;
                if (series && engOn[0] && engOn[1]) b = filt_[1][static_cast<std::size_t>(c)].lp(a + eo[1][c], fG[1], fK[1]) * eGain[1];
                else b = engOn[1] ? filt_[1][static_cast<std::size_t>(c)].lp(eo[1][c], fG[1], fK[1]) * eGain[1] : 0.0;
                // SERIES: A's sound is already inside B's; A->MIX then adds A on its own as well
                const double s = (toMix[0] ? a : 0.0) + (toMix[1] ? b : 0.0);
                (c == 0 ? cL : cR) = 0.5 * s;
            }
        }
        if (P(kCarrierDrive) > 0.0) {
            cL = std::tanh(cDrive * cL) * cDriveNorm;
            cR = std::tanh(cDrive * cR) * cDriveNorm;
        }
        cL *= cGain;
        cR *= cGain;
        pkSynth_ = std::max(pkSynth_, std::max(std::fabs(cL), std::fabs(cR)));
        // ---- vocoder
        // carrier levels follow fast on the way up (a note starting must not meet a stale, tiny divisor) and
        // smoothly on the way down
        const double cms = 0.5 * (cL * cL + cR * cR);
        ecTot_ += (cms - ecTot_) * (cms > ecTot_ ? ecAtt_ : ecC_);
        const double tot = std::sqrt(ecTot_) + ecFloor;
        double pL = 0.0, pR = 0.0;
        for (int k = 0; k < nb_; ++k) {
            const std::size_t s = static_cast<std::size_t>(k);
            const double a = anaBp_[s][1].tick(anaBp_[s][0].tick(voice));
            const double ra = std::fabs(a);
            ev_[s] += (ra - ev_[s]) * (ra > ev_[s] ? evAtt_ : evRel_);
            const double bl = synBp_[s][0][1].tick(synBp_[s][0][0].tick(cL));
            const double br = synBp_[s][1][1].tick(synBp_[s][1][0].tick(cR));
            const double rc = std::max(std::fabs(bl), std::fabs(br));
            ec_[s] += (rc - ec_[s]) * (rc > ec_[s] ? ecAtt_ : ecC_);
            double e = ev_[s];
            if (dynP_ > 1.0) e = std::pow(e / 0.05, dynP_) * 0.05;
            // half-way whitening: divide by the geometric mean of the band's and the whole carrier's level
            const double g = std::min(10.0, e * w_[s] / std::sqrt((ec_[s] + ecFloor) * tot));
            pL += bl * g;
            pR += br * g;
        }
        // +4 dB: brings a sung line out at about the level it went in
        double procL = 1.6 * pL * fmtG * panL, procR = 1.6 * pR * fmtG * panR;
        if (breath > 0.0) {
            const double b = breathHp_.tick(voice) * breath;
            procL += b;
            procR += b;
        }
        pkProc_ = std::max(pkProc_, std::max(std::fabs(procL), std::fabs(procR)));
        // ---- mixer
        double l = 0.0, r = 0.0;
        if (mixV > 0.0) {
            l += tone_[0][0].tick(voice, 2) * mixV;
            r += tone_[0][1].tick(voice, 2) * mixV;
        }
        if (mixS > 0.0) {
            l += tone_[1][0].tick(cL, 2) * mixS;
            r += tone_[1][1].tick(cR, 2) * mixS;
        }
        if (mixP > 0.0) {
            l += tone_[2][0].tick(procL, 2) * mixP;
            r += tone_[2][1].tick(procR, 2) * mixP;
        }
        // ---- FX rack: 1 chorus, 2 delay, 3 reverb, 4 drive
        if (chOn) {
            double wl = l, wr = r;
            chorus_.tick(wl, wr, P(kChRate), P(kChDepth) / 100.0);
            l = chD * l + chW * wl;
            r = chD * r + chW * wr;
        }
        if (dlOn) {
            double wl = l, wr = r;
            delay_.tick(wl, wr, dlSamp, dlFb);
            l = dlD * l + dlW * wl;
            r = dlD * r + dlW * wr;
        }
        if (rvOn) {
            double wl = l, wr = r;
            reverb_.tick(wl, wr);
            l = rvD * l + rvW * wl;
            r = rvD * r + rvW * wr;
        }
        if (drOn) {
            const double wl = drTone_[0].tick(std::tanh(drG * l) * drNorm, 1), wr = drTone_[1].tick(std::tanh(drG * r) * drNorm, 1);
            l += drMix * (wl - l);
            r += drMix * (wr - r);
        }
        // ---- MIX against the input, OUTPUT, LIMITER
        l = inL + mix * (l - inL);
        r = inR + mix * (r - inR);
        l *= outG;
        r *= outG;
        if (limOn) {
            const double pk = std::max(std::fabs(l), std::fabs(r));
            const double t = pk > kLimCeil ? kLimCeil / pk : 1.0;
            limG_ = t < limG_ ? t : limG_ + (t - limG_) * limRel_;
            l = std::clamp(l * limG_, -kLimCeil, kLimCeil);
            r = std::clamp(r * limG_, -kLimCeil, kLimCeil);
        }
        if (bypass) { l = inL; r = inR; }
        out[0][i] = static_cast<float>(nch > 1 ? l : 0.5 * (l + r));
        if (nch > 1) out[1][i] = static_cast<float>(r);
        outM_[0].push(static_cast<float>(l));
        outM_[1].push(static_cast<float>(r));
        pkHold_ = std::max(pkHold_, std::max(std::fabs(l), std::fabs(r)));
    }
    inN_ = 0;
    limGr_ = -linToDb(limG_);
}

void VcResynthEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTRate, static_cast<float>(fs_));
    t.set(kTVoicePk, static_cast<float>(linToDb(pkVoice_)));
    t.set(kTSynthPk, static_cast<float>(linToDb(pkSynth_)));
    t.set(kTProcPk, static_cast<float>(linToDb(pkProc_)));
    pkVoice_ *= 0.7;
    pkSynth_ *= 0.7;
    pkProc_ *= 0.7;
    t.set(kTOutL, outM_[0].db());
    t.set(kTOutR, outM_[1].db());
    t.set(kTInL, inM_[0].db());
    t.set(kTInR, inM_[1].db());
    t.set(kTLimGr, static_cast<float>(limGr_));
    t.set(kTGate, static_cast<float>(gateGain_));
    t.set(kTNote, static_cast<float>(std::lround(P(kNoteSrc)) == kAutoNotes ? autoTarget_ : -1.0));
    t.set(kTHz, static_cast<float>(autoHz_));
    t.set(kTVoiced, yin_.voiced() ? 1.0f : 0.0f);
    t.set(kTArpStep, static_cast<float>(P(kArpOn) > 0.5 ? arpStep_ : -1));
    double dlSec = P(kDlTime) / 1000.0;
    const int dd = nearestDivision(dlSec, bpm_);
    if (P(kDlSync) > 0.5) dlSec = divisionBeats(dd) * 60.0 / bpm_;
    t.set(kTDlSec, static_cast<float>(dlSec));
    t.set(kTDlDiv, static_cast<float>(dd));
    t.set(kTArpDiv, static_cast<float>(nearestDivision(1.0 / P(kArpRate), bpm_)));
    t.set(kTPeakHold, static_cast<float>(linToDb(pkHold_)));
    pkHold_ *= 0.995;
    t.set(kTBandCount, static_cast<float>(nb_));
    for (int k = 0; k < kMaxBands; ++k) t.set(kTEnv0 + k, k < nb_ ? static_cast<float>(linToDb(ev_[static_cast<std::size_t>(k)] * 2.0)) : -120.0f);
    for (int n = 0; n < 128; ++n) t.set(kTKeys + n, keys_[static_cast<std::size_t>(n)]);
    const unsigned m = allowedMask();
    for (int k = 0; k < 12; ++k) t.set(kTMap + k, (m >> k & 1u) ? 1.0f : 0.0f);
}

} // namespace hem::vcrs
