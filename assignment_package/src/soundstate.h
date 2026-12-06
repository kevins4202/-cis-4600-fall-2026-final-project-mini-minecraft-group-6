#pragma once
#include <algorithm>
#include <cmath>

// Small, dependency-free audio policies, shared with the regression tests
namespace SoundState {
inline float proximity(float distance, float radius) {
    if (!std::isfinite(distance) || radius <= 0.f) return 0.f;
    const float amount = std::clamp(1.f - distance / radius, 0.f, 1.f);
    return amount * amount;
}

inline float approach(float current, float target, float dt) {
    return current + (target - current) * (1.f - std::exp(-4.f * dt));
}

class FootstepClock {
    float m_distance = 0.f;
    float m_elapsed = 0.f;
public:
    void reset() { m_distance = 0.f; m_elapsed = 0.f; }

    bool advance(float distance, float dt, bool walking) {
        // Ignore stalls/teleports and clear partial strides when walking ends
        // Distance comes from collision-resolved movement, not the WASD keys
        if (!walking || !std::isfinite(distance) || !std::isfinite(dt)
            || dt <= 0.f || dt > 0.25f || distance > 3.f
            || distance < 0.15f * dt) {
            reset();
            return false;
        }
        m_distance += distance;
        m_elapsed += dt;
        if (m_distance >= 1.6f && m_elapsed >= 0.18f) {
            m_distance = std::fmod(m_distance, 1.6f);
            m_elapsed = 0.f;
            return true;
        }
        return false;
    }
};
}