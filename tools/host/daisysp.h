// Host stand-in for DaisySP: only what the grain engine uses.
#pragma once
#include <cmath>
namespace daisysp {
inline float pow10f(float f) { return std::exp(2.302585092994046f * f); }
}
