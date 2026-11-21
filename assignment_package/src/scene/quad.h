#pragma once
#include "drawable.h"

// Rectangle covering the whole screen in normalized device coordinates,
// used to draw the post-process pass
class Quad : public Drawable {
public:
    Quad(OpenGLContext *context);
    void createVBOdata() override;
};
