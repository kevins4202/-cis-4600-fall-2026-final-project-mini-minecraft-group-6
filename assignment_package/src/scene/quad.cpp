#include "quad.h"
#include <vector>

Quad::Quad(OpenGLContext *context) : Drawable(context) {}

void Quad::createVBOdata() {
    std::vector<glm::vec4> positions{glm::vec4(-1.f, -1.f, 0.999f, 1.f),
                                     glm::vec4( 1.f, -1.f, 0.999f, 1.f),
                                     glm::vec4( 1.f,  1.f, 0.999f, 1.f),
                                     glm::vec4(-1.f,  1.f, 0.999f, 1.f)};
    std::vector<GLuint> indices{0, 1, 2, 0, 2, 3};

    indexCounts[INDEX] = static_cast<int>(indices.size());

    generateBuffer(INDEX);
    bindBuffer(INDEX);
    mp_context->glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLuint),
                             indices.data(), GL_STATIC_DRAW);

    generateBuffer(POSITION);
    bindBuffer(POSITION);
    mp_context->glBufferData(GL_ARRAY_BUFFER, positions.size() * sizeof(glm::vec4),
                             positions.data(), GL_STATIC_DRAW);
}
