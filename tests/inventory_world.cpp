// This target uses -fno-access-control to exercise actual handlers and inspect
// world/count state without adding test-only accessors to the game API.
#include "mygl.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QImage>
#include <iostream>
#include <stdexcept>

void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QSurfaceFormat format;
    format.setVersion(3, 2);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QOpenGLContext context;
    context.setFormat(format);
    check(context.create(), "OpenGL context creation");
    QOffscreenSurface surface;
    surface.setFormat(context.format());
    surface.create();
    check(context.makeCurrent(&surface), "Make OpenGL context current");
    MyGL game;
    game.m_timer.stop();
    game.initializeOpenGLFunctions();
    game.vao = 0;
    game.m_inventory = Inventory(0);
    game.m_terrain.instantiateChunkAt(80, 64);
    game.m_terrain.instantiateChunkAt(80, 80);
    auto set = [&](int z, BlockType type) { game.m_terrain.setGlobalBlockAt(80, 151, z, type); };
    auto get = [&](int z) { return game.m_terrain.getGlobalBlockAt(80, 151, z); };
    auto click = [&](Qt::MouseButton button) {
        QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10),
                          button, button, Qt::NoModifier);
        game.mousePressEvent(&event);
    };
    auto key = [&](int code, QEvent::Type type = QEvent::KeyPress) {
        QKeyEvent event(type, code, Qt::NoModifier);
        QApplication::sendEvent(&game, &event);
    };
    game.m_dayNight.setPhase(.08);
    key(Qt::Key_N);
    check(game.m_dayNight.phase() == .25, "N jumps to the next major daylight phase");
    key(Qt::Key_P);
    game.m_dayClock.start();
    game.tick();
    check(game.m_dayNight.paused() && game.m_dayNight.phase() == .25,
          "P pauses the clock in the actual game tick");
    key(Qt::Key_N);
    check(game.m_dayNight.phase() == .5, "Phase stepping works while time is paused");
    game.setInventoryOpen(true);
    key(Qt::Key_N);
    key(Qt::Key_P);
    check(game.m_dayNight.phase() == .5 && game.m_dayNight.paused(),
          "Inventory captures demo keys like other gameplay controls");
    game.setInventoryOpen(false);
    key(Qt::Key_P);
    check(!game.m_dayNight.paused(), "P resumes the day/night clock");
    // Camera starts at (80.5,151.5,80.5), looking toward -Z.
    set(78, STONE);
    click(Qt::RightButton);
    check(get(79) == EMPTY, "Empty inventory must not alter world");
    click(Qt::LeftButton);
    check(get(78) == EMPTY && game.m_inventory.count(STONE) == 1,
          "Breaking adds exactly one block of its original type");
    set(78, STONE);
    check(game.m_inventory.select(STONE), "Collected stone can be selected");
    click(Qt::RightButton);
    check(get(79) == STONE && game.m_inventory.count(STONE) == 0,
          "Successful placement writes selected type and consumes one");
    set(79, EMPTY);
    game.m_inventory.collect(ICE);
    game.m_inventory.select(ICE);
    click(Qt::RightButton);
    check(get(79) == ICE && game.m_inventory.count(ICE) == 0,
          "Selected type replaces hard-coded stone placement");
    game.m_inventory.collect(ICE);
    set(79, EMPTY);
    set(78, EMPTY);
    click(Qt::RightButton);
    check(game.m_inventory.count(ICE) == 1, "Missed ray must preserve inventory");
    set(79, STONE); // Placement at Z=80 would overlap the player.
    click(Qt::RightButton);
    check(get(80) == EMPTY && game.m_inventory.count(ICE) == 1,
          "Player overlap must preserve both inventory and world");
    set(79, BEDROCK);
    click(Qt::LeftButton);
    check(get(79) == BEDROCK && game.m_inventory.count(BEDROCK) == 0,
          "Bedrock remains unbreakable and uncollectable");
    set(79, STONE);
    key(Qt::Key_W);
    game.m_inputs.mouseX = 30;
    const bool flight = game.m_inputs.flightMode;
    key(Qt::Key_I);
    check(game.m_inventoryWidget->isOpen() && !game.m_inputs.wPressed && game.m_inputs.mouseX == 0,
          "Inventory opening clears movement and mouse deltas");
    key(Qt::Key_W);
    check(!game.m_inputs.wPressed, "Inventory blocks gameplay keys");
    click(Qt::LeftButton);
    check(get(79) == STONE, "Inventory blocks world editing");
    const glm::vec3 before = game.m_player.mcr_position;
    game.tick();
    check(game.m_player.mcr_position == before, "Inventory pauses player motion");
    key(Qt::Key_Escape);
    key(Qt::Key_Escape, QEvent::KeyRelease);
    check(!game.m_inventoryWidget->isOpen() && game.m_inputs.flightMode == flight,
          "Escape closes menu and preserves flight mode");
    key(Qt::Key_W);
    check(game.m_inputs.wPressed, "Movement works after closing inventory");
    key(Qt::Key_W, QEvent::KeyRelease);
    key(Qt::Key_I);
    key(Qt::Key_I);
    check(!game.m_inventoryWidget->isOpen(), "I toggles menu both ways");
    for (int i = 0; i < Inventory::SLOT_COUNT; ++i) {
        key(Qt::Key_1 + i);
        check(game.m_inventory.selectedSlot() == i, "Number keys directly select slots");
        check(!game.m_inventoryWidget->isOpen(), "Quick selection keeps inventory closed");
    }
    click(Qt::RightButton);
    check(get(80) == EMPTY && game.m_inventory.count(ICE) == 1,
          "Selecting an empty slot cannot place a block");
    auto wheel = [&](int y) {
        QWheelEvent event(QPointF(10, 10), QPointF(10, 10), QPoint(), QPoint(0, y),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&game, &event);
    };
    wheel(-120);
    check(game.m_inventory.selectedSlot() == 0, "Wheel wraps forward across hotbar");
    wheel(120);
    check(game.m_inventory.selectedSlot() == 8, "Wheel wraps backward across hotbar");
    key(Qt::Key_1);
    wheel(-60);
    check(game.m_inventory.selectedSlot() == 0, "Small deltas accumulate without jumping");
    wheel(-60);
    check(game.m_inventory.selectedSlot() == 1, "Accumulated deltas select next slot");
    wheel(-240);
    check(game.m_inventory.selectedSlot() == 3, "Multiple notches traverse multiple slots");
    check(!game.m_inventoryWidget->isOpen(), "Scrolling keeps gameplay active");
    check(game.m_inventory.moveStack(0, 9), "Move remaining ice into storage");
    key(Qt::Key_1);
    set(79, EMPTY);
    set(78, STONE);
    click(Qt::RightButton);
    check(get(79) == EMPTY && game.m_inventory.count(ICE) == 1,
          "Items stored outside hotbar cannot be placed from an empty selection");
    check(game.m_inventory.moveStack(9, 8), "Move stored ice to hotbar");
    key(Qt::Key_9);
    click(Qt::RightButton);
    check(get(79) == ICE && game.m_inventory.count(ICE) == 0,
          "Moved hotbar stack supplies the actual placed block");
    game.m_inventory = Inventory(0);
    set(78, STONE);
    for (BlockType type : {SAND, SANDSTONE, CACTUS}) {
        check(game.m_inventory.count(type) == 0, "Biome block is not already in inventory");
        set(79, type);
        click(Qt::LeftButton);
        check(get(79) == EMPTY && game.m_inventory.count(type) == 1,
              "Breaking a new biome block collects its exact type");
        check(game.m_inventory.select(type), "Collected biome block can be selected");
        click(Qt::RightButton);
        check(get(79) == type && game.m_inventory.count(type) == 0,
              "Collected biome block can be placed from inventory");
        click(Qt::LeftButton);
    }
    game.m_inventory = Inventory(0);
    for (int i = 0; i < Inventory::TOTAL_SLOTS * Inventory::STACK_LIMIT; ++i)
        game.m_inventory.collect(STONE);
    set(79, SANDSTONE);
    game.m_terrain.setGlobalBlockAt(80, 152, 79, REDSTONE_TORCH);
    click(Qt::LeftButton);
    check(get(79) == EMPTY && game.m_terrain.getGlobalBlockAt(80, 152, 79) == EMPTY,
          "Full inventory does not prevent breaking a support or removing attached components");
    check(game.m_inventory.count(STONE) == Inventory::TOTAL_SLOTS * Inventory::STACK_LIMIT &&
          game.m_inventory.count(SANDSTONE) == 0 && game.m_inventory.count(REDSTONE_TORCH) == 0,
          "Overflow is not stored and existing inventory stays intact");
    set(79, STONE);
    click(Qt::LeftButton);
    check(get(79) == EMPTY, "Full matching stacks do not prevent block breaking");
    set(79, BEDROCK);
    click(Qt::LeftButton);
    check(get(79) == BEDROCK, "Bedrock remains unbreakable even with full inventory");
    RayHit outlineHit;
    set(79, EMPTY);
    set(78, STONE);
    check(game.targetBlockForOutline(outlineHit) && outlineHit.block == glm::ivec3(80, 151, 78),
          "Outline targets the same nearest block as interaction");
    game.setInventoryOpen(true);
    check(!game.targetBlockForOutline(outlineHit), "Inventory hides the outline");
    game.setInventoryOpen(false);
    set(78, EMPTY);
    set(77, STONE);
    check(game.targetBlockForOutline(outlineHit), "Block inside three-block reach is outlined");
    set(77, EMPTY);
    set(76, STONE);
    check(!game.targetBlockForOutline(outlineHit), "Block beyond reach is not outlined");
    set(76, EMPTY);
    check(!game.targetBlockForOutline(outlineHit), "Empty view has no outline");
    game.m_player.moveAlongVector(glm::vec3(1000, 0, 0));
    check(!game.targetBlockForOutline(outlineHit), "Unloaded chunks are never outlined");
    game.m_player.moveAlongVector(glm::vec3(-1000, 0, 0));
    set(78, STONE);
    set(79, WATER);
    check(game.targetBlockForOutline(outlineHit) && outlineHit.block.z == 78,
          "Outline skips liquids like the interaction ray");
    set(79, BEDROCK);
    check(game.targetBlockForOutline(outlineHit) && outlineHit.block.z == 79,
          "Nearest solid bedrock can be targeted even though unbreakable");
    set(79, EMPTY);

    // Read back actual rendered pixels to verify visibility and depth occlusion.
    game.glGenVertexArrays(1, &game.vao);
    game.glBindVertexArray(game.vao);
    game.m_blockOutline.createVBOdata();
    game.m_progFlat.create(":/glsl/flat.vert.glsl", ":/glsl/flat.frag.glsl");
    game.m_progFlat.setUnifMat4("u_ViewProj", game.m_player.mcr_camera.getViewProj());
    QOpenGLFramebufferObject target(128, 128, QOpenGLFramebufferObject::CombinedDepthStencil);
    check(target.isValid(), "Outline framebuffer creation");
    auto outlinePixels = [&](double depth) {
        target.bind();
        game.glViewport(0, 0, 128, 128);
        game.glClearColor(0.8f, 0.9f, 1.f, 1.f);
        game.glDepthMask(GL_TRUE);
        game.glClearDepthf(depth);
        game.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        game.glEnable(GL_DEPTH_TEST);
        game.glDepthFunc(GL_LEQUAL);
        game.renderBlockOutline();
        check(game.glGetError() == GL_NO_ERROR, "Outline renders without OpenGL errors");
        GLboolean depthWrites;
        game.glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrites);
        check(depthWrites == GL_TRUE, "Outline restores depth writing");
        const QImage image = target.toImage();
        int darkPixels = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = image.pixelColor(x, y);
                if (color.red() < 20 && color.green() < 20 && color.blue() < 20) ++darkPixels;
            }
        return darkPixels;
    };
    check(outlinePixels(1.0) > 50, "Target outline is visible in rendered framebuffer");
    target.toImage().save("/tmp/mini-minecraft-block-outline.png");
    check(outlinePixels(0.0) == 0, "Closer depth occludes outline instead of drawing through terrain");
    game.setInventoryOpen(true);
    check(outlinePixels(1.0) == 0, "Open inventory suppresses rendered outline");
    game.setInventoryOpen(false);
    set(78, EMPTY);
    check(outlinePixels(1.0) == 0, "No hit produces no rendered outline");
    game.glClearDepthf(1.0);
    std::cout << "Inventory, target outline, and rendered depth checks passed\n";
}
