// HEM MonitorSphere - binaural reference monitoring: hear a speaker setup (2.0 / 5.1 / 7.1) on headphones.
// Written from scratch for the rack.
//   INPUT FORMAT: MONO (the centre speaker), STEREO (L / R speakers), SURROUND (a stereo mix spread onto the whole
//   layout: centre from the mid, surrounds from the delayed, darkened side signal, LFE from the low mid) or AMBIX
//   (first-order horizontal B-format carried on the pair: ch 1 = W, ch 2 = Y, decoded to the speaker ring).
//   Speakers missing from the MONITOR SYSTEM fold into their neighbours (-3 dB). Each speaker: level, SOLO, MUTE.
//   Every speaker is rendered with a spherical-head model (Brown & Duda 1998): the far ear hears it later (Woodworth
//   delay, up to ~0.7 ms) and darker (the head-shadow filter, alpha 0.1 .. 2), sources behind lose some highs (pinna),
//   sources above get a little brighter. HEAD SIZE (circumference) and EAR-TO-EAR (around the back) set the head
//   radius. ROTATION turns the listener; HEAD TRACKING adds yaw / pitch / roll from a tracker that sends MIDI CCs
//   (16-18 or 1-3) or from host automation (TRACK YAW / PITCH / ROLL), smoothed by RATE, each axis LOCKable, CENTER
//   CALIBRATE makes the current pose "straight ahead", RESTART clears it. AMBIENCE adds a small room.
//   HEADPHONE PROFILE + CORRECTION: generic EQ for the headphone type (not a measured model). EQ ONLY = the plain
//   stereo through the correction only; SOLO = only what the correction changes. OUTPUT L / R, meters.
//   SCENES A / B / C remember the layout (system, format, rotation, ambience, centre trim, spreads, levels).
//   MONITORING ONLY: bypass it (or take it off the master) before you export. Zero latency; MASTER BYPASS exact.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "MonitorSphereParams.h"
#include "RackEngine.h"
#include "VoiceFx.h"
#include "dsp/Biquad.h"
#include "dsp/Util.h"

#include <array>
#include <atomic>

namespace hem::monitorsphere {

enum : int {
    kTOutL = 0, kTOutR, kTYaw, kTPitch, kTRoll, kTRadius,
    kTAz = 16,          // per speaker: azimuth in the head's frame (deg, left +)
    kTLvl = 32,         // per speaker: feed level (dBFS)
    kTOn = 48,          // per speaker: 1 = in the system and heard
};

struct Fo { // first-order section (analog (n1 s + n0) / (d1 s + d0), bilinear)
    double b0 = 1, b1 = 0, a1 = 0, z = 0;
    void design(double n1, double n0, double d1, double d0, double fs) {
        const double K = 2.0 * fs, a0 = d1 * K + d0;
        b0 = (n1 * K + n0) / a0;
        b1 = (n0 - n1 * K) / a0;
        a1 = (d0 - d1 * K) / a0;
    }
    inline double tick(double x) { const double y = b0 * x + z; z = b1 * x - a1 * y; return y; }
};

class MonitorSphereEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int i, double v) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    void publish(hem::rack::Telemetry& t) override;
    void action(int id) override;
    bool outputParam(int& index, double& plain) override;
    void midiCC(int cc, double value) override;
    double tailSeconds() const override { return 1.0; }
    // tests
    double headRadius() const { return radius_; }
    double yaw() const { return yaw_; }
    double paramValue(int i) const { return P(i); }

private:
    double P(int k) const { return p_[static_cast<std::size_t>(k)]; }
    int I(int k) const { return static_cast<int>(std::lround(P(k))); }
    void configure();
    void orient(int frames);
    void queue(int idx, double v);
    void sceneSwitch(int from, int to);
    double fs_ = 48000.0;
    std::array<double, kNumParams> p_{};
    bool dirty_ = true;
    // speaker layout
    std::array<double, kSpk> az_{}, gain_{};
    std::array<bool, kSpk> on_{};
    double radius_ = 0.0875;
    // per speaker rendering
    std::array<hem::dsp::Delay, kSpk> line_;
    std::array<std::array<Fo, 2>, kSpk> shadow_{};
    std::array<Fo, kSpk> pinna_{};
    std::array<std::array<double, 2>, kSpk> dly_{}, dlyT_{};
    std::array<double, kSpk> feedPk_{};
    // upmix
    hem::dsp::Delay sideD_;
    hem::dsp::Biquad sideLp_, lfeLp_;
    // room, headphone EQ, output
    hem::fx::SmallFdn room_;
    std::array<std::array<hem::dsp::Biquad, 2>, 2> hpEq_{};
    hem::dsp::Smooth amb_, outL_, outR_;
    double pkL_ = 0.0, pkR_ = 0.0, pkFall_ = 0.999;
    // head pose
    double yaw_ = 0.0, pitch_ = 0.0, roll_ = 0.0, rawYaw_ = 0.0, rawPitch_ = 0.0, rawRoll_ = 0.0;
    bool snapPose_ = true;
    std::array<double, 3> cc_{}; // last MIDI tracker values (deg)
    bool ccNew_ = false;
    // scenes / slots / parameter writes
    int scene_ = 0, slot_ = 0, pendingScene_ = -1, pendingSlot_ = -1;
    bool restoring_ = false;
    std::atomic<int> act_{0};
    std::array<std::pair<int, double>, 160> outQ_{};
    int outN_ = 0, outRd_ = 0;
};

} // namespace hem::monitorsphere
