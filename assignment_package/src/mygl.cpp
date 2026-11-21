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

#include "crosshair.h"


MyGL::MyGL(QWidget *parent)
    : OpenGLContext(parent),
      m_worldAxes(this),
      m_progLambert(this), m_progFlat(this), m_progInstanced(this),
      m_progPostProcess(this),
      m_frameBuffer(this, 1, 1, 1), m_screenQuad(this),
      m_terrain(this), m_player(glm::vec3(80.5f, 150.f, 80.5f), m_terrain)
{
    // Connect the timer to a function so that when the timer ticks the function is executed
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(tick()));

    // Initial dT incorrect which leads to huge -y velocity
    m_previousTime = QDateTime::currentMSecsSinceEpoch();
    m_startTime = m_previousTime;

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
}

MyGL::~MyGL() {
    makeCurrent();
    glDeleteVertexArrays(1, &vao);
}


void MyGL::moveMouseToCenter()
{
    if (!hasFocus() || !isActiveWindow()) return;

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
    // Set the color with which the screen is filled at the start of each render call.
    glClearColor(0.37f, 0.74f, 1.0f, 1);

    printGLErrorLog();

    // Create a Vertex Attribute Object
    glGenVertexArrays(1, &vao);

    //Create the instance of the world axes
    m_worldAxes.createVBOdata();

    // Create and set up the diffuse shader
    m_progLambert.create(":/glsl/lambert.vert.glsl", ":/glsl/lambert.frag.glsl");
    // Create and set up the flat lighting shader
    m_progFlat.create(":/glsl/flat.vert.glsl", ":/glsl/flat.frag.glsl");
    m_progInstanced.create(":/glsl/instanced.vert.glsl", ":/glsl/lambert.frag.glsl");
    // Post-process shader for the underwater / lava overlay
    m_progPostProcess.create(":/glsl/passthrough.vert.glsl", ":/glsl/postprocess.frag.glsl");
    m_screenQuad.createVBOdata();


    // We have to have a VAO bound in OpenGL 3.2 Core. But if we're not
    // using multiple VAOs, we can just bind one once.
    glBindVertexArray(vao);

    m_terrain.CreateTestScene(m_player.mcr_position);
    m_terrain.expandTerrain(m_player.mcr_position);
    m_previousTime = QDateTime::currentMSecsSinceEpoch();
    m_player.rotateOnRightLocal(-60.f);
}


void MyGL::resizeGL(int w, int h) {
    //This code sets the concatenated view and perspective projection matrices used for
    //our scene's camera view.
    m_player.setCameraWidthHeight(static_cast<unsigned int>(w), static_cast<unsigned int>(h));
    glm::mat4 viewproj = m_player.mcr_camera.getViewProj();

    // Upload the view-projection matrix to our shaders (i.e. onto the graphics card)

    m_progLambert.setUnifMat4("u_ViewProj", viewproj);
    m_progFlat.setUnifMat4("u_ViewProj", viewproj);
    m_progInstanced.setUnifMat4("u_ViewProj", viewproj);

    // Framebuffer works in device pixels
    m_frameBuffer.resize(static_cast<unsigned int>(w), static_cast<unsigned int>(h),
                         static_cast<unsigned int>(devicePixelRatio()));
    m_frameBuffer.create();

    printGLErrorLog();

    if (m_crosshair) {
        m_crosshair->setGeometry(rect());
    }
}


// MyGL's constructor links tick() to a timer that fires 60 times per second.
// We're treating MyGL as our game engine class, so we're going to perform
// all per-frame actions here, such as performing physics updates on all
// entities in the scene.
void MyGL::tick() {
    qint64 currentTime = QDateTime::currentMSecsSinceEpoch();
    float dT = (currentTime - m_previousTime) / 1000.f;
    m_previousTime = currentTime;

    m_player.tick(dT, m_inputs);

    if(isValid()) {
        makeCurrent();
        glBindVertexArray(vao);
        m_terrain.expandTerrain(m_player.mcr_position);
        doneCurrent();
    }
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
    m_progInstanced.setUnifMat4("u_ViewProj", viewproj);

    renderTerrain();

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
    m_progPostProcess.setUnifFloat("u_Time",
        (QDateTime::currentMSecsSinceEpoch() - m_startTime) / 1000.f);

    glDisable(GL_DEPTH_TEST);
    m_progPostProcess.draw(m_screenQuad);
    glEnable(GL_DEPTH_TEST);
}

// draw the surrounding 3 x 3 zones
void MyGL::renderTerrain() {
    int zoneX = static_cast<int>(glm::floor(m_player.mcr_position.x / Terrain::ZONE_SIZE)) * Terrain::ZONE_SIZE;
    int zoneZ = static_cast<int>(glm::floor(m_player.mcr_position.z / Terrain::ZONE_SIZE)) * Terrain::ZONE_SIZE;
    constexpr int radius = Terrain::RENDER_ZONE_RADIUS * Terrain::ZONE_SIZE;

    glm::mat4 identity(1.f);
    m_progLambert.setUnifMat4("u_Model", identity);
    m_progLambert.setUnifMat4("u_ModelInvTr", identity);
    m_terrain.draw(zoneX - radius, zoneX + radius + Terrain::ZONE_SIZE,
                   zoneZ - radius, zoneZ + radius + Terrain::ZONE_SIZE,
                   &m_progLambert);
}


void MyGL::keyPressEvent(QKeyEvent *e) {
    if (e->isAutoRepeat()) return;

    if (e->key() == Qt::Key_Escape) {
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

    if (e->key() == Qt::Key_Escape) {
        QApplication::quit();
    } else if (e->key() == Qt::Key_W) {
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
    if (!hasFocus() || !isActiveWindow()) return;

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

void MyGL::mousePressEvent(QMouseEvent *e)
{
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

    glm::ivec3 editedBlock = block;

    if (e->button() == Qt::LeftButton) {
        // Bedrock can't be broken
        if (m_terrain.getGlobalBlockAt(block.x, block.y, block.z) == BEDROCK) {
            return;
        }
        // Break the block we hit
        m_terrain.setGlobalBlockAt(
            block.x, block.y, block.z, EMPTY
            );
    } else {
        // A ray starting inside a block has no entry face
        if (hit.normal == glm::ivec3(0)) {
            return;
        }

        const glm::ivec3 target = block + hit.normal;

        if (target.y < 0 || target.y >= 256
            || !m_terrain.hasChunkAt(target.x, target.z)) {
            return;
        }

        // Don't replace an existing block (liquids can be built into)
        const BlockType existing = m_terrain.getGlobalBlockAt(target.x, target.y, target.z);
        if (existing != EMPTY && !isLiquid(existing)) {
            return;
        }

        // Don't place a block through the player
        if (m_player.overlapsBlock(target)) {
            return;
        }

        m_terrain.setGlobalBlockAt(target.x, target.y, target.z, STONE);
        editedBlock = target;
    }

    constexpr int size = Terrain::CHUNK_SIZE;
    const int chunkX = static_cast<int>(glm::floor(editedBlock.x / float(size))) * size;
    const int chunkZ = static_cast<int>(glm::floor(editedBlock.z / float(size))) * size;
    const int localX = editedBlock.x - chunkX;
    const int localZ = editedBlock.z - chunkZ;

    makeCurrent();
    glBindVertexArray(vao);

    auto rebuildIfLoaded = [this](int x, int z) {
        if (m_terrain.hasChunkAt(x, z)) {
            m_terrain.getChunkAt(x, z)->createVBOdata();
        }
    };

    rebuildIfLoaded(chunkX, chunkZ);
    if (localX == 0) {
        rebuildIfLoaded(chunkX - size, chunkZ);
    }
    if (localX == size - 1) {
        rebuildIfLoaded(chunkX + size, chunkZ);
    }
    if (localZ == 0) {
        rebuildIfLoaded(chunkX, chunkZ - size);
    }
    if (localZ == size - 1) {
        rebuildIfLoaded(chunkX, chunkZ + size);
    }

    doneCurrent();


    e->accept();
    update();
}

void MyGL::focusInEvent(QFocusEvent *e) {
    OpenGLContext::focusInEvent(e);

    m_inputs.mouseX = 0.f;
    m_inputs.mouseY = 0.f;
    moveMouseToCenter();
}