#pragma once

#ifndef LFO_H
#define LFO_H

#include "lutsinosc.h"
#include "daisysp.h"
#include "random.lfo.h"

namespace spotykach {

static float curved_value(float norm)
{
    if (norm < .5f) norm = 1.5f * norm / (norm + 1.f); 
    else norm = norm * norm * 0.6666666667f + .334f;
    return std::clamp(norm, 0.f, 1.f);
}

class LFO {
public:
    enum class Type: uint8_t {
        sine,
        square,
        saw,
        random
    };

    LFO() = default;
    ~LFO() = default;

    void init(const float sample_rate) { 
        _sine.init(sample_rate); 
        _osc.Init(sample_rate);
        _osc.SetAmp(1.f);
        _random.init(sample_rate);
        _dice.Init();
        _dice.SetSeed(kDiceSeed);
    }
    
    void set_speed(const float val) { 
        _sine.set_freq(val); 
        _osc.SetFreq(val);
        _random.set_freq(val);
    }

    void set_glow(const float val) {
        _amp = curved_value(val);
    }

    // 0...1, for square and random: the chance that a step (a pulse, a new value)
    // plays. A missed step holds the last value, so a missed pulse stays low.
    void set_chance(const float val) {
        _chance = val;
    }

    void set_type(const Type type) {
        _type = type;

        switch (_type) {
            case Type::saw: _osc.SetWaveform(daisysp::Oscillator::WAVE_RAMP); break;
            case Type::square: _osc.SetWaveform(daisysp::Oscillator::WAVE_SQUARE); break;
            default: break;
        }
    }

    float process() {
        return (_sample() + 1.f) * .5f * _amp;
     }

     void reset()
     {
        _sine.reset();
        _random.reset();
        _osc.Reset();
     }

private:
    
     float _sample() {
        switch (_type) {
            case Type::saw: return _osc.Process();
            case Type::square: return _square();
            case Type::random: return _random_step();
            default: return _sine.process();
        }
     } 

     float _square() {
        auto s = _osc.Process();
        auto is_high = s > 0.f;
        if (is_high && !_is_high) _is_pulse_on = _roll();
        _is_high = is_high;
        return _is_pulse_on ? s : -1.f;
     }

     // RandomLFO takes a new value every half cycle.
     float _random_step() {
        auto s = _random.process();
        if (s != _random_last) {
            _random_last = s;
            if (_roll()) _random_out = s;
        }
        return _random_out;
     }

     bool _roll() {
        if (_chance >= 1.f) return true; // the noise can reach 1, which would miss
        return (_dice.Process() + 1.f) * .5f < _chance;
     }

    // Not RandomLFO's seed (1). In random mode both generators advance once per
    // step, and the same or a small seed would tie each roll to the value it decides on.
    static constexpr int32_t kDiceSeed = static_cast<int32_t>(0x9E3779B9);

    LUTSinOsc _sine;
    RandomLFO _random;
    daisysp::Oscillator _osc;
    daisysp::WhiteNoise _dice;

    Type _type;

    float _amp;
    float _chance      { 1.f };
    float _random_last { 0.f };
    float _random_out  { 0.f };
    bool  _is_high     { false };
    bool  _is_pulse_on { true };
};
};

#endif