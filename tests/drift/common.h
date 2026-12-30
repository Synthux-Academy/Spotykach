#pragma once

namespace infrasonic {
inline float map(float x, float lo, float hi, float a, float b) {
    return (x - lo) * (b - a) / (hi - lo) + a;
}
}
