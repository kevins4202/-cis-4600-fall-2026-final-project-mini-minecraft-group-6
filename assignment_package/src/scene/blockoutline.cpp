#include "blockoutline.h"
#include <array>

void BlockOutline::createVBOdata() {
    // Expand slightly beyond the block faces to prevent depth flickering.
    constexpr float lo = -0.002f;
    constexpr float hi = 1.002f;
    const std::array<glm::vec4, 8> positions{{
        {lo, lo, lo, 1}, {hi, lo, lo, 1}, {hi, hi, lo, 1}, {lo, hi, lo, 1},
        {lo, lo, hi, 1}, {hi, lo, hi, 1}, {hi, hi, hi, 1}, {lo, hi, hi, 1}
    }};
    const std::array<GLuint, 24> indices{{
        0, 1, 1, 2, 2, 3, 3, 0,
        4, 5, 5, 6, 6, 7, 7, 4,
        0, 4, 1, 5, 2, 6, 3, 7
    }};
    std::array<glm::vec4, 8> colors;
    colors.fill(glm::vec4(0.025f, 0.025f, 0.025f, 1.f));
    indexCounts[INDEX] = static_cast<int>(indices.size());
    generateBuffer(INDEX);
    bindBuffer(INDEX);
    mp_context->glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices.data(), GL_STATIC_DRAW);
    generateBuffer(POSITION);
    bindBuffer(POSITION);
    mp_context->glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions.data(), GL_STATIC_DRAW);
    generateBuffer(COLOR);
    bindBuffer(COLOR);
    mp_context->glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors.data(), GL_STATIC_DRAW);
}
