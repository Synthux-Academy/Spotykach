#include <cassert>
#include <cmath>
#include <cstdio>
#include "core/skip.write.head.h"

using namespace spotykach;

static void forward(float inc, int read, int write, size_t expected) {
    Phasor rh(read), ph(read);
    size_t size = 4800;
    SkipRequest r{};
    r.ph = &ph;
    r.rh = &rh;
    r.ws = &size;
    r.ll = r.rs = 48000;
    r.inc = inc;
    r.wh = write;
    skip_write_head(r);
    assert(size == expected);
    assert(rh == Phasor(read) && ph == Phasor(read));
}

int main() {
    forward(1.f, 0, 0, 4800);
    forward(1.f, 48100, 50, 4800);
    forward(std::nextafter(1.f, 0.f), 24000, 0, kDefaultWindowSize);
    forward(std::nextafter(1.f, 2.f), 24000, 0, kDefaultWindowSize);
    forward(2.f, 47000, 1000, 2000);
    forward(.5f, 500, 47500, 2000);
    puts("Overdub forward tests passed");
}
