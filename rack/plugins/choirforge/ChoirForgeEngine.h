// HEM ChoirForge - eight-voice harmony engine. Written from scratch for the rack on the shared voice tools
// (voiceshared: GrainShifter pitch shift, FormantShifter, Yin pitch tracking).
//   The lead's pitch is tracked (Yin) and settled into a HELD NOTE (it must move past CENTS TOLERANCE for TIME
//   TOLERANCE before the harmony follows). Each of 8 voices is the lead pitch-shifted to its own note:
//     SEMITONES    held note + PITCH (LOCK snaps it into KEY / SCALE)       - keeps the singer's own vibrato
//     SCALE STEPS  PITCH counts steps of the scale (2 = a third in key)     - true diatonic harmony
//     MIDI NOTES   the held MIDI / on-screen keys, lowest to voice 1         - play the choir from a keyboard
//     FIXED NOTE   overrides all of these: the voice sings that note exactly
//   + FINE, GLOBAL PITCH, GLIDE between notes (SYNC = note value of the tempo). FORMANT shifts the voice's tone
//   (bigger / smaller throat), FORMANT COMP keeps the original formants when the pitch moves, GLOBAL FORMANT for all.
//   Per voice: DELAY (+ SYNC) with FEEDBACK, FILTER LP / HP / BP, PAN, LEVEL, ON, SOLO, HARMONY mix fader.
//   SPREAD fans the voices across the stereo field. SOURCE INPUT = the lead in the mix, CORRECTION tunes the lead
//   itself (SOFT / STRONG to the scale, TO NOTES = to the held keys). MODULATION: LFO 1-4, ENV 1-2 (input followers),
//   LOUD, TRACK (input pitch) and SPREAD (a different amount per voice), each with DEPTH and ASSIGN TO.
//   SNAPSHOTS store the voicing (PITCH + FIXED NOTE of all voices) into 8 slots; selecting / automating SNAPSHOT
//   recalls one (sent back to the host as parameter changes).
// Latency: grain window / 2 + formant frame (1536 samples at 48 kHz), the lead is delayed to match. BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ChoirForgeParams.h"
#include "FormantShifter.h"
#include "GrainShifter.h"
#include "RackEngine.h"
#include "Yin.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <cstdint>

namespace hem::choirforge {

enum : int { kTIn = 0, kTOutL, kTOutR, kTHz, kTHeld, kTVoiceDb0 = 8, kTVoiceNote0 = 16, kTKeys = 32, kTHist = 200 };
inline constexpr int kHistPoints = 128;

class ChoirForgeEngine : public hem::rack::Engine {
public:
    static constexpr int kGrain = 1024;
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override { return kGrain / 2 + hem::voice::FormantShifter::latency(); }
    double tailSeconds() const override { return 5.0; }
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    void midiEvent(int offset, int note, float velocity, bool on) override;
    bool outputParam(int& index, double& plain) override;
    void setHostTempo(double bpm) override { hostBpm_ = bpm; }
    // the note (MIDI, fractional) voice v aims for given a held input note; -1 = silent (MIDI NOTES without a key)
    double voiceNote(int v, int held) const;
    int heldNote() const { return held_; }
    static int snapToScale(int note, int key, unsigned mask);
    static int scaleStep(int note, int steps, int key, unsigned mask);
    static double noteMs(double ms, double bpm);

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    double V(int v, int k) const { return P(vp(v, k)); }
    void configure();
    void modulate();
    unsigned mask() const;
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    double hostBpm_ = 0.0;
    // tracking
    hem::voice::Yin yin_;
    double midiIn_ = 60.0;
    bool voiced_ = false;
    int held_ = -1, cand_ = -1, candCount_ = 0;
    std::array<bool, 128> keys_{};
    // lead
    std::array<hem::voice::GrainShifter, 2> srcShift_{};
    std::array<hem::dsp::Delay, 2> srcAlign_{}, byDelay_{};
    double corr_ = 0.0;
    hem::dsp::Smooth srcGain_, outGain_;
    // voices
    struct Voice {
        hem::voice::GrainShifter shift;
        hem::voice::FormantShifter formant;
        hem::dsp::Delay delay;
        hem::dsp::Biquad filter;
        double interval = 0.0, gain = 0.0, gl = 1.0, gr = 1.0, delayS = 0.0, target = 0.0;
        bool awake = false;
        double modPitch = 0, modFormant = 0, modPan = 0, modLevel = 0, modDelay = 0, modFilter = 0;
        double lastFilterHz = -1.0, peak = 0.0, note = -1.0;
    };
    std::array<Voice, kVoices> v_{};
    // modulation
    std::array<double, 4> lfoPh_{}, lfoSh_{};
    std::array<double, 2> env_{};
    double loud_ = 0.0;
    uint32_t rng_ = 4242u;
    int modCount_ = 0;
    // snapshots
    int lastSnap_ = 0;
    bool pendingRecall_ = false, pitchTouched_ = false, started_ = false;
    std::array<std::pair<int, double>, 2 * kVoices> outQ_{};
    int outN_ = 0, outR_ = 0;
    // meters
    double inPk_ = 0.0;
    std::array<double, 2> outPk_{};
    std::array<float, kHistPoints> hist_{};
    int histPos_ = 0, histCount_ = 0;
    double histPk_ = 0.0;
};

} // namespace hem::choirforge
