#include "ViewportTarget.h"

ViewportTarget::~ViewportTarget()
{
    Release();
}

void ViewportTarget::Release()
{
    if (framebuffer_) glDeleteFramebuffers(1, &framebuffer_);
    if (depth_) glDeleteTextures(1, &depth_);
    if (color_) glDeleteTextures(1, &color_);
    framebuffer_ = depth_ = color_ = 0;
    width_ = height_ = 0;
}

bool ViewportTarget::Resize(int width, int height)
{
    if (width <= 0 || height <= 0) return false;
    if (width == width_ && height == height_) return true;

    if (!framebuffer_) {
        glGenFramebuffers(1, &framebuffer_);
        glGenTextures(1, &color_);
        glGenTextures(1, &depth_);
    }
    Bind();
    const GLuint textures[] = {color_, depth_};
    for (GLuint texture : textures) {
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT,
                 GL_UNSIGNED_INT, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_, 0);
    glBindTexture(GL_TEXTURE_2D, color_);
    const bool hdr = format_ == Format::Hdr;
    glTexImage2D(GL_TEXTURE_2D, 0, hdr ? GL_RGBA16F : GL_RGBA8, width, height, 0, GL_RGBA,
                 hdr ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    const bool ready = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ready) {
        Release();
        return false;
    }
    width_ = width;
    height_ = height;
    return true;
}
