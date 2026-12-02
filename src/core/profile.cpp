#include "profile.h"

#if PROFILE

#include <cstring>
#include "daisy_seed.h"
#include "common.h"

using namespace spotykach;

volatile uint32_t* const Profiler::_cyccnt = &DWT->CYCCNT;
uint32_t Profiler::_overhead = 0;
uint32_t Profiler::_nested_cost = 0;
uint32_t Profiler::_samples = 0;
ProfStat Profiler::_stats[static_cast<uint8_t>(ProfSlot::count) + 1];

static const char* kNames[] = {
    "block", "ui", "core", "generator", "vox", "window", "fx", "deck in"
};

// Which slot each one is measured inside: its probes' cost is taken off the parent.
static constexpr int8_t kNone = -1;
static constexpr int8_t kParent[] = {
    kNone,                                  // block
    static_cast<int8_t>(ProfSlot::block),   // ui
    static_cast<int8_t>(ProfSlot::block),   // core
    static_cast<int8_t>(ProfSlot::core),    // generator
    static_cast<int8_t>(ProfSlot::generator), // vox
    static_cast<int8_t>(ProfSlot::vox),     // window
    static_cast<int8_t>(ProfSlot::core),    // fx
    static_cast<int8_t>(ProfSlot::core),    // deck in
};

void Profiler::init()
{
    // The DWT cycle counter is enabled in AppImpl::Init. Measure an empty probe.
    uint32_t best = UINT32_MAX;
    for (int i = 0; i < 64; i++) {
        auto start = now();
        auto c = now() - start;
        if (c < best) best = c;
    }
    _overhead = best;

    // A whole probe (both reads and the bookkeeping), timed from outside
    best = UINT32_MAX;
    for (int i = 0; i < 64; i++) {
        auto start = now();
        PROF_BEGIN(calibration);
        PROF_END(calibration);
        auto c = now() - start - _overhead;
        if (c < best) best = c;
    }
    _nested_cost = best;
    std::memset(_stats, 0, sizeof(_stats));
    _samples = 0;
}

// From the main loop. Copies and clears the counters with interrupts off.
void Profiler::report()
{
    ProfStat stats[static_cast<uint8_t>(ProfSlot::count) + 1];
    uint32_t samples;
    __disable_irq();
    std::memcpy(stats, _stats, sizeof(stats));
    samples = _samples;
    std::memset(_stats, 0, sizeof(_stats));
    _samples = 0;
    __enable_irq();

    if (samples == 0) return;

    // Every slot contains the probes of the slots inside it: take them off
    // all the way up. (The longest call, max, still includes them.)
    for (uint8_t i = 0; i < static_cast<uint8_t>(ProfSlot::count); i++) {
        auto probes = static_cast<uint64_t>(stats[i].calls) * _nested_cost;
        for (auto p = kParent[i]; p != kNone; p = kParent[p]) {
            auto& ps = stats[p];
            ps.cycles = ps.cycles > probes ? ps.cycles - probes : 0;
        }
    }

    using Log = infrasonic::Log;
    const float cycles_per_sample_full = static_cast<float>(SystemCoreClock) / 48000.f;
    Log::PrintLine("probe %d cycles, taken off its parents", static_cast<int>(_nested_cost));
    Log::PrintLine("slot          cyc/call  calls/smp  cyc/smp   cpu%%   max");
    for (uint8_t i = 0; i < static_cast<uint8_t>(ProfSlot::count); i++) {
        auto& s = stats[i];
        if (s.calls == 0) continue;
        auto per_call = static_cast<float>(s.cycles) / s.calls;
        auto calls = static_cast<float>(s.calls) / samples;
        auto per_sample = static_cast<float>(s.cycles) / samples;
        auto cpu = 100.f * per_sample / cycles_per_sample_full;
        Log::PrintLine("%-12s %9d %10d.%02d %8d %4d.%d %7d",
            kNames[i],
            static_cast<int>(per_call),
            static_cast<int>(calls), static_cast<int>(calls * 100) % 100,
            static_cast<int>(per_sample),
            static_cast<int>(cpu), static_cast<int>(cpu * 10) % 10,
            static_cast<int>(s.max));
    }
}

#endif
