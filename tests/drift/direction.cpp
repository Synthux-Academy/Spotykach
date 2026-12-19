#include <cassert>
#include <cstdio>
#include <type_traits>
#include "core/vox.h"
#include "ui/mvalue.h"
#include "ui/direction.pickup.h"

using namespace spotykach;

// v1.4.2 passes the playback increment at trigger time.
template<class Voice>
static void trigger(Voice& voice) {
    if constexpr (std::is_invocable_v<decltype(&Voice::trigger), Voice&, float>) voice.trigger(1.f);
    else voice.trigger();
}

struct Heads {
    int first;
    int last;
};

static Heads render(Vox& voice, Buffer& buffer) {
    float l, r;
    voice.process(l, r);
    // playhead() reports the first window, read_head() follows the last read.
    return {int(voice.playhead()), int(buffer.read_head()) - 1};
}

static void check_cloud(bool reverse) {
    static Buffer::Frame frames[48000];
    static Buffer buffer;
    buffer.init(frames, 48000);
    buffer.clear();
    buffer.set_rec_size(48000);
    GrainDirection direction;
    Vox voice;
    voice.init(&buffer, 0, direction);
    voice.set_mode(Vox::Mode::Spread);
    voice.set_size(48000);
    voice.set_full_size(48000);
    voice.set_win_size(0);
    voice.set_is_wide(false);
    voice.set_spread(0);
    voice.set_start(10000);
    voice.set_shape(0);
    voice.set_reverse(reverse);
    trigger(voice);
    auto heads = render(voice, buffer);
    assert(!direction.take_opposite());
    const int sign = reverse ? -1 : 1;
    const int first = heads.first;

    direction.set_knob(0);
    for (int i = 1; i < 500 && heads.first == heads.last; ++i) {
        heads = render(voice, buffer);
        assert(heads.first == first + i * sign);
    }
    assert(heads.first != heads.last && direction.take_opposite());
    assert(!direction.take_opposite());

    auto advance = [&](int a, int b) {
        auto next = render(voice, buffer);
        assert(next.first == heads.first + a && next.last == heads.last + b);
        heads = next;
    };
    advance(sign, -sign);
    voice.set_reverse(!reverse);
    advance(sign, -sign);
    advance(-sign, sign);
    voice.set_mode(Vox::Mode::Linear);
    advance(-sign, sign);
    advance(-sign, -sign);
}

static void check_pickup() {
    DirectionPickup a, b;
    a.update(true, .5f, 1.f);
    b.update(true, .8f, .3f);
    assert(!a.move(.51f, 1.f) && !a.move(.97f, 1.f));
    assert(a.move(.98f, 1.f) && a.move(.35f, 1.f));
    assert(!b.is_tracking() && !b.move(.4f, .3f));
    assert(b.move(.24f, .3f));
    a.update(false, .35f, .35f);
    a.update(true, .1f, .35f);
    assert(!a.move(.12f, .35f));
    assert(a.move(.41f, .35f));
    a.update(false, .41f, .41f);
    a.update(true, .41f, .41f);
    assert(a.move(.6f, .41f));
    b.update(false, .6f, 0.f);
    b.update(true, .6f, 0.f);
    assert(!b.move(.03f, 0.f) && b.move(.02f, 0.f));
}

static void check_routing() {
    for (bool armed: {false, true}) {
        for (bool recording: {false, true}) {
            for (bool overdub: {false, true}) {
                assert(pitch_target(false, true, armed, recording, overdub) == PitchTarget::Pitch);
                assert(pitch_target(true, false, armed, recording, overdub) == PitchTarget::Blocked);
                auto allowed = overdub || (!armed && !recording);
                assert(pitch_target(true, true, armed, recording, overdub)
                    == (allowed ? PitchTarget::Direction : PitchTarget::Blocked));
            }
        }
    }
}

int main() {
    check_routing();
    check_pickup();
    GrainDirection a, b;
    a.seed(0);
    b.seed(1);
    for (float knob : {0.f, .01f, .25f, .49f, .51f, .75f, .99f, 1.f}) {
        a.set_knob(knob);
        const float expected = knob < .02f ? 0.f : knob > .98f ? 1.f :
                               std::abs(knob - .5f) < .02f ? .5f : knob;
        assert(a.follow() == expected && b.follow() == 1.f);
        for (bool reverse : {false, true}) {
            int matches = 0;
            for (int i = 0; i < 100000; ++i) {
                const bool same = a.choose(reverse) == reverse;
                matches += same;
                assert(a.take_opposite() == !same);
            }
            assert(std::abs(matches - expected * 100000) < 1000);
            if (expected == 0 || expected == 1) assert(matches == expected * 100000);
        }
    }
    a.seed(0);
    a.set_knob(.5f);
    b.set_knob(.5f);
    int different = 0;
    for (int i = 0; i < 1000; ++i) different += a.choose(false) != b.choose(false);
    assert(different > 400 && different < 600);
    check_cloud(false);
    check_cloud(true);

    MValue pitch;
    int id = 0;
    pitch.set(.5f);
    pitch.process(.5f, true, &id);
    pitch.process(.9f, false, &id);
    assert(pitch.process(.8f, true, &id) == .5f);
    assert(pitch.process(.51f, true, &id) == .51f);
    puts("Drift direction tests passed");
}
