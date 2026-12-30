#pragma once

namespace spotykach {

enum class PitchTarget { Pitch, Direction, Blocked };

inline PitchTarget pitch_target(bool requested, bool idle, bool armed, bool recording, bool overdubbing)
{
    if (!requested) return PitchTarget::Pitch;
    if (!idle || (!overdubbing && (armed || recording))) return PitchTarget::Blocked;
    return PitchTarget::Direction;
}

class DirectionPickup {
public:
    void update(const bool editing, const float position, const float target) {
        if (!editing || !_is_editing) {
            _position = position;
            _is_tracking = editing && _near(position, target);
        }
        _is_editing = editing;
    }

    bool move(const float position, const float target) {
        if (_near(position, target) || ((_position < target) != (position < target))) {
            _is_tracking = true;
        }
        _position = position;
        return _is_tracking;
    }

    bool is_tracking() const { return _is_tracking; }
    float position() const { return _position; }

private:
    static bool _near(const float position, const float target) {
        return position >= target - .02f && position <= target + .02f;
    }
    bool _is_editing = false;
    bool _is_tracking = false;
    float _position = 0.f;
};

}
