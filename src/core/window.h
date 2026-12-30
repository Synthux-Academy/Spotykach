#pragma once

#include <algorithm>
#include <bitset>
#include "hann.h"
#include "config.h"
#include "nocopy.h"
#include "buffer.h"
#include "phasor.h"
#include "skip.write.head.h"
#include "expose.h"

namespace spotykach {

class Window {
public:
  enum class Interpolation: uint8_t {
    linear,
    cubic
  };

  enum class Position: uint8_t {
    absolute,
    relative
  };

  Window():
    _start        { 0.f },
    _playhead     { },
    _readhead     { },
    _increment    { 1.f },
    _loop_start   { },
    _loop_length  { },
    _iterator     { 0 },
    _interp       { Interpolation::cubic },
    _position     { Position::absolute },
    _is_active    { false },
    _is_reverse   { false },
    _is_init      { false }
    {
      _set_pan(.5f);
    }

    struct Params {
      Phasor start;
      size_t size;
      float loop_start; 
      float loop_length;
      float increment;
      float pan;
      bool reverse;
      Interpolation interp;
      Position pos;
    };

    void activate(const Params p) 
    {
        _is_reverse = p.reverse;
        _size = p.size;
        _end = _size;
        _slope_out_start = _end - kWindowSlope;

        _loop_start = Phasor(p.loop_start);
        _loop_length = Phasor(p.loop_length);
        
        _steady_playhead = p.start.integral();
        _iterator = 0;

        _playhead = p.start;
        _increment = Phasor(p.increment);
        
        _interp = p.interp;
        _position = p.pos;
        
        _set_pan(p.pan);
        _update_rev_base();
        _is_active = true;
        _is_init = true;
    }

    bool is_active() const 
    { 
      return _is_active; 
    }

    void deactivate() 
    {
      _is_active = false;
      _iterator = 0;
    }

    void flip_direction() { set_reverse(!_is_reverse); }

    void set_reverse(const bool reverse)
    {
      if (reverse != _is_reverse) {
        auto base = _rev_base_ph;
        _playhead = base - _playhead;
        _steady_playhead = (base - Phasor(_steady_playhead)).integral();
    
        _is_reverse = reverse;
      }
    }

    void set_is_first(const bool val) {
      _is_first = val;
    }

    bool is_done() const {  
      return _iterator == _slope_out_start;  
    }

    /* Neither fading in nor out. */
    bool is_steady() const {
      return _is_active && _iterator >= kWindowSlope && _iterator < _slope_out_start;
    }

    size_t age() const {
      return _iterator;
    }

    /* Starts the fade-out now (governor). Size, which reverse reading is
       based on, stays; the window ends earlier. Only for a steady window. */
    void fade_out() {
      _end = _iterator + kWindowSlope;
      _slope_out_start = _iterator;
    }

    const Phasor& play_head() const 
    { 
      return _playhead; 
    }

    const Phasor& readhead() const 
    {
      return _readhead;
    }
    
    int32_t steady_playhead() const
    {
        return _steady_playhead;
    }

    void set_increment(const float val) 
    {
      _increment = Phasor(val);
    }

    void process(Buffer* buf, float& out0, float& out1) 
    {
        //Reverse playhead if needed
        _readhead = _is_reverse ? _rev_base_ph - _playhead : _playhead;
        _readhead += _loop_start;
        
        if (_is_init) {
          _is_init = false;
          _skip_write_head_if_needed(buf, _rev_base_ph.integral());
        }

        buf->read_linear(_readhead, out0, out1);
        // Next sample's read: at higher pitches it's in another cache line
        buf->prefetch(_is_reverse ? _readhead - _increment : _readhead + _increment);

        // Window envelope
        auto att = _attenuation();
        out0 *= att;
        out1 *= att;
        if (_is_panned) {
          // Square law pan, the XFade with zero on the other sides
          out0 *= _pan_l;
          out1 *= _pan_r;
        }

        // Advance playhead
        _playhead += _increment;
        _steady_playhead ++;
        if (++_iterator == _end) _is_active = false;
    }
  
private:
    NOCOPY(Window)

    // Reverse reading mirrors around this. Depends on position, loop length
    // and size only, so it's updated when those change, not per sample.
    void _update_rev_base()
    {
      _rev_base_ph = _position == Position::absolute ? _loop_length : Phasor(static_cast<int32_t>(_size));
    }

    void _set_pan(const float pan)
    {
      auto stage = std::clamp(pan, 0.f, 1.f);
      auto sq = stage * stage;
      _pan_l = 1.f - sq;
      _pan_r = 2.f * stage - sq;
      _is_panned = stage != .5f;
    }

    float _attenuation() {
      if (_iterator < kWindowSlope) {
        return _is_first ? 1.f :  bleeptools::Hann::win().point(_iterator * kSlopeKof); //use fade-in of the slice
      }
      
      if (_iterator > _slope_out_start) {
        return bleeptools::Hann::win().point((_end - _iterator - 1) * kSlopeKof);
      }
      
      return 1.f;
    }

    void _skip_write_head_if_needed(Buffer* buf, const int32_t rev_base)
    {
      if (!buf->is_overdubbing()) return;

      SkipRequest r;
      r.ph = &_playhead;
      r.rh = &_readhead;
      // Shorten the window without moving the reverse base.
      r.ws = &_end;
      r.ls = _loop_start.integral();
      r.ll = _loop_length.integral();
      r.rb = rev_base;
      r.inc = _increment.to_float();
      r.wh = static_cast<int32_t>(buf->write_head());
      r.rs = static_cast<int32_t>(buf->rec_size());
      r.is_rev = _is_reverse;

      skip_write_head(r);
      _slope_out_start = _end - kWindowSlope;
    }

    static constexpr auto kSlopeKof = 1.f / kWindowSlope;
    
    float _start;
    Phasor _playhead;
    Phasor _readhead;
    Phasor _increment;
    Phasor _loop_start;
    Phasor _loop_length;
    Phasor _rev_base_ph;
    float _pan_l;
    float _pan_r;
    size_t _size;
    size_t _end; // where the window ends: its size, or earlier after fade_out()
    size_t _slope_out_start;
    int32_t _steady_playhead;
    size_t _iterator;
    Interpolation _interp;
    Position _position;
    bool _is_first;
    bool _is_panned;
    bool _is_active;
    bool _is_reverse;
    bool _is_init;
};
};
