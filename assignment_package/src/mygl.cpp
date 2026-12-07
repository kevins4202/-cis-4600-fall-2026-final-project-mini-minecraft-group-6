#include <QtGlobal>

#ifdef Q_OS_MACOS
#include <CoreGraphics/CoreGraphics.h>
#endif

#include "mygl.h"
#include <glm_includes.h>

#include <iostream>
#include <QApplication>
#include <QKeyEvent>
#include <QDateTime>
#include <QFocusEvent>
#include <QWheelEvent>

#include "crosshair.h"
#include "scene/redstoneshape.h"


MyGL::MyGL(QWidget *parent)
    : OpenGLContext(parent),
    m_worldAxes(this), m_blockOutline(this),
    m_progLambert(this), m_progFlat(this),
    m_blockAtlas(this),
    m_progPostProcess(this), m_progSky(this),
    m_frameBuffer(this, 1, 1, 1), m_screenQuad(this),
    m_terrain(this), m_player(glm::vec3(80.5f, 150.f, 80.5f), m_terrain)
{
    // Connect the timer to a function so that when the timer ticks the function is executed
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(tick()));

    // Initial dT incorrect which leads to huge -y velocity
    m_previousTime = QDateTime::currentMSecsSinceEpoch();
    m_startTime = m_previousTime;
    m_dayClock.start();

    // Tell the timer to redraw 60 times per second
    m_timer.start(16);
    setFocusPolicy(Qt::ClickFocus);

    setMouseTracking(true); // MyGL will track the mouse's movements even if a mouse button is not pressed
    setCursor(Qt::BlankCursor); // Make the cursor invisible

    // Create the crosshair

    m_crosshair = new Crosshair(this);
    m_crosshair->setGeometry(rect());
    m_crosshair->show();
    m_crosshair->raise();

    m_inventoryWidget = new InventoryWidget(m_inventory, this);
    m_inventoryWidget->setGeometry(rect());
    m_inventoryWidget->show();
}

MyGL::~MyGL() {
    makeCurrent();
    m_blockAtlas.destroy();
    glDeleteVertexArrays(1, &vao);
}


void MyGL::moveMouseToCenter()
{
    if (m_inventoryWidget->isOpen() || !hasFocus() || !isActiveWindow()) return;

    const QPoint target =
        mapToGlobal(QPoint(width() / 2, height() / 2));

#ifdef Q_OS_MACOS
    // Apple documents this for game cursor recentering
    const CGError warpResult = CGWarpMouseCursorPosition(CGPointMake(target.x(), target.y()));

    // SDL uses this after warping to avoid a movement delay
    const CGError associateResult = CGAssociateMouseAndMouseCursorPosition(true);
#else
    QCursor::setPos(target);
#endif
}

void MyGL::initializeGL()
{
    // Create an OpenGL context using Qt's QOpenGLFunctions_3_2_Core class
    // If you were programming in a non-Qt context you might use GLEW (GL Extension Wrangler)instead
    initializeOpenGLFunctions();
    // Print out some information about the current OpenGL context
    debugContextVersion();

    // Set a few settings/modes in OpenGL rendering
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    // Set the color with which the screen is filled at the start of each render call.
    glClearColor(0.37f, 0.74f, 1.0f, 1);

    printGLErrorLog();

    // Create a Vertex Attribute Object
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao); // Needed before any element-array buffer upload

    //Create the instance of the world axes
    m_worldAxes.createVBOdata();
    m_blockOutline.createVBOdata();

    // Create and set up the diffuse shader
    m_progLambert.create(":/glsl/lambert.vert.glsl", ":/glsl/lambert.frag.glsl");
    m_progLambert.initializeTerrainShader();
    m_blockAtlas.create(":/textures/minecraft_textures_all.png");
    m_progLambert.setTerrainTextureUnit(0);
    m_textureClock.start();
    // Create and set up the flat lighting shader
    m_progFlat.create(":/glsl/flat.vert.glsl", ":/glsl/flat.frag.glsl");
    // Post-process shader for the underwater / lava overlay
    m_progPostProcess.create(":/glsl/passthrough.vert.glsl", ":/glsl/postprocess.frag.glsl");
    m_screenQuad.createVBOdata();
    m_progSky.create(":/glsl/passthrough.vert.glsl", ":/glsl/sky.frag.glsl");


    m_terrain.CreateTestScene(m_player.mcr_position);
    m_terrain.expandTerrain(m_player.mcr_position);
    m_previousTime = QDateTime::currentMSecsSinceEpoch();
    m_player.rotateOnRightLocal(-60.f);
    m_dayClock.restart();
}


void MyGL::resizeGL(int w, int h) {
    //This code sets the concatenated view and perspective projection matrices used for
    //our scene's camera view.
    m_player.setCameraWidthHeight(static_cast<unsigned int>(w), static_cast<unsigned int>(h));
    glm::mat4 viewproj = m_player.mcr_camera.getViewProj();

    // Upload the view-projection matrix to our shaders (i.e. onto the graphics card)

    m_progLambert.setUnifMat4("u_ViewProj", viewproj);
    m_progFlat.setUnifMat4("u_ViewProj", viewproj);

    // Framebuffer works in device pixels
    m_frameBuffer.resize(static_cast<unsigned int>(w), static_cast<unsigned int>(h),
                         static_cast<unsigned int>(devicePixelRatio()));
    m_frameBuffer.create();

    printGLErrorLog();

    if (m_crosshair) {
        m_crosshair->setGeometry(rect());
    }
    if (m_inventoryWidget) m_inventoryWidget->setGeometry(rect());
}


// MyGL's constructor links tick() to a timer that fires 60 times per second.
// We're treating MyGL as our game engine class, so we're going to perform
// all per-frame actions here, such as performing physics updates on all
// entities in the scene.
void MyGL::tick() {
    qint64 currentTime = QDateTime::currentMSecsSinceEpoch();
    float dT = (currentTime - m_previousTime) / 1000.f;
    m_previousTime = currentTime;

    m_dayNight.advance(m_dayClock.restart() / 1000.0);
    if (!m_inventoryWidget->isOpen()) m_player.tick(dT, m_inputs);

    if(isValid()) {
        makeCurrent();
        glBindVertexArray(vao);
        m_terrain.updateRedstone(dT);
        m_terrain.expandTerrain(m_player.mcr_position);
        doneCurrent();
    }
    m_sound.update(dT, m_player, m_terrain,
                   isValid() && hasFocus() && isActiveWindow() && !m_inventoryWidget->isOpen());
    update(); // Calls paintGL() as part of a larger QOpenGLWidget pipeline
    sendPlayerDataToGUI(); // Updates the info in the secondary window displaying player data
}

void MyGL::sendPlayerDataToGUI() const {
    emit sig_sendPlayerPos(m_player.posAsQString());
    emit sig_sendPlayerVel(m_player.velAsQString());
    emit sig_sendPlayerAcc(m_player.accAsQString());
    emit sig_sendPlayerLook(m_player.lookAsQString());
    glm::vec2 pPos(m_player.mcr_position.x, m_player.mcr_position.z);
    glm::ivec2 chunk(16 * glm::ivec2(glm::floor(pPos / 16.f)));
    glm::ivec2 zone(64 * glm::ivec2(glm::floor(pPos / 64.f)));
    emit sig_sendPlayerChunk(QString::fromStdString("( " + std::to_string(chunk.x) + ", " + std::to_string(chunk.y) + " )"));
    emit sig_sendPlayerTerrainZone(QString::fromStdString("( " + std::to_string(zone.x) + ", " + std::to_string(zone.y) + " )"));
}

// This function is called whenever update() is called.
// MyGL's constructor links update() to a timer that fires 60 times per second,
// so paintGL() called at a rate of 60 frames per second.
void MyGL::paintGL() {
    // First pass render the 3D scene into our off-screen framebuffer
    m_frameBuffer.bindFrameBuffer();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 viewproj = m_player.mcr_camera.getViewProj();
    m_progLambert.setUnifMat4("u_ViewProj", viewproj);
    m_progFlat.setUnifMat4("u_ViewProj", viewproj);
    const DayNightState light = m_dayNight.state();
    renderSky(viewproj, light);
    m_progLambert.setUnifVec3("u_SunDirection", light.sunDirection);
    m_progLambert.setUnifVec3("u_SunColor", light.sunColor);
    m_progLambert.setUnifVec3("u_AmbientColor", light.ambientColor);
    m_progLambert.setUnifVec3("u_FogColor", light.horizonColor);
    // Distances are in blocks, measured along the camera's viewing direction.
    m_progLambert.setUnifFloat("u_FogStart", 32.f);
    m_progLambert.setUnifFloat("u_FogEnd", 96.f);

    renderTerrain();
    renderBlockOutline();

    glDisable(GL_DEPTH_TEST);
    m_progFlat.setUnifMat4("u_Model", glm::mat4());
    m_progFlat.draw(m_worldAxes);
    glEnable(GL_DEPTH_TEST);

    // Second pass to draw the scene texture onto a screen quad with the post-process shader
    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    glViewport(0, 0, m_frameBuffer.width(), m_frameBuffer.height());
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    int effect = 0;
    const BlockType medium = m_player.cameraMedium();
    if (medium == WATER) {
        effect = 1;
    } else if (medium == LAVA) {
        effect = 2;
    }

    m_frameBuffer.bindToTextureSlot(0);
    m_progPostProcess.setUnifInt("u_Texture", 0);
    m_progPostProcess.setUnifInt("u_Effect", effect);
    m_progPostProcess.setUnifVec2("u_Resolution",
                                  glm::vec2(m_frameBuffer.width(), m_frameBuffer.height()));
    m_progPostProcess.setUnifFloat("u_Time",
                                   (QDateTime::currentMSecsSinceEpoch() - m_startTime) / 1000.f);

    glDisable(GL_DEPTH_TEST);
    m_progPostProcess.draw(m_screenQuad);
    glEnable(GL_DEPTH_TEST);
}

void MyGL::renderSky(const glm::mat4 &viewProjection, const DayNightState &state) {
    m_progSky.setUnifMat4("u_InvViewProj", glm::inverse(viewProjection));
    m_progSky.setUnifVec3("u_Eye", m_player.mcr_camera.mcr_position);
    m_progSky.setUnifVec3("u_SunDirection", state.sunDirection);
    m_progSky.setUnifVec3("u_ZenithColor", state.zenithColor);
    m_progSky.setUnifVec3("u_HorizonColor", state.horizonColor);
    m_progSky.setUnifFloat("u_Daylight", state.daylight);
    m_progSky.setUnifFloat("u_Twilight", state.twilight);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    m_progSky.draw(m_screenQuad);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

bool MyGL::targetBlockForOutline(RayHit &hit) const {
    if (m_inventoryWidget->isOpen() || !m_player.getTargetBlock(hit)) return false;
    // The collision ray treats missing chunks as solid; never outline those.
    if (hit.block.y < 0 || hit.block.y >= 256 ||
        !m_terrain.hasChunkAt(hit.block.x, hit.block.z)) return false;
    const BlockType type = m_terrain.getGlobalBlockAt(hit.block.x, hit.block.y, hit.block.z);
    return type != EMPTY && !isLiquid(type);
}

void MyGL::renderBlockOutline() {
    RayHit hit;
    if (!targetBlockForOutline(hit)) return;
    glm::mat4 model = glm::translate(glm::mat4(1.f), glm::vec3(hit.block));
    const auto bounds = RedstoneShape::bounds(m_terrain.getGlobalBlockAt(hit.block.x, hit.block.y, hit.block.z));
    const glm::vec3 lo(bounds.lo[0], bounds.lo[1], bounds.lo[2]);
    const glm::vec3 hi(bounds.hi[0], bounds.hi[1], bounds.hi[2]);
    model = glm::translate(model, lo);
    model = glm::scale(model, hi - lo);
    m_progFlat.setUnifMat4("u_Model", model);
    // Keep terrain occlusion, without adding the wireframe to the depth buffer.
    glDepthMask(GL_FALSE);
    m_progFlat.draw(m_blockOutline);
    glDepthMask(GL_TRUE);
}

// draw the surrounding 3 x 3 zones
void MyGL::renderTerrain() {
    int zoneX = static_cast<int>(glm::floor(m_player.mcr_position.x / Terrain::ZONE_SIZE)) * Terrain::ZONE_SIZE;
    int zoneZ = static_cast<int>(glm::floor(m_player.mcr_position.z / Terrain::ZONE_SIZE)) * Terrain::ZONE_SIZE;
    constexpr int radius = Terrain::RENDER_ZONE_RADIUS * Terrain::ZONE_SIZE;

    glm::mat4 identity(1.f);
    m_progLambert.setUnifMat4("u_Model", identity);
    m_progLambert.setUnifMat4("u_ModelInvTr", identity);
    m_blockAtlas.bind(0);
    m_progLambert.setTerrainTextureUnit(0);
    m_progLambert.setTerrainTime(m_textureClock.elapsed() / 1000.f);
    m_progLambert.setUnifVec3("u_CamPos", m_player.mcr_camera.mcr_position);

    const glm::mat4 viewProjection = m_player.mcr_camera.getViewProj();
    std::vector<Chunk*> visible;
    visible.reserve(144);
    for (int x = zoneX - radius; x < zoneX + radius + Terrain::ZONE_SIZE; x += Terrain::CHUNK_SIZE) {
        for (int z = zoneZ - radius; z < zoneZ + radius + Terrain::ZONE_SIZE; z += Terrain::CHUNK_SIZE) {
            if (!m_terrain.hasChunkAt(x, z)) continue;
            Chunk *chunk = m_terrain.getChunkAt(x, z).get();
            if (chunk->intersectsFrustum(viewProjection)) visible.push_back(chunk);
        }
    }
    const auto drawPass = [&](bool transparent) {
        for (Chunk *chunk : visible) m_progLambert.drawChunkPass(*chunk, transparent);
    };

    glDepthMask(GL_TRUE);
    drawPass(false); // ALL opaque chunks first, including lava.
    glDepthMask(GL_FALSE);
    drawPass(true);  // Then ALL transparent chunks (water and ice).
    glDepthMask(GL_TRUE); // Restore for subsequent draws and the next frame.

}


void MyGL::setInventoryOpen(bool open) {
    // Clear held movement and accumulated mouse deltas without changing flight mode.
    const bool flightMode = m_inputs.flightMode;
    m_inputs = InputBundle();
    m_inputs.flightMode = flightMode;
    m_hotbarWheelDelta = 0;
    m_inventoryWidget->setOpen(open);
    if (open) m_sound.suspend();
    m_crosshair->setVisible(!open);
    setCursor(open ? Qt::ArrowCursor : Qt::BlankCursor);
    if (!open) {
        setFocus();
        moveMouseToCenter();
    }
}

void MyGL::keyPressEvent(QKeyEvent *e) {
    if (e->isAutoRepeat()) return;

    if (e->key() == Qt::Key_M) {
        m_sound.toggleMuted();
        e->accept();
        return;
    }

    if (e->key() == Qt::Key_I) {
        setInventoryOpen(!m_inventoryWidget->isOpen());
        e->accept();
        return;
    }
    if (e->key() >= Qt::Key_1 && e->key() <= Qt::Key_9) {
        m_inventory.selectSlot(e->key() - Qt::Key_1);
        m_hotbarWheelDelta = 0;
        m_inventoryWidget->update();
        e->accept();
        return;
    }
    if (m_inventoryWidget->isOpen()) {
        if (e->key() == Qt::Key_Escape) setInventoryOpen(false);
        e->accept();
        return;
    }

    if (e->key() == Qt::Key_N) {
        m_dayNight.nextPhase();
    } else if (e->key() == Qt::Key_P) {
        m_dayNight.togglePaused();
    } else if (e->key() == Qt::Key_Escape) {
        QApplication::quit();
    } else if (e->key() == Qt::Key_W) {
        m_inputs.wPressed = true;
    } else if (e->key() == Qt::Key_S) {
        m_inputs.sPressed = true;
    } else if (e->key() == Qt::Key_D) {
        m_inputs.dPressed = true;
    } else if (e->key() == Qt::Key_A) {
        m_inputs.aPressed = true;
    } else if (e->key() == Qt::Key_Q) {
        m_inputs.qPressed = true;
    } else if (e->key() == Qt::Key_E) {
        m_inputs.ePressed = true;
    } else if (e->key() == Qt::Key_Space) {
        m_inputs.spacePressed = true;
    } else if (e->key() == Qt::Key_F) {
        m_inputs.flightMode = !m_inputs.flightMode;
    }
}

void MyGL::keyReleaseEvent(QKeyEvent *e) {
    if (e->isAutoRepeat()) return;

    if (e->key() == Qt::Key_W) {
        m_inputs.wPressed = false;
    } else if (e->key() == Qt::Key_S) {
        m_inputs.sPressed = false;
    } else if (e->key() == Qt::Key_D) {
        m_inputs.dPressed = false;
    } else if (e->key() == Qt::Key_A) {
        m_inputs.aPressed = false;
    } else if (e->key() == Qt::Key_Q) {
        m_inputs.qPressed = false;
    } else if (e->key() == Qt::Key_E) {
        m_inputs.ePressed = false;
    } else if (e->key() == Qt::Key_Space) {
        m_inputs.spacePressed = false;
    }
}

void MyGL::mouseMoveEvent(QMouseEvent *e)
{
    if (m_inventoryWidget->isOpen() || !hasFocus() || !isActiveWindow()) return;

    const QPoint center(width() / 2, height() / 2);

    // Movement since the cursor was last centered
    const QPointF delta =
        e->position() - QPointF(center);

    // Ignore events at the center.
    if (delta.isNull()) return;

    m_inputs.mouseX += float(delta.x());
    m_inputs.mouseY += float(delta.y());

    moveMouseToCenter();
}

void MyGL::wheelEvent(QWheelEvent *e) {
    if (e->phase() == Qt::ScrollBegin) m_hotbarWheelDelta = 0;
    // Accumulate small trackpad deltas; one wheel notch is 120 angle units.
    const int delta = e->angleDelta().y() != 0
                          ? e->angleDelta().y() : e->pixelDelta().y() * 3;
    m_hotbarWheelDelta += delta;
    const int steps = m_hotbarWheelDelta / 120;
    m_hotbarWheelDelta %= 120;
    if (steps != 0) {
        m_inventory.cycleSlots(-steps);
        m_inventoryWidget->update();
    }
    e->accept();
}

void MyGL::mousePressEvent(QMouseEvent *e)
{
    if (m_inventoryWidget->isOpen()) { e->accept(); return; }
    if (e->button() != Qt::LeftButton
        && e->button() != Qt::RightButton) {
        return;
    }

    RayHit hit;

    if (!m_player.getTargetBlock(hit)) {
        return;
    }

    const glm::ivec3 block = hit.block;

    // raymarcher treats missing chunks as solid for collision,
    // but those are not real blocks we can edit
    if (block.y < 0 || block.y >= 256
        || !m_terrain.hasChunkAt(block.x, block.z)) {
        return;
    }

    const bool toggled = e->button() == Qt::RightButton
                         && !(e->modifiers() & Qt::ShiftModifier)
                         && m_terrain.toggleRedstoneLever(block);

    if (e->button() == Qt::LeftButton) {
        const BlockType broken = m_terrain.getGlobalBlockAt(block.x, block.y, block.z);
        if (broken == EMPTY || broken == BEDROCK || isLiquid(broken)) return;
        // Breaking is independent of capacity. Store what fits; excess is not
        // retained. Snapshot attached components before terrain removes them.
        Inventory afterBreak = m_inventory;
        afterBreak.collect(broken);
        for (const glm::ivec3 &p : m_terrain.attachedComponents(block)) {
            afterBreak.collect(m_terrain.getGlobalBlockAt(p.x, p.y, p.z));
        }
        // Break the block we hit
        m_terrain.setGlobalBlockAt(
            block.x, block.y, block.z, EMPTY
            );
        m_inventory = afterBreak;
    } else if (!toggled) {
        // A ray starting inside a block has no entry face
        if (hit.normal == glm::ivec3(0)) {
            return;
        }

        const glm::ivec3 target = block + hit.normal;

        const BlockType selected = orientedRedstone(m_inventory.selected(),
                                                    {{hit.normal.x, hit.normal.y, hit.normal.z}});
        if (m_inventory.selectedCount() == 0 || !m_terrain.canPlaceBlockAt(target, selected)) return;

        // Don't place a block through the player
        if (isSolidBlock(selected) && m_player.overlapsBlock(target)) {
            return;
        }

        m_terrain.setGlobalBlockAt(target.x, target.y, target.z, selected);
        m_inventory.consumeSelected();
    }

    m_terrain.updateRedstone();
    m_inventoryWidget->update();
    e->accept();
    update();
}

void MyGL::focusInEvent(QFocusEvent *e) {
    OpenGLContext::focusInEvent(e);

    m_inputs.mouseX = 0.f;
    m_inputs.mouseY = 0.f;
    moveMouseToCenter();
}

void MyGL::focusOutEvent(QFocusEvent *e) {
    // Key releases can be lost when switching windows. Reset movement too,
    // otherwise returning to the game could resume a stuck walking input.
    const bool flight = m_inputs.flightMode;
    m_inputs = InputBundle();
    m_inputs.flightMode = flight;
    m_sound.suspend();
    OpenGLContext::focusOutEvent(e);
}