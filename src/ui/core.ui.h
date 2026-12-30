#pragma once

#include <daisy_seed.h>
#include <functional>
#include <cstring>
#include <bitset>
#include <array>

#include "common.h"
#include "color.h"
#include "core.midi.h"
#include "hw/hardware.h"
#include "core/core.h"
#include "memory/storage.h"
#include "nocopy.h"
#include "hold.h"
#include "mvalue.h"
#include "direction.pickup.h"
#include "speed.map.h"
#include "calibrator.h"
#include "time.iterval.h"
#include "led.ring.h"

namespace spotykach { 

static constexpr std::array<float, 7> kSpeedSteps = { 
    .125f,          // -24
    .25f,           // -12
    .33371f,        // -7
    .5f,            // 0
    .5830516667f,   // 7 
    .666666667f,    // 12
    1.f             // 24
};

class CoreUI {
public:
    CoreUI(Hardware&, Core&, Settings&, Storage&);
    ~CoreUI() = default;

    void init();
    void process();

    void tick();
    void process_gate_in();
    void read_cv();
    void set_lfo(const float a, const float b)  
    {
        _lfo_a = a;
        _lfo_b = b;
    }

    void render_leds();
    
    void calibrate(const bool recalibrate);

    CoreMIDI& midi() { return _midi; }

    // USB transfer mode ////////////////////
    void set_transfer(const bool is_active);
    void set_transfer_progress(const bool is_busy, const float progress)
    {
        _transfer_busy = is_busy;
        _transfer_progress = progress;
    }
    /* Reads the pads, returns true if exit was requested on the device */
    bool process_transfer();

private:
    NOCOPY(CoreUI)

    enum class State: uint8_t {
        launching,
        init_values,
        ready
    };

    void _init_values();

    PitchTarget _pitch_target(const Deck::Ref);
    void _process_ui_queue();
    void _process_switches();
    
    void _process_gate_out(const Deck::Ref);

    void _on_pad_touch(Hardware::Pad pad);
    void _on_pad_release(Hardware::Pad pad);
    void _on_play_touch(const Deck::Ref, const bool reverse);
    void _on_alt_touch();

    void _process_clock_out();
    void _on_quarter(const bool /*is key quarter*/);
    void _set_tempo_by_size(const Deck::Ref, const float fraction);

    void _toggle_play(const Deck::Ref, const bool reverse);
    void _toggle_record(const Deck::Ref, const Deck::Source );
    void _trigger(const Deck::Ref, const float speed, const bool discont = false);
    void _on_midi_note_on(const Deck::Ref, const uint8_t num);
    void _on_midi_cc(const Deck::Ref, const CC, const float);
    void _on_midi_play(const Deck::Ref, const bool reverse);
    void _on_midi_rec(const Deck::Ref, const bool internal);

    // LEDs ...............................................
    void _draw_leds();
    void _draw_launching();
    void _draw_transfer();

    void _draw_fx(const Deck::Ref);
    void _draw_play(const Deck::Ref, const bool blink);
    void _draw_alt(const Deck::Ref);

    std::array<DirectionPickup, Deck::Count> _direction_pickup;
    std::array<uint32_t, Deck::Count> _opposite_start{};
    std::bitset<Deck::Count> _opposite_lit;

    void _draw_ring(const Deck::Ref);
    void _show_pitch(const Deck::Ref);
    void _show_filter(const Deck::Ref);
    void _show_slots(const Deck::Ref);
    void _show_key_intervals();
    void _show_size_quarters(const Deck::Ref, const uint32_t color);
    void _show_start_offset_interval(const Deck::Ref, const uint32_t color);
    void _show_error(const Deck::Ref);
    
    void _show_empty(const Deck::Ref);
    void _show_gate_in(const Deck::Ref);

    void _breathe_led();

    uint32_t _clock_color;
    uint32_t _clock_src_color;
    void _make_clock_color();

    struct LED {
        public: 
        void init(int id)
        {
            _id = (Hardware::LedId)id;
        }

        void on(const uint32_t color, const float bright = 1.f) 
        {
            _bright = bright;
            _color = color;
        }

        void off() {
            _bright = 0;
            _color = 0;
        }

        void set(Hardware& hw)
        {
            hw.leds.Set(_id, _color, _bright);
        }

        private:
        Hardware::LedId _id;
        float _bright;
        uint32_t _color;
    };
    std::array<LED, Hardware::LED_LAST> _led;

    //////////////////////////////////////////////////

    enum class ValueDisplay: uint8_t {
        Always,
        OnMove,
        OnMoveDiffOnly
    };
    void _show_value(
        MValue&, 
        LEDRing&,
        const uint32_t default_color = 0xffffff, 
        const ValueDisplay display = ValueDisplay::OnMove);
    bool _is_changing(const MValue&) const;
    void _reset_changing_value_id();

    Hardware& _hw;
    Core& _core;
    CoreMIDI _midi;
    Settings& _settings;
    Storage& _storage;
    Calibrator _calibrator;
    
    daisy::UiEventQueue _ui_queue;
    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> _pot_monitor;
    std::bitset<Hardware::CTRL_LAST> _init;

    std::array<int, Deck::Count> _changing_value_id;

    std::array<Hold<1500/*ms*/>, Deck::Count> _hold_clear;
    Hold<100/*ms*/> _tap_hold;

    std::array<MValue, Deck::Count> _flux_intens;
    std::array<MValue, Deck::Count>_flux_fb;
    std::array<MValue, Deck::Count> _flux_mix;

    std::array<MValue, Deck::Count> _grit_intens;
    std::array<MValue, Deck::Count> _grit_char;
    std::array<MValue, Deck::Count> _grit_mix;
    
    std::array<float, Deck::Count> _pitch_knob_val;
    std::array<MValue, Deck::Count> _speed;
    std::array<MValue, Deck::Count> _mix;
    std::array<MValue, Deck::Count> _feedback;
    std::array<MValue, Deck::Count> _pos;
    std::array<MValue, Deck::Count> _pos_offset;
    std::array<MValue, Deck::Count> _size;
    std::array<MValue, Deck::Count> _env;
    std::array<MValue, Deck::Count> _env_size;
    std::array<MValue, Deck::Count> _win;
    std::array<MValue, Deck::Count> _size_quarters;
    std::array<MValue, Deck::Count> _mod_speed;
    std::array<MValue, Deck::Count> _mod_amp;
    MValue _mod_chance; // Deck A, square and random

    MValue _click_mix;
    MValue _tempo;
    MValue _key_interval;

    MValue _pan_speed;
    MValue _pan_range;

    std::array<LEDRing, Deck::Count> _ring;

    float _led_breathe_phase;
    float _led_breathe_brightness;

    volatile bool  _is_transfer { false };
    volatile bool  _transfer_busy { false };
    volatile float _transfer_progress { 0.f };
    bool           _transfer_exit { false };
    bool _blink_led_on;

    float _lfo_a;
    float _lfo_b;
    std::array<float, Deck::Count> _speed_mult;

    daisy::StopwatchTimer _blink_timer;
    daisy::StopwatchTimer _arm_blink_timer;
    daisy::StopwatchTimer _clock_switch_timer;

    std::array<daisy::StopwatchTimer, Deck::Count> _gate_out_timer;
    std::array<bool, Deck::Count> _gate_out_high;
    std::array<int8_t, Deck::Count> _alt_blink_count;
    std::array<int8_t, Deck::Count> _gate_in_led_cnt;

    bool _show_rec_a;
    bool _show_rec_b;

    std::bitset<2> _gate_in;
    TimeInterval<8/*ms*/> _gate_a_latency;
    TimeInterval<8/*ms*/> _gate_b_latency;

    SpeedMap<60> _speed_map;

    TimeInterval<1000/*ms*/> _value_display_timeout;

    enum Touched: uint8_t {
        Spot,
        Alt,
        FluxA,
        GritA,
        FluxB,
        GritB,
        TouchedOptions
    };
    std::bitset<TouchedOptions> _touched;
    std::bitset<Deck::Ref::Count> _pitch_quantized;

    std::array<Deck::Direction, Deck::Ref::Count> _ply_cue;
    std::array<Deck::Source, Deck::Ref::Count> _rec_cue;
    
    State _state;
    bool _show_key_quarter;
    bool _clock_led_on;
    bool _clock_source_changed;
    bool _tap_was_tapped;
    bool _is_playing;
};

};
