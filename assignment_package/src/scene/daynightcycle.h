#pragma once

#include "glm_includes.h"
#include <array>
#include <cmath>

struct DayNightState {
    glm::vec3 sunDirection;
    glm::vec3 sunColor;
    glm::vec3 ambientColor;
    glm::vec3 zenithColor;
    glm::vec3 horizonColor;
    float daylight;
    float twilight;
};

// Phase: 0 = sunrise, .25 = noon, .5 = sunset, .75 = midnight.
// This clock is independent of player physics and animated texture time.
class DayNightCycle {
public:
    static constexpr double CYCLE_SECONDS = 600.0;
    double phase() const { return m_phase; }
    bool paused() const { return m_paused; }
    void togglePaused() { m_paused = !m_paused; }
    void setPhase(double phase) {
        if (std::isfinite(phase)) m_phase = phase - std::floor(phase);
    }
    void advance(double seconds) {
        if (!m_paused && std::isfinite(seconds) && seconds > 0.0)
            setPhase(m_phase + std::fmod(seconds, CYCLE_SECONDS) / CYCLE_SECONDS);
    }
    void nextPhase() { setPhase((std::floor(m_phase * 4.0 + 1e-8) + 1.0) / 4.0); }

    DayNightState state() const {
        const float angle = static_cast<float>(m_phase * 6.283185307179586);
        const glm::vec3 sun = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle),
                                                     0.35f * std::cos(angle)));
        const float daylight = glm::smoothstep(0.f, 0.18f, sun.y);
        const float warmth = glm::smoothstep(0.f, 0.55f, sun.y);
        const glm::vec3 direct = glm::mix(glm::vec3(1.f, .40f, .16f),
                                        glm::vec3(1.f, .96f, .88f), warmth) * (0.85f * daylight);
        const glm::vec3 ambient = glm::mix(glm::vec3(.13f, .16f, .22f),
            glm::vec3(.25f, .27f, .30f), glm::smoothstep(-.18f, .25f, sun.y));
        // Periodic, smoothly interpolated palettes make dawn and dusk distinct.
        struct Key { float phase; glm::vec3 zenith; glm::vec3 horizon; };
        const std::array<Key, 9> keys{{
            {0.f,  {.16f,.14f,.30f}, {.38f,.25f,.32f}},
            {.08f, {.13f,.39f,.72f}, {.63f,.77f,.89f}},
            {.25f, {.08f,.35f,.74f}, {.59f,.78f,.95f}},
            {.42f, {.16f,.32f,.60f}, {.61f,.58f,.64f}},
            {.50f, {.12f,.08f,.25f}, {.33f,.18f,.29f}},
            {.58f, {.008f,.014f,.045f}, {.035f,.045f,.09f}},
            {.75f, {.005f,.009f,.03f}, {.02f,.03f,.07f}},
            {.92f, {.014f,.021f,.065f}, {.065f,.065f,.13f}},
            {1.f,  {.16f,.14f,.30f}, {.38f,.25f,.32f}}
        }};
        const float phase = static_cast<float>(m_phase);
        for (size_t i = 1; i < keys.size(); ++i) {
            if (phase <= keys[i].phase) {
                const float blend = glm::smoothstep(keys[i-1].phase, keys[i].phase, phase);
                const float twilight = (1.f - glm::smoothstep(.02f, .30f, std::abs(sun.y)))
                    * glm::smoothstep(-.18f, .02f, sun.y);
                return {sun, direct, ambient,
                    glm::mix(keys[i-1].zenith, keys[i].zenith, blend),
                    glm::mix(keys[i-1].horizon, keys[i].horizon, blend), daylight, twilight};
            }
        }
        return {sun, direct, ambient, keys[0].zenith, keys[0].horizon, daylight, 0.f};
    }
private:
    double m_phase = .08; // Begin in daylight so the spawn is easy to see.
    bool m_paused = false;
};
