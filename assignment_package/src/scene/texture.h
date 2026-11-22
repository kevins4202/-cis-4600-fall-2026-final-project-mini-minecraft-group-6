#pragma once
#include "openglcontext.h"

class Texture {
    OpenGLContext *glContext;
    GLuint m_textureHandle = 0;

public:
    explicit Texture(OpenGLContext *context);
    ~Texture();
    Texture(const Texture &) = delete;
    Texture &operator=(const Texture &) = delete;

    void create(const char *texturePath);
    void bind(int texSlot = 0) const;
    GLuint getHandle() const;
    void destroy();
};