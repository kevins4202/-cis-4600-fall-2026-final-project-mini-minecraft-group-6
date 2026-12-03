#include "scene/daynightcycle.h"
#include "scene/quad.h"
#include "scene/chunk.h"
#include "scene/texture.h"
#include "shaderprogram.h"
#include <QApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QImage>
#include <QPainter>
#include <iostream>
#include <stdexcept>
#include <limits>

void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}
float brightness(const QImage &image) {
    double sum = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            sum += .2126 * c.redF() + .7152 * c.greenF() + .0722 * c.blueF();
        }
    return float(sum / (image.width() * image.height()));
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    DayNightCycle cycle;
    cycle.setPhase(0);
    cycle.advance(150);
    check(std::abs(cycle.phase() - .25) < 1e-9, "Clock uses seconds independent of frame rate");
    cycle.togglePaused();
    cycle.advance(100);
    check(cycle.phase() == .25, "Pause freezes world time");
    cycle.nextPhase();
    check(cycle.phase() == .5 && cycle.paused(), "Demo stepping works while paused");
    cycle.togglePaused();
    cycle.setPhase(.99);
    cycle.advance(12);
    check(std::abs(cycle.phase() - .01) < 1e-9, "Clock wraps at midnight");
    cycle.advance(-10);
    cycle.advance(std::numeric_limits<double>::infinity());
    check(std::abs(cycle.phase() - .01) < 1e-9, "Invalid deltas do not corrupt the clock");
    cycle.setPhase(-.25);
    check(cycle.phase() == .75, "Negative phase wraps consistently");
    DayNightState previous;
    cycle.setPhase(1.0 - 1e-6);
    previous = cycle.state();
    for (int i = 0; i <= 10000; ++i) {
        cycle.setPhase(i / 10000.0);
        const auto state = cycle.state();
        check(std::abs(glm::length(state.sunDirection) - 1.f) < 1e-5f, "Sun direction remains normalized");
        check(glm::length(state.zenithColor - previous.zenithColor) < .01f &&
              glm::length(state.horizonColor - previous.horizonColor) < .01f &&
              glm::length(state.sunColor - previous.sunColor) < .02f,
              "Lighting and sky palettes stay continuous across phase boundaries");
        if (state.sunDirection.y < 0.f)
            check(glm::length(state.sunColor) == 0.f, "Below-horizon sun cannot light terrain");
        previous = state;
    }

    QSurfaceFormat format;
    format.setVersion(3, 2);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QOpenGLContext context;
    context.setFormat(format);
    check(context.create(), "Create OpenGL context");
    QOffscreenSurface surface;
    surface.setFormat(context.format());
    surface.create();
    check(context.makeCurrent(&surface), "Make context current");
    OpenGLContext api(nullptr);
    api.initializeOpenGLFunctions();
    GLuint vao;
    api.glGenVertexArrays(1, &vao);
    api.glBindVertexArray(vao);
    ShaderProgram sky(&api), terrain(&api), post(&api);
    sky.create(":/glsl/passthrough.vert.glsl", ":/glsl/sky.frag.glsl");
    terrain.create(":/glsl/lambert.vert.glsl", ":/glsl/lambert.frag.glsl");
    terrain.initializeTerrainShader();
    post.create(":/glsl/passthrough.vert.glsl", ":/glsl/postprocess.frag.glsl");
    for (ShaderProgram *shader : {&sky, &terrain, &post}) {
        GLint linked;
        api.glGetProgramiv(shader->prog, GL_LINK_STATUS, &linked);
        check(linked == GL_TRUE, "Sky, terrain and liquid shaders compile and link");
    }
    Quad quad(&api);
    quad.createVBOdata();
    Texture atlas(&api);
    atlas.create(":/textures/minecraft_textures_all.png");
    Chunk chunk(&api, 0, 0);
    for (unsigned x = 0; x < 16; ++x)
        for (unsigned z = 0; z < 16; ++z) {
            const unsigned h = 3 + unsigned((x / 5 + z / 6) % 3);
            for (unsigned y = 0; y < h; ++y) chunk.setLocalBlockAt(x, y, z, DIRT);
            chunk.setLocalBlockAt(x, h, z, GRASS);
        }
    chunk.createVBOdata();
    const int w = 640, h = 360;
    QOpenGLFramebufferObject scene(w, h, QOpenGLFramebufferObject::CombinedDepthStencil);
    QOpenGLFramebufferObject output(w, h);
    check(scene.isValid() && output.isValid(), "Create scene and post-process targets");
    const glm::vec3 eye(-12, 12, -6);
    const glm::mat4 projection = glm::perspective(glm::radians(65.f), float(w)/h, .1f, 1000.f);
    glm::vec3 currentEye = eye;
    const glm::mat4 vp = projection * glm::lookAt(eye, glm::vec3(8, 7, 8), glm::vec3(0,1,0));
    auto render = [&](double phase, bool drawTerrain, const glm::mat4 &viewProjection) {
        cycle.setPhase(phase);
        const auto state = cycle.state();
        scene.bind();
        api.glViewport(0, 0, w, h);
        api.glDepthMask(GL_TRUE);
        api.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        api.glDisable(GL_DEPTH_TEST);
        api.glDepthMask(GL_FALSE);
        sky.setUnifMat4("u_InvViewProj", glm::inverse(viewProjection));
        sky.setUnifVec3("u_Eye", currentEye);
        sky.setUnifVec3("u_SunDirection", state.sunDirection);
        sky.setUnifVec3("u_ZenithColor", state.zenithColor);
        sky.setUnifVec3("u_HorizonColor", state.horizonColor);
        sky.setUnifFloat("u_Daylight", state.daylight);
        sky.setUnifFloat("u_Twilight", state.twilight);
        sky.draw(quad);
        api.glDepthMask(GL_TRUE);
        api.glEnable(GL_DEPTH_TEST);
        if (drawTerrain) {
            terrain.setUnifMat4("u_Model", glm::mat4(1));
            terrain.setUnifMat4("u_ModelInvTr", glm::mat4(1));
            terrain.setUnifMat4("u_ViewProj", viewProjection);
            terrain.setUnifVec3("u_SunDirection", state.sunDirection);
            terrain.setUnifVec3("u_SunColor", state.sunColor);
            terrain.setUnifVec3("u_AmbientColor", state.ambientColor);
            terrain.setTerrainTextureUnit(0);
            terrain.setTerrainTime(0);
            atlas.bind(0);
            terrain.drawChunkPass(chunk, false);
        }
        check(api.glGetError() == GL_NO_ERROR, "Sky and terrain render without errors");
        return scene.toImage();
    };
    const std::array<double, 4> phases{{0, .25, .5, .75}};
    const char *names[] = {"Sunrise", "Noon", "Sunset", "Midnight"};
    QImage sheet(w*2, (h+28)*2, QImage::Format_RGB32);
    sheet.fill(Qt::black);
    QPainter painter(&sheet);
    painter.setPen(Qt::white);
    std::array<QImage, 4> snapshots;
    for (int i = 0; i < 4; ++i) {
        snapshots[i] = render(phases[i], true, vp);
        const int x = (i%2)*w, y = (i/2)*(h+28);
        painter.drawImage(x, y+28, snapshots[i]);
        painter.drawText(QRect(x+12,y,w-24,28), Qt::AlignVCenter, names[i]);
    }
    painter.end();
    sheet.save("/tmp/mini-minecraft-day-night-phases.png");
    check(brightness(snapshots[1]) > brightness(snapshots[3]) * 2,
          "Noon is clearly brighter than night");
    check(brightness(snapshots[3]) > .015f, "Night stays visible");
    const QImage skyOnly = render(.25, false, vp);
    check(skyOnly != snapshots[1], "Terrain renders in front of sky without being depth-occluded");
    const glm::mat4 east = projection * glm::lookAt(eye, eye + glm::vec3(1,0,.35f), glm::vec3(0,1,0));
    const glm::mat4 west = projection * glm::lookAt(eye, eye - glm::vec3(1,0,.35f), glm::vec3(0,1,0));
    const QColor dawnEast = render(0, false, east).pixelColor(w/2,h/2);
    const QColor dawnWest = render(0, false, west).pixelColor(w/2,h/2);
    check(dawnEast.redF() > dawnWest.redF() + .2, "Dawn glow is localized toward the sun");
    const glm::mat4 upward = projection * glm::lookAt(eye, eye + glm::vec3(0,1,0), glm::vec3(0,0,1));
    const QColor moon = render(.75, false, upward).pixelColor(w/2,h/2);
    check(moon.redF() > .5 && moon.blueF() > .7, "Moon is visible opposite the below-horizon sun");
    const QImage beforeMove = render(.08, false, vp);
    currentEye += glm::vec3(1000, 150, 900);
    const glm::mat4 shifted = projection * glm::lookAt(currentEye,
        currentEye + glm::vec3(8,7,8) - eye, glm::vec3(0,1,0));
    check(std::abs(brightness(beforeMove) - brightness(render(.08, false, shifted))) < .002f,
          "Sky stays at infinity when camera position changes");
    currentEye = eye;
    render(.25, true, vp);
    std::array<QImage, 3> overlays;
    for (int effect = 0; effect < 3; ++effect) {
        output.bind();
        api.glDisable(GL_DEPTH_TEST);
        api.glActiveTexture(GL_TEXTURE0);
        api.glBindTexture(GL_TEXTURE_2D, scene.texture());
        post.setUnifInt("u_Texture",0);
        post.setUnifInt("u_Effect",effect);
        post.setUnifFloat("u_Time",1.f);
        post.draw(quad);
        overlays[effect] = output.toImage();
    }
    check(overlays[0] != overlays[1] && overlays[1] != overlays[2], "Water and lava post-processing still affect sky and terrain");
    check(api.glGetError() == GL_NO_ERROR, "Post-process pass has no graphics errors");
    std::cout << "Day/night clock, palette continuity, sky, terrain, and liquid rendering checks passed\n";
}
