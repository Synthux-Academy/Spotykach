#include "vox.h"
#include "expose.h"

using namespace spotykach;

Vox::Vox():
    _buffer             { nullptr },
    _next_inetrval      { 240 },
    _interval_count     { 0 },
    _window_size        { kDefaultWindowSize },
    _att                { 1.f },
    _spread_gain        { .5f },
    _slope_att          { 0.f },
    _playhead_shift     { 0.f },
    _playhead_increment { 1.f },
    _pending_increment  { 1.f },
    _envelope_increment { 1.f },
    _start              { 0.f },
    _size               { kSliceMinSize },
    _spread             { kSliceMinSize },
    _full_size          { 2 * kWindowSlope },
    _iterator           { 0 },
    _decay_start        { 0 },
    _slope_counter      { 0 },
    _mode               { Mode::Linear },
    _speed_mode         { SpeedMode::Tape },
    _state              { State::idle },
    _max_win_count      { 2 },
    _win_count          { 0 },
    _win_slots          { 0 },
    _done_next          { 0 },
    _done_valid         { false },
    _shed_epoch         { 0 },
    _is_reverse         { false },
    _is_pending         { false },
    _is_suspended       { false }
    {};

void Vox::init(Buffer* buffer, const uint8_t vox_idx, GrainDirection& direction) {
    _direction = &direction;
    _buffer = buffer;
    _vox_idx = vox_idx;
    _xfade.SetStage(.5f);
}

void Vox::set_mode(const Mode mode)
{
    if (mode == _mode) return;
    _mode = mode;
    
    switch (_mode) {
        case Mode::Linear:
        for (auto& w: _wins) {
            if (w.is_active()) w.set_reverse(_is_reverse);
        }
        _max_win_count = 2;
        _window_size = kDefaultWindowSize;
        break;

        case Mode::Spread:
        _max_win_count = _wins.size();
        _win_count = 0;
        _env.reset();
        _iterator = 0;
        break;
    }
}

void Vox::trigger(const float increment) {
    if (_state == State::idle) {
        _win_count = 0;
        set_playhead_increment(increment);
        _do_trigger();
    }
    else {
        // The fading grains keep their speed, the new one applies on restart
        _pending_increment = std::clamp(increment, 0.f, 8.f);
        _is_pending = true;
        _decay();
    }
}

void Vox::stop() {
    _is_pending = false; // a stop cancels the restart of a retrigger
    switch (_state) {
        case State::idle:
        case State::decay: return;
        default: _decay();
    }
}

void Vox::_decay() {
    if (_state != State::decay && _state != State::idle) {
        _state = State::decay;
    }
}

void Vox::process(float& out0, float& out1) {
    out0 = 0.f;
    out1 = 0.f;
    _att = _slope_att;
    switch (_state) {
    case State::idle: return;
    case State::attack:
        if (++_slope_counter == kSliceSlope - 1) {
            _state = State::sustain;
        }
        _update_slope_att();
        break;

    case State::decay:
        if (--_slope_counter <= 0) {
        _stop();
        return;
        }
        _update_slope_att();
        break;

    case State::sustain:
        if (_mode == Mode::Spread) {
            _check_windows_spread();
        }
        else {
            for (uint8_t i = 0; i < _win_slots; i++) {
                _check_window(_wins[i]);
            }
        }
        break;
    }

    // No new grains while the voice fades out
    if (_mode == Mode::Spread && _state != State::decay) {
        _seed();
    }

    auto w_out0 = 0.f;
    auto w_out1 = 0.f;
    uint8_t active = 0;
    if (_playhead_increment > 0) {
        // One pass: render, and note for the next sample which windows are
        // done (_check_windows_spread) and where the last active one is.
        uint8_t done = 0;
        uint8_t slots = 0;
        for (uint8_t i = 0; i < _win_slots; i++) {
            auto& w = _wins[i];
            if (!w.is_active()) continue;
            w_out0 = 0.f;
            w_out1 = 0.f;
            w.process(_buffer, w_out0, w_out1);
            active ++;
            out0 += w_out0;
            out1 += w_out1;
            if (w.is_active()) slots = i + 1;
            if (w.is_done()) done ++; // done implies active: a window ends kWindowSlope later
        }
        _win_slots = slots;
        _done_next = done;
        _done_valid = true;
        if (!_is_suspended) {
            _att *= _env.process(_mode == Mode::Linear ? _envelope_increment : 1.f);
            _iterator ++;
        }
        if (_mode == Mode::Spread) {
            _spread_gain += (kSpreadGains.v[active] - _spread_gain) * kSpreadGainSmooth;
            _att *= _spread_gain;
        }
        out0 *= _att;
        out1 *= _att;
    }
    else {
        // Windows didn't move: those done stay done, _check_windows_spread walks them
        _done_valid = false;
        while (_win_slots > 0 && !_wins[_win_slots - 1].is_active()) _win_slots --;
    }
}

// Spread mode's _check_window for all windows. The decay test depends only
// on the voice, so it runs once, if any window is active. Which windows are
// done was noted while rendering the last sample, so usually no walk is needed.
void Vox::_check_windows_spread()
{
    uint8_t shed = 0;
    if (_shed_epoch != governor.shed_epoch()) {
        _shed_epoch = governor.shed_epoch();
        if (_shed_oldest()) shed = 1; // done from now
    }

    auto any_active = false;
    if (_done_valid) {
        // Since the last process() windows were only added (not done yet) or all stopped
        any_active = _win_slots > 0;
        auto done = static_cast<uint8_t>(_done_next + shed);
        _win_count = _win_count > done ? _win_count - done : 0;
    }
    else {
        for (uint8_t i = 0; i < _win_slots; i++) {
            auto& w = _wins[i];
            if (!w.is_active()) continue;
            any_active = true;
            if (w.is_done() && _win_count > 0) _win_count --;
        }
    }
    if (any_active && !_is_suspended && static_cast<float>(_iterator) >= _decay_start) {
        _decay();
    }
}

void Vox::_check_window(Window& w)
{
    if (!w.is_active()) return;
    float slice_playhead = 0;
    Phasor win_playhead;
    switch (_mode) {
    case Mode::Linear: {
            win_playhead = _speed_mode == SpeedMode::Tape ? w.play_head() : Phasor(w.steady_playhead());
            slice_playhead = win_playhead.to_float();
        }
        break;
    case Mode::Spread: {
            win_playhead = Phasor();
            slice_playhead = _iterator;
        }
        break;
    }
    if (!_is_suspended && slice_playhead >= _decay_start) {
        _decay();
    }
    if (w.is_done()) {
        if (_win_count > 0) _win_count --;
        if (_mode == Mode::Linear && _win_count == 0) _activate(win_playhead);
    }
}

// Governor emergency: fade out the oldest steady grain, never the last one.
// Fading it ends it within kWindowSlope; _check_windows_spread counts it done
// in the same pass.
bool Vox::_shed_oldest()
{
    if (_win_count <= 1) return false;
    Window* oldest = nullptr;
    for (uint8_t i = 0; i < _win_slots; i++) {
        auto& w = _wins[i];
        if (w.is_steady() && (!oldest || w.age() > oldest->age())) oldest = &w;
    }
    if (!oldest) return false;
    oldest->fade_out();
    return true;
}

void Vox::_seed()
{
    // Under load the governor holds new grains back, unless the voice has none.
    if (is_playing() && _win_count < _max_win_count && _interval_count >= _next_inetrval
        && (governor.allows_new() || _win_count == 0)) {
        _activate(Phasor());
        _next_inetrval = static_cast<size_t>(_window_size * _rnd() * .1f + 96);
        _interval_count = 0;
    }
    else {
        _interval_count ++;
    }
}

void Vox::_activate(Phasor playhead, const bool is_first) 
{
    for (uint8_t i = 0; i < _wins.size(); i++) {
        auto& w = _wins[i];
        if (!w.is_active()) {
            if (i >= _win_slots) _win_slots = i + 1;
            w.set_is_first(is_first);

            // Upon start the first window starts with zero...
            if (_playhead_shift != 0 && playhead != Phasor()) {
                //... afterwards every window gets shifted by delta
                if (_is_reverse) playhead -= Phasor(_playhead_shift);
                else playhead += Phasor(_playhead_shift);
            }

            Window::Params p;
            p.start = playhead;
            p.size = _window_size;
            p.increment = _playhead_increment;
            p.loop_length = _size;
            p.pan = _is_wide && _mode == Mode::Spread ? _rnd() : .5f;
            switch (_mode) {
                case Mode::Spread: {
                    p.loop_start = _start + _dice(_rand) * _spread * .5f;
                    if (p.loop_start < 0) p.loop_start += _full_size;
                    p.interp = Window::Interpolation::linear;
                    p.pos = Window::Position::relative;
                    break;
                }

                default:
                    p.loop_start = _start;
                    p.interp = Window::Interpolation::cubic;
                    p.pos = Window::Position::absolute;
            }
            p.reverse = _mode == Mode::Spread ? _direction->choose(_is_reverse) : _is_reverse;
            w.activate(p);
            _win_count ++;
            return;
        }
    }
}

float Vox::playhead() const
{ 
    for (auto& w : _wins) {
        if (w.is_active()) return w.readhead().to_float();
    } 
    return 0.f;
}

float Vox::envelope() const
{
    return is_playing() ? _att : -1.f;
}

void Vox::set_playhead_increment(const float value) 
{ 
    auto increment = std::clamp(value, 0.f, 8.f); // 8 = 2^36/12
    if (_is_pending) {
        // Fading out before a restart: the speed is for the restart
        _pending_increment = increment;
        return;
    }
    for (auto& w: _wins) w.set_increment(increment);
    _playhead_increment = increment; 
    _set_decay_start();
}

void Vox::set_reverse(const bool value) 
{ 
    if (value != _is_reverse) {
        _is_reverse = value;
        for (auto& w: _wins) {
            if (w.is_active()) w.flip_direction();
        }

        if (_is_suspended) return;

        if (_mode == Mode::Linear) {
            if (!value && _state == State::decay) {
                _state = State::sustain;
            }
            _env.reverse();
        }
    }
}

void Vox::set_size(const int32_t size) 
{
    _size = size;
    _env.set_length(size);
    _set_decay_start();
}

float Vox::_rnd() 
{
    return std::clamp(_dice(_rand) * .5f + .5f, 0.f, 1.f);
}

void Vox::set_shape(const float norm) 
{
    _env.set_shape(norm);
    auto is_suspended = _mode == Mode::Spread && norm < 0.05;
    if (_is_suspended && !is_suspended) {
        _iterator = 0;
        _env.reset();
    }
    _is_suspended = is_suspended;
}

void Vox::set_win_size(const float norm) 
{
    if (_mode == Mode::Spread) {
        _window_size = 2880 + static_cast<size_t>(norm * 21120); //max 500ms @48K 1x
    }
}

void Vox::_do_trigger() 
{
    _iterator = 0;
    _slope_counter = 0;
    _update_slope_att();
    _spread_gain = .5f;
    _shed_epoch = governor.shed_epoch();
    _activate(Phasor(), true);
    _env.trigger();
    _state = State::attack;
}

void Vox::_set_decay_start() {
    auto decay_length = kSliceSlope * _playhead_increment;
    if (decay_length < _size) {
        _decay_start = _size - decay_length;
    }
}

void Vox::_stop() 
{
    _state = State::idle;
    _env.reset();
    _xfade.SetStage(.5f);
    for (auto& w: _wins) w.deactivate();
    _win_slots = 0;
    _done_next = 0;
    _done_valid = true;
    _win_count = 0;
    _interval_count = 0;
    if (_is_pending) {
        _is_pending = false;
        set_playhead_increment(_pending_increment);
        _do_trigger();
    }
}
