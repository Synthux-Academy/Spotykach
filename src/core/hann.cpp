#include "hann.h"
#include <cmath>

using namespace bleeptools;

float Hann::_curve[Hann::kCurveSize];
Hann Hann::_instance;

Hann::Hann() {
  static float PI2 = 3.1415927410125732421875f * .5f;
  for (uint32_t i = 0; i < kCurveSize; i++) {
    auto sin = std::sin(PI2 * static_cast<float>(i) / static_cast<float>(kCurveSize - 1));
    _curve[i] = std::clamp(sin * sin, 0.f, 1.f);
  }
}
