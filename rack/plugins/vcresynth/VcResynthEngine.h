// HEM VoiceCircuit Vocal Resynthesis Engine - a vocoder with its own two-engine polyphonic synth. Written from scratch
// for the rack (shared tools: voiceshared/Yin.h, fxshared/VoiceFx.h, eqshared/EqDesign.h).
//
//   VOICE SOURCE  MIC = the track's input is the voice, SIDECHAIN = the side-chain bus is. GATE (-80 = off), GAIN.
//   CARRIER       INTERNAL = the synth below, EXTERNAL = the other bus (side-chain when the voice is MIC, the track
//                 input when the voice comes in on the side-chain). DRIVE (tanh, level-held), GAIN.
//   NOTE SOURCE   MIDI = notes from the MIDI input; AUTO = the voice's own pitch (YIN), raised to at least MIN NOTE,
//                 pulled onto ROOT / SCALE by CORRECTION, and only moved to a new note once the voice is TOLERANCE
//                 cents past the half-way point (stops flutter between two notes). Before any pitch is heard, AUTO
//                 plays ROOT at or above MIN NOTE.
//   ROOT / SCALE  the allowed notes (CUSTOM = the 12 MAPPING EDITOR buttons). LOCK = MIDI notes snap onto them too.
//   ARPEGGIATOR   ON: the held / detected notes (plus HARMONY notes) are played one at a time over RANGE octaves,
//                 UP / DOWN / UP-DOWN / RANDOM, at RATE (SYNC = the nearest note value at the host tempo).
//   ENGINE A / B  ENABLE, OSC X (wave: saw -> square -> narrow pulse), OSC Y (noise, for crisp consonants),
//                 CHARACTER (soft-clip grit), HARMONICS (added 2nd-4th partials), COARSE +-24 st, FINE +-100 c,
//                 UNISON 1-7 voices, SPREAD (detune up to +-50 c and stereo width), FILTER (low-pass 100 Hz-20 kHz),
//                 RESO, GAIN. Band-limited (polyBLEP) oscillators, 8 voices.
//   ROUTING       PARALLEL = A + B; SERIES = A through A's filter, plus B's oscillator, all through B's filter.
//                 A->MIX / B->MIX = which engines reach the vocoder.
//   FORMANT       the vocoder: VOICE SETTINGS = 16 / 24 / 32 bands (100 Hz - 8 kHz, 4th-order band-passes).
//                 FOCUS = narrower bands (sharper vowels), SHIFT = the synthesis bands moved +-12 semitones (throat
//                 size), SPEED = how fast the bands follow the voice (release 1-200 ms), DYNAMICS = expands the band
//                 levels (more contrast), PAN, GAIN.
//   MIXER         VOICE (the dry voice), SYNTH (the raw carrier), PROCESSED (the vocoder): level + TONE (tilt) each.
//                 LIMITER = safety limiter at -0.3 dBFS. PEAK = the output's held peak.
//   VOCAL UTILITY BREATH (the voice's own air / 's' sounds above 4.5 kHz passed through), CLARITY (tilts the bands
//                 brighter, up to +9 dB at the top), CORRECTION (AUTO: 0 = follows every bend, 100 = locked on the
//                 scale), HARMONY (adds the scale's 3rd and 5th above each note), MIX (against the untouched input),
//                 OUTPUT.
//   FX RACK       1 CHORUS (RATE, DEPTH, MIX), 2 DELAY (FILTER, TIME, SYNC, FEEDBACK, MIX), 3 REVERB (DECAY, DAMP,
//                 MIX), 4 DRIVE (DRIVE, TONE, MIX), each with its own ON, in that order; slot 5 is free.
//   MIDI OUT      sends the notes the synth plays (MIDI, AUTO or arp) to the MIDI output.
// Zero latency. BYPASS = the dry input.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "EqDesign.h"
#include "RackEngine.h"
#include "VcResynthParams.h"
#include "VoiceFx.h"
#include "Yin.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::vcrs {

enum : int {
    kTRate = 0, kTVoicePk, kTSynthPk, kTProcPk, kTOutL, kTOutR, kTLimGr, kTGate, kTNote, kTHz, kTVoiced, kTArpStep, kTDlSec,
    kTArpDiv, kTDlDiv, kTPeakHold, kTBandCount, kTInL, kTInR,
    kTEnv0 = 32,  // 32 band levels (dB)
    kTKeys = 64,  // 128 note slots: 1 = sounding
    kTMap = 200   // 12: effective allowed pitch classes (1 / 0)
};

class VcResynthEngine : public hem::rack::Engine {
public:
    static constexpr int kVoices = 8, kMaxUnison = 7, kMaxBands = 32, kCtrl = 32;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    double tailSeconds() const override { return 6.0; }
    void publish(hem::rack::Telemetry& t) override;
    void setHostTempo(double bpm) override { bpm_ = bpm; }
    void midiEvent(int offset, int note, float velocity, bool on) override;
    // faceplate keyboard: 1000 + note = press, 2000 + note = release (plays in MIDI mode, like a MIDI note)
    void action(int id) override;
    bool midiOutEvent(int& offset, int& note, float& velocity, bool& on) override;
    // tests
    int soundingCount() const;
    double voiceNote(int k) const { return v_[static_cast<std::size_t>(k)].note; }
    bool voiceOn(int k) const { return v_[static_cast<std::size_t>(k)].on; }
    double autoTarget() const { return autoTarget_; }
    int autoSnapped() const { return snapped_; }
    double limiterGr() const { return limGr_; }
    unsigned allowedMask() const; // bit n = pitch class n (C = 0) allowed

private:
    struct Voice {
        bool on = false;
        int id = -1;
        double note = 60.0, target = 60.0, vel = 1.0, env = 0.0;
        std::array<std::array<double, kMaxUnison>, 2> ph{};
    };
    struct Svf {
        double ic1 = 0.0, ic2 = 0.0;
        inline double lp(double x, double g, double k) {
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            return v2;
        }
    };
    struct MidiEv { int offset, note; float vel; bool on; };
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    void configure();
    void control();
    int snapNote(double m, unsigned mask) const;
    int scaleStep(int note, int steps, unsigned mask) const;
    void want(int id, double note, double vel);
    double osc(int e, Voice& v, int u, double dt);
    double rnd() { rng_ = rng_ * 1664525u + 1013904223u; return static_cast<double>(rng_ >> 8) / 8388608.0 - 1.0; }

    double fs_ = 48000.0, bpm_ = 120.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    uint32_t rng_ = 0x1234567u;
    // notes
    std::array<bool, 128> held_{};
    std::array<float, 128> heldVel_{};
    std::array<MidiEv, 128> inQ_{};
    int inN_ = 0;
    std::array<MidiEv, 128> outQ_{};
    int outN_ = 0, outRead_ = 0;
    std::array<bool, 128> sent_{};
    std::array<Voice, kVoices> v_{};
    std::array<int, 24> wantId_{};
    std::array<double, 24> wantNote_{}, wantVel_{};
    int wantN_ = 0;
    hem::voice::Yin yin_;
    bool heard_ = false;
    int snapped_ = 48, ctrl_ = 0;
    double autoTarget_ = 48.0, autoHz_ = 0.0;
    // arp
    double arpPhase_ = 0.0;
    int arpStep_ = 0, arpDirSign_ = 1, arpNote_ = -1;
    std::array<int, 64> arpSeq_{};
    int arpLen_ = 0;
    // synth
    std::array<std::array<Svf, 2>, 2> filt_{};
    double envAtt_ = 0.01, envRel_ = 0.001, glide_ = 0.01;
    // vocoder
    int nb_ = 24;
    std::array<std::array<hem::dsp::Biquad, 2>, kMaxBands> anaBp_{};
    std::array<std::array<std::array<hem::dsp::Biquad, 2>, 2>, kMaxBands> synBp_{};
    std::array<double, kMaxBands> ev_{}, ec_{}, w_{};
    double evAtt_ = 0.1, evRel_ = 0.01, ecC_ = 0.01, ecAtt_ = 0.1, ecTot_ = 0.0, dynP_ = 1.0;
    hem::dsp::Biquad breathHp_;
    // mixer + FX + limiter
    std::array<std::array<hem::eqs::BandChain<2>, 2>, 3> tone_{};
    hem::fx::StereoChorus chorus_;
    hem::fx::EchoDelay delay_;
    hem::fx::SmallFdn reverb_;
    std::array<hem::eqs::BandChain<1>, 2> drTone_{};
    double limG_ = 1.0, limRel_ = 0.001, limGr_ = 0.0;
    double gateEnv_ = 0.0, gateGain_ = 1.0, gAtt_ = 0.1, gRel_ = 0.001, gFall_ = 0.99;
    bool gateOpen_ = false;
    int gateHold_ = 0;
    // meters
    double pkVoice_ = 0.0, pkSynth_ = 0.0, pkProc_ = 0.0, pkHold_ = 0.0;
    hem::dsp::PeakMeter outM_[2], inM_[2];
    std::array<float, 128> keys_{};
};

} // namespace hem::vcrs
