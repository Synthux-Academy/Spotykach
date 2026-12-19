#include <cassert>
#include <cstdlib>
#include <cstdio>
#include "core/window.h"

using namespace spotykach;

static void reverse(Window::Position pos, int start, float inc, int duration) {
    static Buffer::Frame frames[48000];
    Buffer buffer;
    buffer.init(frames, 48000);
    buffer.clear();
    buffer.set_rec_size(48000);
    buffer.set_recording(true);
    assert(buffer.is_overdubbing());

    Window window;
    Window::Params p{};
    p.size = 2880;
    p.loop_start = start;
    p.loop_length = 12000;
    p.start = Phasor(2880);
    p.increment = inc;
    p.pos = pos;
    p.pan = .5f;
    window.activate(p);
    window.set_is_first(false);
    window.set_reverse(true);
    for (int i = 0; i < duration; ++i) {
        assert(window.is_active());
        float l, r;
        window.process(&buffer, l, r);
        // Buffer reports the next frame used for interpolation.
        auto expected = size_t(start + 2880 - i * inc);
        auto actual = buffer.read_head() - 1;
        if (actual != expected) {
            fprintf(stderr, "Sample %d: expected frame %zu, got %zu\n", i, expected, actual);
            std::abort();
        }
        buffer.write(0, 0);
    }
    assert(!window.is_active());
}

int main() {
    reverse(Window::Position::relative, 1000, 1.f, 1940);
    reverse(Window::Position::relative, 1000, .5f, 2586);
    reverse(Window::Position::relative, 5000, 1.f, 2880);
    reverse(Window::Position::absolute, 1000, 1.f, 1940);
    puts("Overdub reverse tests passed");
}
