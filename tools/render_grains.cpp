// Golden-render test for the grain engine.
//
// Renders fixed scenarios through the real Generator, Vox, Window and Buffer
// code on the computer and compares them sample by sample with a reference
// recorded before a change. The glue around the generator (dispatcher wiring,
// mode setup, prepare rate, overdub) mirrors Deck and Core.
//
//   render_grains <dir> record   writes <dir>/<scenario>.f32 and <dir>/hashes.txt
//   render_grains <dir> check    compares with them; exit code 1 on any difference
//
// Build with -ffp-contract=off so reorganised code computes the same.

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <functional>

#include "core/generator.h"
#include "core/dispatcher.h"
#include "core/governor.h"

namespace spotykach {

// Generator keeps trigger, set_mode, apply_dimensions... for Deck and Drifter.
class Drifter {
public:
    explicit Drifter(Generator& g): _g { g } {}
    void set_mode(Vox::Mode m) { _g.set_mode(m); }
    void apply_dimensions() { _g.apply_dimensions(); }
    void set_pitch_mod_cont(bool v) { _g.set_pitch_mod_cont(v); }
    void apply_speed() { _g.apply_speed(); }
    void apply_pitch() { _g.apply_pitch(); }
    void apply_shape() { _g.apply_shape(); }
    void set_reverse(bool v) { _g.set_reverse(v); }
    void trigger(uint8_t idx, const Event* e) { _g.trigger(idx, e); }
    bool is_playing_at(uint8_t idx) const { return _g.is_playing_at(idx); }
private:
    Generator& _g;
};

}

using namespace spotykach;

static constexpr size_t kRate = 48000;
static constexpr size_t kBufLen = 4 * kRate;       // buffer capacity
static constexpr size_t kRecLen = 3 * kRate;       // recorded length
static constexpr size_t kPrepareEvery = 192;        // TIM5 at 250 Hz

// Static storage, like the firmware: members the constructors leave out start at zero.
static Buffer::Frame sFrames[kBufLen];
static Buffer sBuffer;
static Generator sGen;
static Dispatcher<Generator::kVoxCount> sDispatcher;
static size_t sCues[kMaxSlicePointCount];

enum class Scene { Drift, Slice, Reel };

struct Rig {
    Generator& g = sGen;
    Drifter d { sGen };
    Dispatcher<Generator::kVoxCount>& disp = sDispatcher;
    Scene scene;
    bool playing = false;

    void init(Scene s)
    {
        scene = s;
        uint32_t seed = 12345;
        auto noise = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<float>(static_cast<int32_t>(seed)) * (1.f / 2147483648.f);
        };
        for (size_t i = 0; i < kBufLen; i++) {
            auto t = static_cast<float>(i) / kRate;
            sFrames[i].l = .5f * std::sin(6.2831853f * 220.f * t) + .2f * noise();
            sFrames[i].r = .4f * std::sin(6.2831853f * 331.f * t + .3f) + .2f * noise();
        }
        sBuffer.init(sFrames, kBufLen);
        sBuffer.set_rec_size(kRecLen);

        g.ref = 0;
        g.init(&sBuffer, sCues);
        g.pitch_speed_mod_in(1.f);
        g.set_on_vox_stop([this](uint8_t) {
            if (scene != Scene::Slice && playing && !g.is_generating()) dispatch();
        });
        disp.set_on_event_on([this](uint8_t idx, const Event* e) { d.trigger(idx, e); });
        disp.set_on_event_off([this](uint8_t idx) { g.stop(idx); });
        disp.set_is_sounding([this](uint8_t idx) { return d.is_playing_at(idx); });

        // Mirrors Deck::_set_mode
        switch (s) {
        case Scene::Drift:
            disp.set_mode(DispatcherMode::Single);
            d.set_mode(Vox::Mode::Spread);
            g.set_speed_mode(SpeedMode::Tape);
            d.apply_speed();
            d.apply_shape();
            g.set_snap_to_cue(false);
            g.set_start_mod_cont(true);
            d.set_pitch_mod_cont(true);
            break;
        case Scene::Slice:
            disp.set_mode(DispatcherMode::Poly);
            d.set_mode(Vox::Mode::Linear);
            g.set_speed_mode(SpeedMode::Digital);
            d.apply_speed();
            d.apply_pitch();
            d.apply_shape();
            g.set_snap_to_cue(true);
            g.set_start_mod_cont(false);
            d.set_pitch_mod_cont(false);
            g.auto_cue(kRecLen / 16, 16);
            break;
        case Scene::Reel:
            disp.set_mode(DispatcherMode::Mono);
            d.set_mode(Vox::Mode::Linear);
            g.set_speed_mode(SpeedMode::Tape);
            d.apply_speed();
            d.apply_shape();
            g.set_snap_to_cue(false);
            g.set_start_mod_cont(true);
            d.set_pitch_mod_cont(true);
            break;
        }
    }

    // Mirrors Deck::_event_on
    void event_on(const Event* e, bool hold)
    {
        disp.set_sounding_limit(governor.allows_new() ? Generator::kVoxCount : Generator::kLoadedVoxCount);
        disp.event_on(e, hold);
    }

    void dispatch()
    {
        auto e = make_event();
        event_on(&e, true);
    }

    void trigger(bool hold, float p3 = 0.f)
    {
        auto e = make_event();
        if (p3 > 0.f) { e.p3 = p3; e.p3_on = true; e.discont = true; }
        event_on(&e, hold);
    }

    uint8_t sounding() const
    {
        uint8_t n = 0;
        for (uint8_t i = 0; i < Generator::kVoxCount; i++) n += d.is_playing_at(i);
        return n;
    }
};

using Step = std::function<void(Rig&, size_t)>;

// Runs a scenario for `length` samples. `at(rig, n)` is called before every sample.
static std::vector<float> render(Scene s, size_t length, const Step& at)
{
    // Reset static state between scenarios
    new (&sBuffer) Buffer();
    sGen.~Generator();
    std::memset(static_cast<void*>(&sGen), 0, sizeof(sGen));
    new (&sGen) Generator();
    sDispatcher.~Dispatcher();
    std::memset(static_cast<void*>(&sDispatcher), 0, sizeof(sDispatcher));
    new (&sDispatcher) Dispatcher<Generator::kVoxCount>();
    std::memset(sCues, 0, sizeof(sCues));
    governor = Governor();

    Rig rig;
    rig.init(s);
    std::vector<float> out;
    out.reserve(length * 2);
    uint32_t seed = 777;
    for (size_t n = 0; n < length; n++) {
        if (n % kPrepareEvery == 0) rig.d.apply_dimensions();
        at(rig, n);
        float o0 = 0.f, o1 = 0.f;
        rig.g.process(o0, o1);
        seed = seed * 1664525u + 1013904223u;
        auto in = static_cast<float>(static_cast<int32_t>(seed)) * (.3f / 2147483648.f);
        sBuffer.write(in, -in);
        out.push_back(o0);
        out.push_back(o1);
    }
    return out;
}

static std::map<std::string, std::vector<float>> scenarios()
{
    std::map<std::string, std::vector<float>> r;

    // Drift: one trigger, then every control moves; overdub; stop.
    r["drift"] = render(Scene::Drift, 8 * kRate, [](Rig& rig, size_t n) {
        auto& g = rig.g;
        switch (n) {
        case 0:
            g.set_start(.3f); g.set_size(.4f, false); g.set_env_size(.5f);
            g.set_shape(.6f); g.set_win_size(.2f); g.set_speed(.5f);
            rig.playing = true; rig.dispatch(); break;
        case 1 * kRate: g.set_speed(.8f); break;                    // pitch up, smoothed
        case 1 * kRate + 24000: g.set_win_size(.9f); break;
        case 2 * kRate: rig.d.set_reverse(true); break;
        case 2 * kRate + 30000: g.set_is_wide(true); break;
        // Governor: overload fades the oldest grain and holds new ones, then recovers
        case 2 * kRate + 10000: governor.report(.9f, 96); break;
        case 2 * kRate + 10096: governor.report(.9f, 96); break;   // within 10ms: no second fade
        case 2 * kRate + 11000: governor.report(.9f, 96); break;   // second fade
        case 2 * kRate + 16000: governor.report(.5f, 96); break;
        case 3 * kRate: g.set_speed(.25f); g.set_win_size(0.f); break;
        case 3 * kRate + 20000: rig.d.set_reverse(false); g.set_start(.8f); break;
        case 4 * kRate: sBuffer.set_recording(true); break;         // overdub
        case 4 * kRate + 24000: g.set_speed(0.f); rig.trigger(true); break; // frozen: increment 0
        case 5 * kRate: g.set_speed(1.f); g.set_size(1.f, false); break;
        case 5 * kRate + 30000: sBuffer.set_recording(false); break;
        case 6 * kRate: g.set_shape(.01f); break;                   // suspended
        case 6 * kRate + 20000: g.set_shape(.8f); break;
        case 7 * kRate: rig.playing = false; rig.disp.all_off(); break;
        }
    });

    // Drift with retriggers carrying a pitch, the case the single voice changes.
    r["drift_retrig"] = render(Scene::Drift, 4 * kRate, [](Rig& rig, size_t n) {
        auto& g = rig.g;
        if (n == 0) {
            g.set_start(.5f); g.set_size(.6f, false); g.set_env_size(.3f);
            g.set_shape(.5f); g.set_win_size(.4f); g.set_speed(.5f);
            rig.playing = true; rig.dispatch();
        }
        static const float pitches[] = { 1.f, 1.5f, .75f, 2.f, 1.f };
        if (n > 0 && n % 7200 == 0 && n < 3 * kRate) {
            rig.trigger(true, pitches[(n / 7200) % 5]);
        }
        if (n == 3 * kRate + 100) { rig.playing = false; rig.disp.all_off(); }
    });

    // Slice: polyphonic triggers on a grid, starts move, reverse, overdub.
    r["slice"] = render(Scene::Slice, 6 * kRate, [](Rig& rig, size_t n) {
        auto& g = rig.g;
        if (n == 0) {
            g.set_start(0.f); g.set_size(.3f, false); g.set_shape(.7f);
            g.set_speed(1.f); g.set_pitch(.5f); rig.playing = true;
        }
        if (n % 4500 == 0) {
            g.set_start(static_cast<float>((n / 4500) % 7) / 7.f);
            rig.trigger(false, (n / 4500) % 3 == 0 ? 1.5f : 0.f);
        }
        if (n == 2 * kRate) g.set_pitch(.8f);
        if (n == 3 * kRate) rig.d.set_reverse(true);
        if (n == 4 * kRate) { rig.d.set_reverse(false); sBuffer.set_recording(true); }
        if (n == 5 * kRate) { sBuffer.set_recording(false); g.set_size(.05f, false); }
        // Overload: polyphony must not grow past kLoadedVoxCount
        if (n == kRate) {                         // long slices, so voices pile up from none
            g.set_size(.8f, false);
            governor.report(.8f, 96);
            rig.disp.all_off();
        }
        if (n == 2 * kRate - 9000) governor.report(.5f, 96);
        static uint8_t before = 0;
        auto now = rig.sounding();
        if (!governor.allows_new() && now > before && now > Generator::kLoadedVoxCount) {
            std::fprintf(stderr, "slice: %d voices sounding under load at frame %zu\n", now, n);
            std::exit(1);
        }
        before = now;
    });

    // Reel: looping by restart on stop, pitch changes, reverse.
    r["reel"] = render(Scene::Reel, 6 * kRate, [](Rig& rig, size_t n) {
        auto& g = rig.g;
        switch (n) {
        case 0:
            g.set_start(.2f); g.set_size(.3f, false); g.set_shape(.5f);
            g.set_speed(.5f); rig.playing = true; rig.dispatch(); break;
        case 1 * kRate: g.set_speed(.75f); break;
        case 2 * kRate: rig.d.set_reverse(true); break;
        case 3 * kRate: rig.d.set_reverse(false); g.set_speed(.3f); break;
        case 4 * kRate: sBuffer.set_recording(true); break;
        case 5 * kRate: sBuffer.set_recording(false); rig.trigger(true); break;
        }
    });

    return r;
}

static uint64_t fnv1a(const std::vector<float>& v)
{
    uint64_t h = 1469598103934665603ull;
    auto p = reinterpret_cast<const uint8_t*>(v.data());
    for (size_t i = 0; i < v.size() * sizeof(float); i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

int main(int argc, char** argv)
{
    if (argc < 3) { std::fprintf(stderr, "usage: %s <dir> record|check\n", argv[0]); return 2; }
    std::string dir = argv[1];
    bool record = std::strcmp(argv[2], "record") == 0;

    auto all = scenarios();
    int failed = 0;

    if (record) {
        auto hf = std::fopen((dir + "/hashes.txt").c_str(), "w");
        for (auto& [name, data] : all) {
            std::fprintf(hf, "%s %016llx\n", name.c_str(), static_cast<unsigned long long>(fnv1a(data)));
            auto f = std::fopen((dir + "/" + name + ".f32").c_str(), "wb");
            std::fwrite(data.data(), sizeof(float), data.size(), f);
            std::fclose(f);
            std::printf("recorded %-14s %zu frames\n", name.c_str(), data.size() / 2);
        }
        std::fclose(hf);
        return 0;
    }

    std::map<std::string, uint64_t> hashes;
    if (auto hf = std::fopen((dir + "/hashes.txt").c_str(), "r")) {
        char name[64]; unsigned long long h;
        while (std::fscanf(hf, "%63s %llx", name, &h) == 2) hashes[name] = h;
        std::fclose(hf);
    }

    for (auto& [name, data] : all) {
        std::vector<float> ref;
        if (auto f = std::fopen((dir + "/" + name + ".f32").c_str(), "rb")) {
            std::fseek(f, 0, SEEK_END);
            ref.resize(std::ftell(f) / sizeof(float));
            std::fseek(f, 0, SEEK_SET);
            if (std::fread(ref.data(), sizeof(float), ref.size(), f) != ref.size()) ref.clear();
            std::fclose(f);
        }
        if (!ref.empty()) {
            size_t first = SIZE_MAX, count = 0;
            double max_diff = 0, ref_peak = 0;
            for (size_t i = 0; i < std::min(ref.size(), data.size()); i++) {
                ref_peak = std::max(ref_peak, static_cast<double>(std::fabs(ref[i])));
                if (ref[i] != data[i]) { // by value: -0 and +0 are the same sample
                    if (first == SIZE_MAX) first = i;
                    count++;
                    max_diff = std::max(max_diff, static_cast<double>(std::fabs(ref[i] - data[i])));
                }
            }
            if (ref.size() != data.size() || count) {
                failed++;
                std::printf("DIFF %-14s %zu of %zu samples differ, first at frame %zu, max diff %.6g (peak %.3g)\n",
                    name.c_str(), count, data.size(), first == SIZE_MAX ? 0 : first / 2, max_diff, ref_peak);
            }
            else std::printf("same %-14s\n", name.c_str());
        }
        else if (hashes.count(name)) {
            if (hashes[name] != fnv1a(data)) { failed++; std::printf("DIFF %-14s (hash only)\n", name.c_str()); }
            else std::printf("same %-14s (hash)\n", name.c_str());
        }
        else { failed++; std::printf("MISSING reference for %s\n", name.c_str()); }
    }
    return failed ? 1 : 0;
}
