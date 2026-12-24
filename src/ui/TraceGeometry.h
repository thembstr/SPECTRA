#pragma once
#include "core/Types.h"

namespace spectra::trace {
enum ScopeView { Overlay, Split, LeftOnly, RightOnly, MidOnly };
inline constexpr float minGain = .25f, maxGain = 32.f;
inline constexpr float defaultScopeGain = 2.f, defaultFieldGain = 4.f;
inline constexpr float fieldRadius = .48f;

// Normalized display geometry only. Never apply this gain to the source samples.
inline float scopeY(float sample, float gain, bool split, int channel) {
    const float centre = split ? (channel ? .75f : .25f) : .5f;
    const float level = std::clamp(sample * gain, -1.f, 1.f);
    return centre - level * (split ? .235f : .45f);
}

struct FieldPoint {
    float side, mid;
};

inline FieldPoint project(FieldPoint v, float gain) {
    float side = v.side * gain, mid = v.mid * gain;
    const float distanceSquared = side * side + mid * mid;
    // Limit the radius, not each axis, so loud signals keep their direction.
    if (distanceSquared > 1.f) {
        const float scale = 1.f / std::sqrt(distanceSquared);
        side *= scale;
        mid *= scale;
    }
    return {side, mid};
}
} // namespace spectra::trace
