#pragma once
#include <QSoundEffect>
#include <array>
#include "glm_includes.h"
#include "soundstate.h"

class Player;
class Terrain;

class SoundManager {
    std::array<QSoundEffect, 2> m_softSteps;
    std::array<QSoundEffect, 2> m_stoneSteps;
    std::array<QSoundEffect, 2> m_sandSteps;
    QSoundEffect m_wind;
    QSoundEffect m_water;
    QSoundEffect m_lava;
    SoundState::FootstepClock m_steps;
    glm::vec3 m_previousPosition = glm::vec3(0.f);
    bool m_havePosition = false;
    bool m_muted = false;
    unsigned m_nextStep = 0;
    float m_scanTimer = 0.f;
    float m_windTarget = 0.f;
    float m_waterTarget = 0.f;
    float m_lavaTarget = 0.f;

    void scanEnvironment(const Player &player, const Terrain &terrain);
    void playFootstep(const Player &player, const Terrain &terrain);
    static void updateLoop(QSoundEffect &effect, float target, float dt);

public:
    SoundManager();
    void update(float dt, const Player &player, const Terrain &terrain, bool active);
    void suspend();
    void toggleMuted();
};