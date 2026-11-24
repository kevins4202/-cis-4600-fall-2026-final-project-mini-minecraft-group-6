#include "openglcontext.h"
#include "shaderprogram.h"
#include "scene/chunk.h"
#include "scene/texture.h"
#include "scene/terrain.h"
#include <chrono>
#include <thread>
#include <QApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    OpenGLContext api(nullptr);
    QSurfaceFormat format;
    format.setVersion(3, 2);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QOpenGLContext context;
    context.setFormat(format);
    if (!context.create()) return 2;
    QOffscreenSurface surface;
    surface.setFormat(context.format());
    surface.create();
    if (!context.makeCurrent(&surface)) return 2;
    api.initializeOpenGLFunctions();
    auto check = [&api](const char *stage) {
        GLenum error = api.glGetError();
        if (error != GL_NO_ERROR) throw std::runtime_error(std::string(stage) + ": OpenGL error " + std::to_string(error));
    };
    try {
        if (argc > 1) {
            ShaderProgram obsolete(&api);
            obsolete.create(":/glsl/instanced.vert.glsl", ":/glsl/lambert.frag.glsl");
            obsolete.useMe();
            const GLenum error = api.glGetError();
            if (error == GL_NO_ERROR) throw std::runtime_error("obsolete shader unexpectedly linked");
            std::cout << "reproduced obsolete shader error: " << error << '\n';
            return 0;
        }
        GLuint vao;
        api.glGenVertexArrays(1, &vao);
        api.glBindVertexArray(vao);
        QOpenGLFramebufferObject target(64, 64);
        target.bind();
        ShaderProgram shader(&api);
        shader.create(":/glsl/lambert.vert.glsl", ":/glsl/lambert.frag.glsl");
        shader.initializeTerrainShader();
        shader.setUnifMat4("u_Model", glm::mat4(1.f));
        shader.setUnifMat4("u_ModelInvTr", glm::mat4(1.f));
        shader.setUnifMat4("u_ViewProj", glm::mat4(1.f));
        Texture atlas(&api);
        atlas.create(":/textures/minecraft_textures_all.png");
        shader.setTerrainTextureUnit(0);
        shader.setTerrainTime(1.f);
        check("shader and texture initialization");
        Chunk chunk(&api, 0, 0);
        chunk.setLocalBlockAt(0, 0, 0, STONE);
        for (int i = 0; i < 100; ++i) {
            chunk.setLocalBlockAt(1, 0, 0, i % 3 == 0 ? EMPTY : (i % 3 == 1 ? WATER : LAVA));
            chunk.createVBOdata();
            check("block edit upload");
            shader.drawChunkPass(chunk, false);
            shader.drawChunkPass(chunk, true);
            check("block edit draw");
        }
        {
            Terrain streamed(&api);
            const glm::vec3 boundary(127.5f, 150.f, 80.5f);
            const auto start = std::chrono::steady_clock::now();
            while (!streamed.hasChunkAt(128, 80) ||
                   streamed.getChunkAt(128, 80)->opaqueIndexCount() <= 0) {
                streamed.expandTerrain(boundary);
                check("streaming at a chunk boundary");
                if (std::chrono::steady_clock::now() - start > std::chrono::seconds(10)) {
                    throw std::runtime_error("adjacent chunk did not become renderable");
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            std::cout << "adjacent chunk renderable in "
                      << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
                      << " seconds\n";
        }
        ShaderProgram overlay(&api);
        overlay.create(":/glsl/passthrough.vert.glsl", ":/glsl/postprocess.frag.glsl");
        overlay.useMe();
        check("postprocess link");
        std::cout << "passed: terrain shaders, atlas upload, 100 block edit uploads/draws, and overlay shader\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
