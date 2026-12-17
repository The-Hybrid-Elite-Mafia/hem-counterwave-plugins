// HEM StackLock - the offline part: what happens to a captured take between "CAP off" and playback.
//   analyse(): band energies (8 log bands every 5 ms), loudness, YIN pitch, noise floor, phrase markers and a
//              waveform overview of one capture.
//   plan():    locks a captured track onto its reference. Time: dynamic time warping of the two band-energy
//              sequences inside a +-1 s band (RESOLUTION = 20 / 10 / 5 ms steps), the warp smoothed by TIME MODE
//              (A tight 30 ms, B loose 120 ms), scaled by TIME LOCK, held untouched where SKIP REF finds the
//              reference silent, kept monotonic. Pitch: the track's YIN curve read through the warp against the
//              reference's, the stack interval (unison for doubles, the harmony interval for harmonies) kept, the
//              difference corrected by PITCH LOCK (NATURAL = only the slow pitch line, the singer's own vibrato
//              stays; VIBRATO = every wobble follows the reference), plus TRANSPOSE and FINE. SELECTED REGION
//              settings replace the track settings inside the region; BYPASS REGION leaves it untouched.
//   render():  WSOLA time warp (1024-sample grains, 256 hop, waveform-matched grain starts; positions found on the
//              mono sum so DUAL / MID-SIDE stay phase-coherent), then the grain pitch shifter with formant
//              correction (FORMANT moves the voice character on top), then the NOISE FILTER (AUTO: 8 dB over the
//              take's own noise floor, 12 dB range; ON: 14 dB over, 30 dB range). MID-SIDE: the side is warped
//              in time only.
// Written from scratch; no audio-thread code here (everything allocates).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace hem::stacklock {

constexpr int kBands = 8, kOvStep = 256;

// one analysed capture; immutable once published
struct Capture {
    double fs = 48000.0;
    int64_t origin = 0;   // project sample of index 0
    int64_t len = 0;
    int chans = 1;        // 1 = mono sum (SUM), 2 = L / R (DUAL, MID-SIDE)
    std::array<std::vector<float>, 2> a;
    int hop = 240;        // analysis frame (5 ms)
    std::vector<std::array<float, kBands>> feat;  // band energies, dB
    std::vector<float> eDb;                       // frame loudness, dB
    std::vector<float> f0;                        // Hz, 0 = unvoiced
    float floorDb = -90.0f;
    std::vector<double> markers;                  // phrase start / end pairs, project seconds
    std::vector<float> ovMin, ovMax;              // waveform overview, one pair per kOvStep samples
    uint64_t version = 0;
    double startSec() const { return static_cast<double>(origin) / fs; }
    double endSec() const { return static_cast<double>(origin + len) / fs; }
    int frames() const { return static_cast<int>(eDb.size()); }
    bool active(int k) const { return k >= 0 && k < frames() && eDb[static_cast<std::size_t>(k)] > floorDb + 12.0f; }
};

std::shared_ptr<Capture> analyse(double fs, int64_t origin, int chans, std::array<std::vector<float>, 2> audio, uint64_t version);

struct Settings {
    bool timeOn = true, pitchOn = true, skipRef = false, regBypass = false;
    double timeLock = 85.0, pitchLock = 65.0;
    int res = 1, stereo = 0, timeMode = 0, pitchMode = 0, noise = 0;
    double transpose = 0.0, formant = 0.0, fine = 0.0;
    double regA = 0.0, regB = 0.0;   // project seconds; no region while regB <= regA
    double regTime = 85.0, regPitch = 65.0, regTranspose = 0.0, regFormant = 0.0, regFine = 0.0;
    int regTimeMode = 0;
    bool hasRegion() const { return regB > regA + 0.005; }
    bool operator==(const Settings&) const = default;
};

// per analysis frame of the captured track (output timeline = the track's own project time)
struct Plan {
    int hop = 240;
    std::vector<double> src;   // source position (samples from the capture start) for the frame's start
    std::vector<float> st;     // pitch shift, semitones
    std::vector<float> fmt;    // formant move on top of the correction, semitones
    std::vector<float> gate;   // noise filter gain
    int interval = 0;          // stack interval found against the reference (semitones)
    double meanShiftMs = 0.0, maxShiftMs = 0.0, meanCorrCents = 0.0;
    bool timeUsed = false, pitchUsed = false;
};

// ref may be null (no reference in the group yet): then only TRANSPOSE / FORMANT / FINE / NOISE act
Plan plan(const Capture& dub, const Capture* ref, const Settings& s);

struct Render {
    int64_t origin = 0, len = 0;
    int chans = 1;
    std::array<std::vector<float>, 2> a;
    std::vector<float> ovMin, ovMax;
    Plan info;
};

// cancel: polled now and then; a render that is cancelled returns null. progress 0..1 is written as it goes.
std::shared_ptr<Render> render(const Capture& dub, const Plan& p, int stereo, const std::atomic<bool>* cancel, std::atomic<float>* progress);

} // namespace hem::stacklock
