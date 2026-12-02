#pragma once

#include <cstdlib>
#include <array>
#include <stdint.h>

#include "xfade.h"
#include "config.h"
#include "softswitch.h"
#include "nocopy.h"
#include "phasor.h"

namespace spotykach {

class Buffer {
public:
    struct Frame {
        float l;
        float r;
    };  

    Buffer();
    ~Buffer() {};

    int ref;

    void init(Frame* buf, size_t length);

    // Called per grain per sample: inline, and the wrap is an addition or
    // subtraction (read positions are within one length of the range almost
    // always), with the modulo kept only as the fallback.
    void read_linear(const Phasor& frame, float& out0, float& out1)
    {
        if (_size == 0) {
            out0 = out1 = 0.f;
            return;
        }

        // Wrap integer part into [0, size)
        const auto size = static_cast<int32_t>(_size);
        auto int_fr = frame.integral();
        if (int_fr >= size) {
            int_fr -= size;
            if (int_fr >= size) int_fr %= size;
        }
        else if (int_fr < 0) {
            int_fr += size;
            if (int_fr < 0) {
                int_fr %= size;
                if (int_fr < 0) int_fr += size;
            }
        }

        auto next_fr = int_fr + 1;
        if (next_fr == size) next_fr = 0;

        // Fractional part has constant precision regardless of the frame position
        auto frac_fr = frame.fraction();

        auto a = _buffer[int_fr];
        auto n = _buffer[next_fr];

        out0 = a.l + frac_fr * (n.l - a.l);
        out1 = a.r + frac_fr * (n.r - a.r);

        _read_head = next_fr;
    }
    
    // Starts loading the frames a later read_linear(frame) needs into the
    // data cache, so the SDRAM access overlaps other work instead of
    // stalling it. A hint only (PLD): it never faults and changes no result.
    void prefetch(const Phasor& frame) const
    {
        const auto size = static_cast<int32_t>(_size);
        auto int_fr = frame.integral();
        if (int_fr >= size) int_fr -= size;
        else if (int_fr < 0) int_fr += size;
        if (int_fr < 0 || int_fr >= size) return; // far out, the read wraps it, rare
        __builtin_prefetch(&_buffer[int_fr]);
        __builtin_prefetch(&_buffer[int_fr + 1 < size ? int_fr + 1 : 0]);
    }

    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _state != State::idle; }
    bool is_overdubbing() const { return _cut_switch.is_on() && is_recording(); };
    void set_feedback(const float val); 
    void write(const float in0, const float in1);
    void cut();
    bool read_reset_did_cut();
    void clear();

    float norm_rec_size() const { return _size * _buffer_size_kof; }
    size_t rec_size() const { return _size; }
    void set_rec_size(const size_t);
    bool is_empty() const { return _size == 0; }
    
    size_t read_head() const { return _read_head; }
    size_t write_head() const { return _write_head; }

    Frame* raw() const { return _buffer; }
    size_t size() const { return _buffer_size; }

private:
    NOCOPY(Buffer)

    static constexpr auto kFadeCurveKof = 1.f / kRecordFade;

    enum class State: uint8_t {
        idle,
        fadein,
        sustain,
        fadeout
    };

    SoftSwitch _cut_switch;

    Frame*  _buffer;
    size_t  _buffer_size;
    float   _buffer_size_kof;
    float   _feedback;
    size_t  _size;
    size_t  _target_length;
    size_t  _write_head;
    size_t  _read_head;
    size_t  _fade_counter;
    size_t  _wrap_counter;
    State   _state;
    bool    _did_cut;
};

};
