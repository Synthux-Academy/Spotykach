// Copyright 2026 bleeptools
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------

#pragma once

#include <algorithm>
#include <stdint.h>
#include "nocopy.h"

namespace bleeptools {

// Rising half of a Hann window (sin^2), as a table with linear interpolation.
// point() is inline and win() returns a plain static member: both are called
// per grain per sample, an out-of-line call or a function-local static guard
// there is measurable.
class Hann {
public:
    static constexpr uint32_t kCurveSize = 192;

    static Hann& win() { return _instance; }

    float point(const float norm_pos) const {
        auto pos = (kCurveSize - 1) * norm_pos;
        auto int_pos = static_cast<uint32_t>(pos);
        auto frac = pos - static_cast<float>(int_pos);
        auto n_pos = int_pos + 1;
        if (n_pos >= kCurveSize) n_pos = kCurveSize - 1;
        auto v = _curve[int_pos];
        auto n = _curve[n_pos];
        return std::clamp(v + frac * (n - v), 0.f, 1.f);
    }

private:
    Hann();

    static Hann _instance;
    static float _curve[kCurveSize];
};

};
