#pragma once
#include "entity.h"
#include "camera.h"
#include "terrain.h"

class Player : public Entity {
private:
    glm::vec3 m_velocity, m_acceleration;
    Camera m_camera;
    const Terrain &mcr_terrain;

    void processInputs(InputBundle &inputs);
    void computePhysics(float dT, const Terrain &terrain);

    // Flag / Mode for touching floor or flight mode
    bool m_flightMode = true;
    bool m_grounded = false;
    // Spacebar is held (used to swim upward while in a liquid)
    bool m_swimUp = false;

    float m_pitch; // up / down viewing angle (DEGREES)

    float allowedMovementOnAxis(int axis, float amount, const Terrain &terrain, bool &collided) const;

public:
    // Readonly public reference to our camera
    // for easy access from MyGL
    const Camera& mcr_camera;

    Player(glm::vec3 pos, const Terrain &terrain);
    virtual ~Player() override;

    void setCameraWidthHeight(unsigned int w, unsigned int h);

    void tick(float dT, InputBundle &input) override;

    // Player overrides all of Entity's movement
    // functions so that it transforms its camera
    // by the same amount as it transforms itself.
    void moveAlongVector(glm::vec3 dir) override;
    void moveForwardLocal(float amount) override;
    void moveRightLocal(float amount) override;
    void moveUpLocal(float amount) override;
    void moveForwardGlobal(float amount) override;
    void moveRightGlobal(float amount) override;
    void moveUpGlobal(float amount) override;
    void rotateOnForwardLocal(float degrees) override;
    void rotateOnRightLocal(float degrees) override;
    void rotateOnUpLocal(float degrees) override;
    void rotateOnForwardGlobal(float degrees) override;
    void rotateOnRightGlobal(float degrees) override;
    void rotateOnUpGlobal(float degrees) override;

    // For sending the Player's data to the GUI
    // for display
    QString posAsQString() const;
    QString velAsQString() const;
    QString accAsQString() const;
    QString lookAsQString() const;

    // Break / place
    bool getTargetBlock(RayHit &hit) const;
    bool overlapsBlock(const glm::ivec3 &block) const;

    // check if player's body inside water or lava
    bool isInLiquid() const;
    bool isGrounded() const { return m_grounded; }
    bool isFlying() const { return m_flightMode; }
    // used for the underwater/lava overlay
    BlockType cameraMedium() const;
};