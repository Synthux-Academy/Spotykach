// Copyright 2026 bleeptools
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// Clock multiplier with external sync. Emits `ppqn_out` ticks per beat, either
// from its own tempo or locked to an external clock of `ppqn_in` pulses per
// beat (e.g. 24 PPQN MIDI clock → 96 PPQN).
//
// Time is counted in abstract units: `init()` takes the interval between
// `tick(false)` calls and the units per second. Embedded builds call it from
// a timer interrupt in µs (the default); the AU calls it once per sample in
// 1/16-sample units. The arithmetic is integer only, so every platform
// produces the same ticks for the same input.
//
// No heap, locks or virtuals: safe to call from an interrupt or the audio
// thread. Not thread-safe: call every method from the same thread.

#pragma once

#include <cstdint>

namespace bleeptools {

class SynClock {
public:
    // Called for every output tick. `aligned`: the tick lands on an external
    // clock pulse, or is the downbeat that starts playback (see run()).
    using TickCallback = void (*)(void* context, bool aligned);

    SynClock();

    // `update_interval`: time between tick(false) calls; `units_per_second`:
    // the rate of that time unit (1'000'000 = µs). Keeps `ppqn_in` if
    // `ppqn_out` is a multiple of it, else falls back to ppqn_in = ppqn_out.
    void init(uint32_t update_interval, uint32_t ppqn_out, uint32_t units_per_second = 1000000);

    uint32_t ppqn_in() const { return static_cast<uint32_t>(_ppqn_in); }
    uint32_t ppqn_out() const { return static_cast<uint32_t>(_ppqn_out); }

    // Must divide ppqn_out (0 and other values are ignored).
    void set_ppqn_in(uint32_t value);

    /*
    Call with `external = false` every update interval (timer interrupt or
    audio sample), and with `external = true` on every external clock pulse.
    External pulses are ignored while the internal clock is selected.
    */
    void tick(bool external) {
        if (external) {
            if (_external_clock) _external_clock_tick();
        }
        else if (_is_running) {
            _emit_ticks();
        }
    }

    void set_on_tick(TickCallback on_tick, void* context) {
        _on_tick = on_tick;
        _context = context;
    }

    // BPM: the set tempo (internal clock) or the tracked one (external).
    float tempo() const { return static_cast<float>(60.0 * _units_per_second / _tempo_units); }

    /*
    Sets the internal clock's tempo in BPM. While syncing to an external
    clock it's only stored, for when the internal clock is selected again.
    */
    void set_tempo(float bpm);

    /*
    Starts from tick 0. The first callback is the downbeat (aligned): with
    the internal clock on the next tick(false), with an external clock on
    the next external pulse.
    */
    void run();

    // Like run() but keeps the tick count (MIDI Continue).
    void resume();

    void stop();

    void reset();

    bool is_running() const { return _is_running; }
    bool is_about_to_run() const { return _is_about_to_run; }

    // Switching while active keeps playing: to external it waits for the
    // next pulse (like run()), to internal it continues at the set tempo.
    void set_external_clock(bool on);
    bool external_clock() const { return _external_clock; }

private:
    /*
    External clock received. Starts playback on the first pulse after
    run() / resume(), then re-syncs on every pulse.
    */
    void _external_clock_tick();

    /*
    See cpp file for details
    */
    void _emit_ticks(bool on_external_tick = false);

    // Forgets the measurement since the last pulse (after a start, a mode
    // switch or a dropout).
    void _restart_sync();

    int32_t _units_per_beat(float bpm) const;
    int32_t _clamp_tempo_units(int64_t units) const;

    void _emit(int32_t count, bool last_aligned) {
        if (_on_tick == nullptr) return;
        for (int32_t i = 0; i < count - 1; ++i) _on_tick(_context, false);
        if (count > 0) _on_tick(_context, last_aligned);
    }

    TickCallback _on_tick;
    void* _context;

    static constexpr int32_t kOverflowThresh = 1073741823; // INT32_MAX / 2
    // Tempo range the tracked tempo is clamped to (BPM).
    static constexpr float kMinTempo = 10.f;
    static constexpr float kMaxTempo = 1000.f;
    // A pulse period that implies a tempo this many times off the estimate
    // is taken as is instead of smoothed (a real jump, or a burst of
    // pulses). Wide enough for buffer-quantised pulses (about ±50%).
    static constexpr int64_t kTempoJump = 3;

    float _manual_tempo;

    int32_t _units_per_second;
    int32_t _ppqn_in;
    int32_t _ppqn_out;
    int32_t _tr_time;
    int32_t _ticks_per_clock;
    int32_t _ticks;
    int32_t _fticks;
    int32_t _ticks_at_last_clock;
    int32_t _tempo_ticks;
    int32_t _tempo_units;
    bool _hold;
    bool _relock;
    bool _kick_pending;
    bool _is_running;
    bool _is_about_to_run;
    bool _external_clock;
};

}
