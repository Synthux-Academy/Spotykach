#pragma once

#include <string.h>
#include <stdint.h>
#include <bitset>
#include <array>

namespace spotykach {

class Config
{
public:
    enum CueSizeMode: uint8_t {
        ignore  = 0,
        snap    = 1,
        free    = 2
    };

    struct Values {
        std::array<uint8_t, 2> midi_channel = { 0, 1 }; // Actual 1 , 2
        std::bitset<2> midi_play_stop = 0;
        std::bitset<2> is_slice_mono = { 0 };
        // 0: recording waits for the detector to hear the input, 1: starts right away
        std::bitset<2> is_rec_immediate = { 0 };
        std::array<uint8_t, 2> cue_size_mode = { ignore, ignore };
        std::array<float, 2> grit_mix = { .3f, .3f };
        bool is_preload_on = true;
    };

    uint8_t midi_channel(const uint8_t idx) const { return _vals.midi_channel[idx]; }
    uint8_t midi_play_stop(const uint8_t idx) const { return _vals.midi_play_stop[idx]; }
    bool is_preload_on() const { return _vals.is_preload_on; }
    bool is_slice_mono(const int idx) const { return _vals.is_slice_mono.test(idx); }
    bool is_rec_immediate(const int idx) const { return _vals.is_rec_immediate.test(idx); }
    CueSizeMode cue_size_mode(const int idx) const { return static_cast<CueSizeMode>(_vals.cue_size_mode[idx]); }
    float grit_mix(const uint8_t idx) const { return _vals.grit_mix[idx]; }

    bool is_loaded() const { return _is_loaded; }

    void fill(const uint8_t* data, const size_t size);

    static Config& dynamic()
    {
        static Config instance;
        return instance;
    }
    Config(Config const&)           = delete;
    void operator=(Config const&)   = delete;

private:
    Config() {}
    Values _vals;
    bool _is_loaded;
};


// STATIC CONFIG ///////////////////////////////////////////////
// Firmware .....................................
// MAJOR.MINOR.PATCH, update together with the release tag (v1.3.1 <-> "1.3.1")
static constexpr const char* kFirmwareVersion = "1.4.2";

// Clock ........................................
static constexpr uint8_t kPPQNIntern = 48;

// Buffer
static constexpr size_t kRecordFade = 192; // 4ms

// Grain ........................................
static constexpr size_t kWindowSlope = 960; //20ms @ 48K 1x
static constexpr size_t kMinimumWindowSize = 2 * kWindowSlope; //40ms @ 48k 1x
static constexpr size_t kDefaultWindowSize = 2880; //60ms @ 48k 1x

// Grains (windows) one voice plays at most in Spread mode (Drift). A window
// spawns every ~5% of its size + 96 samples, so ~12 (shortest windows) to ~18
// (longest) overlap when nothing limits them. The governor (governor.h) thins
// them when the CPU can't keep up. Was 6.
#ifndef SPREAD_MAX_WINDOWS
#define SPREAD_MAX_WINDOWS 16
#endif
static constexpr uint8_t kSpreadMaxWindows = SPREAD_MAX_WINDOWS;

// Grains at random positions add up roughly as the square root of their
// number. Spread mode scaled its 6 grains by 0.5; past 6 the gain follows the
// number of active grains, smoothed (Vox::process), to keep that level.
constexpr float sqrt_newton(const float x, const float guess = 1.f, const int n = 0) {
    return n == 24 ? guess : sqrt_newton(x, .5f * (guess + x / guess), n + 1);
}
constexpr float spread_gain(const int grains) {
    return grains <= 6 ? .5f : .5f * sqrt_newton(6.f / grains);
}
static constexpr float kSpreadGainSmooth = 0.002083333f; // ~10ms @ 48K
struct SpreadGains {
    float v[kSpreadMaxWindows + 1];
    constexpr SpreadGains(): v {} {
        for (int i = 0; i <= kSpreadMaxWindows; i++) v[i] = spread_gain(i);
    }
};
static constexpr SpreadGains kSpreadGains {};

// Slice ........................................
static constexpr size_t kSliceSlope = 192; //4ms
static constexpr size_t kSliceMinSize = 2 * kSliceSlope + 960; //+20ms sustain @ 48K 1x
static constexpr uint8_t kStartOffsetMaxInterval = 8;

// LFO ..........................................
static constexpr float kLFOFreqMin = .01f;
static constexpr float kLFOFreqRange = 11.99f;

// Overdub ......................................
static constexpr float kDefaultFeedback = 0.95f; //-3db at -60...0dB scale

// Cue points ...................................
static constexpr uint16_t kMaxSlicePointCount = 256;
// One entry is reserved for the end slice appended after loading.
static constexpr uint16_t kMaxFileCuePoints = kMaxSlicePointCount - 1;
// Points closer than this to the previous one (or to the end) are dropped.
static constexpr size_t kMinCuePointDistance = 48; // 1ms @ 48K

// MIDI ..........................................
enum CC: uint8_t {
    CrossFade   = 3,
    RecExt      = 14,
    RecInt      = 15,
    Start       = 20,
    Offset      = 21,
    Size        = 22,
    Env         = 23,
    Pitch       = 24,
    IOMix       = 25,
    DeckFB      = 26,
    EnvSize     = 27,
    WinSize     = 28,
    Fwd         = 85,
    Rev         = 86,
    ModCycle    = 89,
    ModGlow     = 90,
    GritOn      = 102,
    GritIntens  = 103,
    GritMix     = 104,
    FluxOn      = 105,
    FluxIntes   = 106,
    FluxFB      = 107,
    FluxMix     = 108,
    GritChar    = 109
};

};
