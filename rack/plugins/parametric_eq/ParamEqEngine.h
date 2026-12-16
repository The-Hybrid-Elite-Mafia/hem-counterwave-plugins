// HEM Parametric EQ - engine: 6 bands + high/low pass, four modes (DIGITAL, ANALOG, LINEAR PHASE, MINIMUM PHASE).
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "ParamEqParams.h"
#include "RackEngine.h"
#include "dsp/Analyzer.h"
#include "dsp/Biquad.h"
#include "dsp/Convolver.h"
#include "dsp/Util.h"

#include <array>
#include <complex>
#include <vector>

namespace hem::peq {

struct Settings {
    int mode = kDigital;
    std::array<double, 6> f{}, g{}, q{};
    double hpF = 20, lpF = 20000;
    int hpSlope = 3, lpSlope = 3;   // 0 = 6 dB, 1 = 12 dB, 2 = 24 dB, 3 = OFF
};

// The filter chain one setting makes (used by the engine and by the faceplate curve).
struct Chain {
    std::array<dsp::Coefs, 10> c{};
    std::array<bool, 10> skip{};
    int n = 0;
};
// analog-prototype magnitude (exact target, dB) of the whole EQ at f Hz
double targetDb(const Settings& s, double f);
// band b's effective Q (ANALOG mode widens low-gain bands: proportional Q, like console EQs)
double effectiveQ(const Settings& s, int b);
Chain buildChain(const Settings& s, double fs);
// what the selected mode actually does at f Hz (IIR modes: the real biquads; FIR modes: the exact target)
double responseDb(const Settings& s, double f, double fs);

class ParamEqEngine : public hem::rack::Engine {
public:
    void prepare(double fs, int maxBlock, int channels) override;
    void reset() override;
    void setParam(int index, double plain) override;
    void process(const float* const* in, float* const* out, int channels, int frames, const float* const* side, int sideCh) override;
    int latencySamples() const override;
    int maxLatencySamples() const override { return firTaps_ / 2 + firBlock_; }
    double tailSeconds() const override { return 0.5; }
    void publish(hem::rack::Telemetry& t) override;
    const Settings& settings() const { return target_; }
private:
    void updateIir();
    void designFir();
    double fs_ = 48000.0;
    int maxBlock_ = 512;
    Settings target_, cur_;
    bool iirDirty_ = true, firDirty_ = true;
    int firHold_ = 0;
    int analyzer_ = 1, view_ = 3;
    double inGain_ = 1, outGain_ = 1, mix_ = 1;
    dsp::Smooth sIn_, sOut_, sMix_;
    std::array<std::array<dsp::Biquad, 10>, 2> bq_{};
    Chain chain_;
    std::array<dsp::AdaaTanh, 2> sat_{};
    std::array<dsp::Convolver, 2> lin_{}, minp_{};
    std::array<dsp::Delay, 2> dry_{};
    int firTaps_ = 4096, firBlock_ = 256;
    hem::rt::RtFft bigFft_;
    std::vector<std::complex<double>> spec_, cep_;
    std::vector<double> ir_, win_;
    int smoothCount_ = 0;
    dsp::Analyzer pre_, post_;
    std::array<dsp::PeakMeter, 2> inM_{}, outM_{};
    int lastMode_ = kDigital;
};

} // namespace hem::peq
