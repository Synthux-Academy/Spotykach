#pragma once

/**
 * Cycle-count profiler for the audio path (`make DEBUG=1 PROFILE=1`).
 *
 * PROF_BEGIN(slot) / PROF_END(slot) around a part of the audio path; they can
 * nest. Once a second the log prints, per slot: cycles per call, calls per
 * sample, cycles per sample, CPU share (10,000 cycles per sample = 100 % at
 * 480 MHz / 48 kHz) and the longest call. The probe's own cost is measured at
 * start-up and subtracted. The `window` row's calls per sample is the number
 * of grains actually playing.
 *
 * Without PROFILE the macros compile to nothing.
 */

#include <stdint.h>

#ifndef PROFILE
#define PROFILE 0
#endif

namespace spotykach {

enum class ProfSlot: uint8_t {
    block,      // the whole audio callback
    ui,         // controls, ui tick, CV
    core,       // Core::process
    generator,  // Generator::process, both decks
    vox,        // Vox::process, all voices
    window,     // Window::process, all grains
    fx,         // Fx::process, both decks
    deck_in,    // Deck::process_in, both decks
    count,
    calibration = count // a spare slot, for measuring the probe at start-up
};

#if PROFILE

struct ProfStat {
    uint64_t cycles;
    uint32_t calls;
    uint32_t max;
};

class Profiler {
public:
    static void init();
    static void report();

    static inline uint32_t now() { return *_cyccnt; }

    static inline void add(const ProfSlot slot, const uint32_t start)
    {
        auto c = now() - start;
        c = c > _overhead ? c - _overhead : 0;
        auto& s = _stats[static_cast<uint8_t>(slot)];
        s.cycles += c;
        s.calls ++;
        if (c > s.max) s.max = c;
    }

    static void count_samples(const uint32_t n) { _samples += n; }

private:
    static volatile uint32_t* const _cyccnt;
    static uint32_t _overhead;      // of reading the counter twice, subtracted per call
    static uint32_t _nested_cost;   // of a whole probe, as its parent sees it
    static uint32_t _samples;
    static ProfStat _stats[static_cast<uint8_t>(ProfSlot::count) + 1];
};

#define PROF_BEGIN(slot) const uint32_t _prof_##slot = ::spotykach::Profiler::now()
#define PROF_END(slot) ::spotykach::Profiler::add(::spotykach::ProfSlot::slot, _prof_##slot)

#else

#define PROF_BEGIN(slot)
#define PROF_END(slot)

#endif

};
