// Host stand-in for src/common.h: only what the grain engine uses.
#pragma once
#include <algorithm>
#include <cmath>

namespace infrasonic {
template <typename T>
inline T map(const T& x, const T& in_min, const T& in_max, const T& out_min, const T& out_max)
{
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
}
