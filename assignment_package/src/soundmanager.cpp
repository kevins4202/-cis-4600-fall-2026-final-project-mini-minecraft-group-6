#include "soundmanager.h"
#include "scene/player.h"
#include "scene/terrain.h"
#include <QDebug>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr int AMBIENCE_RADIUS = 7;
constexpr float SCAN_INTERVAL = 0.25f;

void prepare(QSoundEffect &effect, const char *resource, bool loop, float volume) {
    // The effect is also the connection context, so this callback cannot outlive it.
    QObject::connect(&effect, &QSoundEffect::statusChanged, &effect, [&effect]() {
        if (effect.status() == QSoundEffect::Error) {
            qWarning() << "Could not load game sound:" << effect.source();
        }
    });
    effect.setLoopCount(loop ? QSoundEffect::Infinite : 1);
    effect.setVolume(volume);
    effect.setSource(QUrl(QString::fromLatin1(resource)));
}

void stop(QSoundEffect &effect) {
    if (effect.isPlaying()) effect.stop();
}
}

SoundManager::SoundManager() {
    prepare(m_softSteps[0], "qrc:/sounds/step_soft_1.wav", false, 0.38f);
    prepare(m_softSteps[1], "qrc:/sounds/step_soft_2.wav", false, 0.38f);
    prepare(m_stoneSteps[0], "qrc:/sounds/step_stone_1.wav", false, 0.34f);
    prepare(m_stoneSteps[1], "qrc:/sounds/step_stone_2.wav", false, 0.34f);
    prepare(m_sandSteps[0], "qrc:/sounds/step_sand_1.wav", false, 0.38f);
    prepare(m_sandSteps[1], "qrc:/sounds/step_sand_2.wav", false, 0.38f);
    prepare(m_wind, "qrc:/sounds/wind.wav", true, 0.f);
    prepare(m_water, "qrc:/sounds/water.wav", true, 0.f);
    prepare(m_lava, "qrc:/sounds/lava.wav", true, 0.f);
}

void SoundManager::toggleMuted() {
    m_muted = !m_muted;
    if (m_muted) suspend();
    qInfo() << (m_muted ? "Sound muted (M to unmute)" : "Sound enabled (M to mute)");
}

void SoundManager::suspend() {
    for (auto &sound : m_softSteps) stop(sound);
    for (auto &sound : m_stoneSteps) stop(sound);
    for (auto &sound : m_sandSteps) stop(sound);
    stop(m_wind);
    stop(m_water);
    stop(m_lava);
    m_wind.setVolume(0.f);
    m_water.setVolume(0.f);
    m_lava.setVolume(0.f);
    m_havePosition = false;
    m_steps.reset();
    m_scanTimer = 0.f;
}

void SoundManager::updateLoop(QSoundEffect &effect, float target, float dt) {
    const float volume = SoundState::approach(static_cast<float>(effect.volume()), target, dt);
    effect.setVolume(std::clamp(volume, 0.f, 1.f));
    if (volume < 0.003f && target <= 0.f) {
        stop(effect);
    } else if (volume >= 0.003f && effect.status() == QSoundEffect::Ready && !effect.isPlaying()) {
        // Loading is asynchronous, a later frame starts the loop once ready
        effect.play();
    }
}

void SoundManager::update(float dt, const Player &player, const Terrain &terrain, bool active) {
    if (!active || m_muted || !std::isfinite(dt) || dt <= 0.f) {
        suspend();
        return;
    }
    const glm::vec3 position = player.mcr_position;
    if (m_havePosition) {
        const glm::vec2 delta(position.x - m_previousPosition.x, position.z - m_previousPosition.z);
        const bool walking = player.isGrounded() && !player.isFlying() && !player.isInLiquid();
        if (m_steps.advance(glm::length(delta), dt, walking)) playFootstep(player, terrain);
    }
    m_previousPosition = position;
    m_havePosition = true;

    // Block lookups happen four times per second, not every rendered frame.
    m_scanTimer -= dt;
    if (m_scanTimer <= 0.f) {
        scanEnvironment(player, terrain);
        m_scanTimer = SCAN_INTERVAL;
    }
    // No gain jumps after a stalled frame or when a nearby chunk finishes loading.
    const float fadeTime = std::min(dt, 0.1f);
    updateLoop(m_wind, m_windTarget, fadeTime);
    updateLoop(m_water, m_waterTarget, fadeTime);
    updateLoop(m_lava, m_lavaTarget, fadeTime);
}

void SoundManager::playFootstep(const Player &player, const Terrain &terrain) {
    BlockType floor = terrain.getBlockOrEmpty(player.mcr_position - glm::vec3(0.f, 0.08f, 0.f));
    // The player's center can extend over an edge while a corner remains supported.
    for (float x : {-0.25f, 0.25f}) {
        for (float z : {-0.25f, 0.25f}) {
            if (!isSolidBlock(floor)) {
                floor = terrain.getBlockOrEmpty(player.mcr_position + glm::vec3(x, -0.08f, z));
            }
        }
    }
    if (!isSolidBlock(floor)) return;
    const bool soft = floor == GRASS || floor == DIRT || floor == SNOW;
    auto &variants = floor == SAND ? m_sandSteps : soft ? m_softSteps : m_stoneSteps;
    QSoundEffect &effect = variants[m_nextStep++ % variants.size()];
    if (effect.status() == QSoundEffect::Ready) effect.play();
}

void SoundManager::scanEnvironment(const Player &player, const Terrain &terrain) {
    const glm::vec3 eye = player.mcr_camera.mcr_position;
    const glm::ivec3 cell = glm::ivec3(glm::floor(eye));
    float nearestWater = std::numeric_limits<float>::infinity();
    float nearestLava = std::numeric_limits<float>::infinity();
    for (int x = -AMBIENCE_RADIUS; x <= AMBIENCE_RADIUS; ++x) {
        for (int z = -AMBIENCE_RADIUS; z <= AMBIENCE_RADIUS; ++z) {
            for (int y = -AMBIENCE_RADIUS; y <= AMBIENCE_RADIUS; ++y) {
                const glm::vec3 lo = glm::vec3(cell + glm::ivec3(x, y, z));
                const BlockType block = terrain.getBlockOrEmpty(lo);
                if (!isLiquid(block)) continue;
                // Distance to the nearest point of the block, including zero inside it
                const float distance = glm::length(eye - glm::clamp(eye, lo, lo + glm::vec3(1.f)));
                if (block == WATER) nearestWater = std::min(nearestWater, distance);
                else nearestLava = std::min(nearestLava, distance);
            }
        }
    }
    m_waterTarget = 0.28f * SoundState::proximity(nearestWater, float(AMBIENCE_RADIUS));
    m_lavaTarget = 0.32f * SoundState::proximity(nearestLava, float(AMBIENCE_RADIUS));

    // Only exposed locations get wind, roofed interiors and caves are quiet.
    bool exposed = terrain.hasChunkAt(cell.x, cell.z);
    for (int y = std::max(0, cell.y); exposed && y < 256; ++y) {
        if (isSolidBlock(terrain.getBlockOrEmpty(glm::vec3(cell.x, y, cell.z)))) exposed = false;
    }
    const BlockType medium = player.cameraMedium();
    m_windTarget = exposed && !isLiquid(medium) ? 0.12f : 0.f;
    if (medium == WATER) m_waterTarget = 0.32f;
    if (medium == LAVA) m_lavaTarget = 0.38f;
}