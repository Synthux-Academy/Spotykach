#pragma once

#include "daisysp.h"

namespace spotykach {

class RandomLFO {
public:
    RandomLFO();
    ~RandomLFO() = default;

    void init(const float sample_rate);

    void set_freq(const float freq) { _phase_inc = freq * _sr_kof; }

    void set_amp(const float amp) { _noise.SetAmp(amp); }

    // Keeps _flip: in sync the reset lands right around the phase wrap, and
    // clearing it there would take a second value for the same step.
    void reset() { _phase = 0; }

    float process();

private:
    daisysp::WhiteNoise _noise;

    float _sr_kof;
    float _phase;
    float _phase_inc;
    float _sample;
    bool  _flip;
};
    
};
