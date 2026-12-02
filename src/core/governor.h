#pragma once

#include <stdint.h>

namespace spotykach {

/**
 * Keeps the audio callback within its time by limiting grains.
 *
 * The callback reports its own load after every block (time taken / time
 * available, see AppImpl::ProcessAudio). Voices in Spread mode read the
 * decisions while rendering the next block, in the same interrupt, so no
 * synchronisation is needed.
 *
 * - Above kStopNewAbove, voices start no new grains until the load is back
 *   under kAllowNewBelow. Grains already playing go on.
 * - Above kShedAbove, grains already playing got more expensive at once
 *   (pitching up does that), which stopping new grains can't fix. Every voice
 *   starts the fade-out of its oldest steady grain, at most once per
 *   kShedInterval.
 * - A voice always keeps one grain: it never fades its last one, and while it
 *   has none it may start one under load (see Vox::_seed, Vox::_shed_oldest).
 */
class Governor {
public:
    // The longest block runs ~15 points above the average (measured, Drift on
    // both decks), so at these limits it stays under ~90 % of the deadline.
    static constexpr float kStopNewAbove = .75f;
    static constexpr float kAllowNewBelow = .65f;
    static constexpr float kShedAbove = .90f;
    static constexpr int32_t kShedInterval = 480; // 10ms @ 48K, in samples

    void report(const float load, const int32_t block_size)
    {
        _load = load;
        if (load > _peak_load) _peak_load = load;

        if (_allows_new) {
            if (load > kStopNewAbove) _allows_new = false;
        }
        else if (load < kAllowNewBelow) {
            _allows_new = true;
        }

        if (_shed_wait > 0) _shed_wait -= block_size;
        if (load > kShedAbove && _shed_wait <= 0) {
            _shed_epoch ++;
            _shed_wait = kShedInterval;
        }
    }

    bool allows_new() const { return _allows_new; }

    /* Incremented on every emergency fade request. A voice that sees a new value fades a grain. */
    uint32_t shed_epoch() const { return _shed_epoch; }

    float load() const { return _load; }

    /* The highest load since the last call, for the log. */
    float read_reset_peak_load()
    {
        auto peak = _peak_load;
        _peak_load = 0.f;
        return peak;
    }

private:
    float _load = 0.f;
    float _peak_load = 0.f;
    int32_t _shed_wait = 0;
    uint32_t _shed_epoch = 0;
    bool _allows_new = true;
};

/* A plain global, not a function-local static: it's read per sample. */
inline Governor governor;

};
