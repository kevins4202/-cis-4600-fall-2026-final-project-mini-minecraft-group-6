#include "texture.h"
#include <QImage>
#include <QString>
#include <stdexcept>
#include <string>

Texture::Texture(OpenGLContext *context) : glContext(context) {}
Texture::~Texture() { destroy(); }

void Texture::create(const char *texturePath) {
    if (!texturePath) {
        throw std::invalid_argument("Texture::create needs an atlas path");
    }
    QImage image(QString::fromUtf8(texturePath));
    if (image.isNull()) {
        throw std::runtime_error(std::string("Could not load texture: ") + texturePath);
    }
    if (image.width() % 16 != 0 || image.height() % 16 != 0) {
        throw std::runtime_error("Atlas dimensions must be divisible by 16");
    }

    image = image.convertToFormat(QImage::Format_RGBA8888).mirrored(false, true);

    destroy();
    glContext->glGenTextures(1, &m_textureHandle);
    bind(0);
    glContext->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glContext->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glContext->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glContext->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    GLint previousAlignment = 4;
    glContext->glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
    glContext->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glContext->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
                            image.width(), image.height(), 0,
                            GL_RGBA, GL_UNSIGNED_BYTE, image.constBits());
    glContext->glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
}

void Texture::bind(int texSlot) const {
    glContext->glActiveTexture(GL_TEXTURE0 + texSlot);
    glContext->glBindTexture(GL_TEXTURE_2D, m_textureHandle);
}

GLuint Texture::getHandle() const { return m_textureHandle; }

void Texture::destroy() {
    if (m_textureHandle != 0) {
        glContext->glDeleteTextures(1, &m_textureHandle);
        m_textureHandle = 0;
    }
}