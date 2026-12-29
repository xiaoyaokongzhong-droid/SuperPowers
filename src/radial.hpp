#pragma once
#include <algorithm>
#include <cmath>
namespace profile_wave {
struct Velocity {
    float x, y, z;
};
inline Velocity radial(float x, float y, float distance, float radius, float strength) {
    const float len = std::hypot(x, y);
    if (!(len > 0.001f && radius > 0 && distance <= radius && strength > 0))
        return {};
    const float speed = strength * (1.f - 0.5f * std::clamp(distance / radius, 0.f, 1.f));
    return {x / len * speed, y / len * speed, (std::min)(speed * 0.06f, 2.5f)};
}
} // namespace profile_wave
