#include "synclock.h"

using namespace bleeptools;

SynClock::SynClock():
_on_tick             { nullptr },
_context             { nullptr },
_manual_tempo        { 120.f },
_units_per_second    { 1000000 },
_ppqn_in             { 4 },
_ppqn_out            { 48 },
_tr_time             { 0 },
_ticks_per_clock     { 12 },
_ticks               { 0 },
_fticks              { 0 },
_ticks_at_last_clock { 0 },
_tempo_ticks         { 0 },
_tempo_units         { 500000 },
_hold                { false },
_relock              { true },
_kick_pending        { false },
_is_running          { false },
_is_about_to_run     { false },
_external_clock      { false }
{}

void SynClock::init(const uint32_t update_interval, const uint32_t ppqn_out, const uint32_t units_per_second) {
    _units_per_second = static_cast<int32_t>(units_per_second > 0 ? units_per_second : 1);
    _ppqn_out = static_cast<int32_t>(ppqn_out > 0 ? ppqn_out : 1);
    _tr_time = _ppqn_out * static_cast<int32_t>(update_interval);
    if (_ppqn_in <= 0 || _ppqn_out % _ppqn_in != 0) _ppqn_in = _ppqn_out;
    _ticks_per_clock = _ppqn_out / _ppqn_in;
    _tempo_units = _units_per_beat(_manual_tempo);
    reset();
}

void SynClock::set_ppqn_in(const uint32_t value) {
    const auto ppqn_in = static_cast<int32_t>(value);
    if (ppqn_in <= 0 || _ppqn_out % ppqn_in != 0) return;
    _ppqn_in = ppqn_in;
    _ticks_per_clock = _ppqn_out / _ppqn_in;
    _restart_sync();
}

void SynClock::set_tempo(const float bpm) {
    // Ignore changes below the 2nd decimal digit.
    const float delta = bpm - _manual_tempo;
    if (delta < .01f && delta > -.01f) return;
    _manual_tempo = bpm;
    // An external clock sets the tempo; this one is kept for later.
    if (!_external_clock) _tempo_units = _units_per_beat(_manual_tempo);
}

void SynClock::run() {
    reset();
    resume();
}

void SynClock::resume() {
    _restart_sync();
    if (_external_clock) {
        _is_running = false;
        _is_about_to_run = true;
        _kick_pending = false;
    }
    else {
        _is_running = true;
        _is_about_to_run = false;
        _kick_pending = true;
    }
}

void SynClock::stop() {
    _is_running = false;
    _is_about_to_run = false;
    _kick_pending = false;
    _hold = false;
}

void SynClock::reset() {
    _fticks = 0;
    _ticks = 0;
    _ticks_at_last_clock = 0;
    _tempo_ticks = 0;
    _hold = false;
    _relock = true;
}

void SynClock::set_external_clock(const bool on) {
    if (on == _external_clock) return;
    const bool active = _is_running || _is_about_to_run;
    _external_clock = on;
    _restart_sync();
    if (on) {
        // Wait for the next pulse.
        _is_running = false;
        _is_about_to_run = active;
    }
    else {
        // Continue at the set tempo. (Holding would never end: only a
        // pulse clears it.)
        _tempo_units = _units_per_beat(_manual_tempo);
        _is_running = active;
        _is_about_to_run = false;
    }
}

void SynClock::_restart_sync() {
    _fticks = 0;
    _tempo_ticks = 0;
    _ticks_at_last_clock = _ticks;
    _hold = false;
    _relock = true;
}

int32_t SynClock::_units_per_beat(const float bpm) const {
    const float clamped = bpm < kMinTempo ? kMinTempo : (bpm > kMaxTempo ? kMaxTempo : bpm);
    return static_cast<int32_t>(60.0 * _units_per_second / clamped + 0.5);
}

int32_t SynClock::_clamp_tempo_units(const int64_t units) const {
    const int64_t fastest = _units_per_beat(kMaxTempo);
    const int64_t slowest = _units_per_beat(kMinTempo);
    return static_cast<int32_t>(units < fastest ? fastest : (units > slowest ? slowest : units));
}

void SynClock::_external_clock_tick() {
    if (_is_about_to_run) {
        // The first pulse after run() / resume(): the downbeat. It plays
        // the current tick, so the count doesn't advance; the tempo is
        // learnt again from the next pulse.
        _is_about_to_run = false;
        _is_running = true;
        _restart_sync();
        _emit(1, true);
        return;
    }
    if (!_is_running) return;
    _hold = false;
    _emit_ticks(true);
}

/*
Derived from Maximum MIDI Programmer's ToolKit Copyright ©1993-1998 by Paul Messick and modified
to maintain precision while running at slower rates. Namely _tempo_units calculation was changed.

This method generates internal ticks and also synchronises to the external clock. So it's called both from
the update timer and upon external clock tick reception.

nticks - integer ticks
_fticks - fractional ticks
_tempo_ticks - integer ticks count since last external clock
_tempo_units - tempo in time units / beat (quarter note)
_hold - flag to stop advancing internal timeline if the number of internal ticks exceeded expected count of internal ticks per external tick
_tr_time - internal resolution (_ppqn_out) multiplied by the update interval.

Invariant between two pulses: _tempo_ticks * _tempo_units + _fticks = (timer calls) * _tr_time,
i.e. the time since the last pulse times _ppqn_out.
*/
void SynClock::_emit_ticks(const bool on_external_tick) {
    // Keep the counters in range without losing the alignment to the last pulse.
    if (_ticks >= kOverflowThresh) {
        _ticks -= _ticks_at_last_clock;
        _ticks_at_last_clock = 0;
    }

    // The downbeat after run() / resume() on the internal clock.
    if (_kick_pending) {
        _kick_pending = false;
        _emit(1, true);
    }

    int32_t nticks = 0;

    //If we generated more internal ticks per external tick as expected,
    //we don't advance internal "timeline", but only accumulate _tempo_ticks
    //in order to calculate and correct the tempo.
    //This flag is set to false upon reception of the external tick.
    if (_hold) {
        nticks = (_fticks + _tr_time) / _tempo_units;
        _fticks += _tr_time - nticks * _tempo_units;
        // Saturates during a long dropout.
        if (_tempo_ticks < kOverflowThresh) _tempo_ticks += nticks;
        return;
    }

    //Once a tick of the external clock is received,
    //we do resync, i.e. align internal timeline with the external one
    //and adjust tempo.
    if (on_external_tick) {
        nticks = _ticks_per_clock - (_ticks - _ticks_at_last_clock);
        if (nticks < 0) nticks = 0;
        _ticks_at_last_clock = _ticks + nticks;
        // The time since the last pulse, in time units (64-bit: the
        // product outgrows 32 bits at slow rates).
        const int64_t period = (static_cast<int64_t>(_tempo_ticks) * _tempo_units + _fticks) / _ppqn_out;
        // Judged by time, not by ticks at the current estimate: a wrong
        // estimate would make every period look like a dropout.
        if (period > _units_per_beat(kMinTempo) / _ppqn_in) {
            // A dropout (slower than the slowest tempo): this period says
            // nothing about the tempo. Learn it again from the next one.
            _relock = true;
        }
        else {
            const int64_t measured = period * _ppqn_in;
            if (_relock || measured * kTempoJump < _tempo_units || measured > _tempo_units * kTempoJump) {
                // First period after a start or a dropout, or a jump of
                // more than kTempoJump times (a real change, or a burst of
                // pulses): take it as is.
                _tempo_units = _clamp_tempo_units(measured);
                _relock = false;
            }
            else {
                // Smoothed: the period error, not scaled up to a beat,
                // so the tempo settles over about one beat.
                _tempo_units = _clamp_tempo_units(static_cast<int64_t>(_tempo_units) + period - _tempo_units / _ppqn_in);
            }
        }
        _tempo_ticks = 0;
        _fticks = 0;
    }
    //Regular mode. We generate internal ticks.
    else {
        nticks = (_fticks + _tr_time) / _tempo_units;
        _fticks += _tr_time - nticks * _tempo_units;
        if (_external_clock) {
            _tempo_ticks += nticks;
            // If there are more internal ticks per external tick than
            // expected, we set _hold to true effectively stopping advancing timeline
            // until next external tick
            if (_tempo_ticks >= _ticks_per_clock - 1) {
                nticks = _ticks_per_clock - 1 - (_ticks - _ticks_at_last_clock);
                if (nticks < 0) nticks = 0;
                _hold = true;
            }
        }
    }

    // Accumulate ticks
    _ticks += nticks;

    // Advance timeline
    _emit(nticks, on_external_tick);
}
