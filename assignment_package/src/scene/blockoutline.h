#pragma once

#include "drawable.h"

// A reusable unit-cube wireframe, translated to the current target each frame.
class BlockOutline : public Drawable {
public:
    BlockOutline(OpenGLContext *context) : Drawable(context) {}
    void createVBOdata() override;
    GLenum drawMode() override { return GL_LINES; }
};
