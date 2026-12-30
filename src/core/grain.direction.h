#pragma once

#include <atomic>
#include <cstdint>
#include <random>

namespace spotykach {

// One RNG per deck, audio thread only.
class GrainDirection {
public:
    void seed(const uint8_t deck) { _random.seed(12347u + 7919u * deck); }

    void set_knob(float value) {
        if (value <= .02f) value = 0.f;
        else if (value >= .98f) value = 1.f;
        else if (value >= .48f && value <= .52f) value = .5f;
        _follow.store(value, std::memory_order_relaxed);
    }

    float follow() const { return _follow.load(std::memory_order_relaxed); }

    bool choose(const bool reverse) {
        auto p = follow();
        if (p == 1.f) return reverse;
        if (p == 0.f || _random() > p * _random.max()) {
            _opposite.store(true, std::memory_order_relaxed);
            return !reverse;
        }
        return reverse;
    }

    bool take_opposite() { return _opposite.exchange(false, std::memory_order_relaxed); }

private:
    std::minstd_rand _random;
    std::atomic<float> _follow{1.f};
    std::atomic<bool> _opposite{false};
};

}
