#include "GBuffer.h"

GBuffer::~GBuffer()
{
    Release();
}

void GBuffer::Release()
{
    if (surfaces_) glDeleteFramebuffers(1, &surfaces_);
    if (light_) glDeleteFramebuffers(1, &light_);
    if (occlusion_) glDeleteFramebuffers(1, &occlusion_);
    if (textures_[0]) glDeleteTextures(Count+1, textures_);
    surfaces_ = light_ = occlusion_ = hdrColor_ = depth_ = 0;
    for (auto& texture : textures_) texture = 0;
    width_ = height_ = 0;
}

bool GBuffer::Resize(int width, int height, GLuint hdrColor, GLuint depth)
{
    if (width == width_ && height == height_ && hdrColor == hdrColor_ && depth == depth_) return true;
    if (!surfaces_) {
        glGenFramebuffers(1, &surfaces_);
        glGenFramebuffers(1, &light_);
        glGenFramebuffers(1, &occlusion_);
        glGenTextures(Count+1, textures_);
    }
    // Four bytes per pixel each, and one for the occlusion. sRGB keeps dark colors.
    // Reflections need fine steps, so normals get 16 bits, and roughness 10 instead of 8.
    const struct { GLint internal; GLenum format, type; } formats[Count+1] = {
        {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE},
        {GL_RG16, GL_RG, GL_UNSIGNED_SHORT},
        {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV},
        {GL_R8, GL_RED, GL_UNSIGNED_BYTE},
    };
    BindSurfaces();
    GLenum buffers[Count];
    for (int i = 0; i <= Count; ++i) {
        glBindTexture(GL_TEXTURE_2D, textures_[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, formats[i].internal, width, height, 0,
                     formats[i].format, formats[i].type, nullptr);
        if (i == Count) break;
        buffers[i] = GL_COLOR_ATTACHMENT0 + i;
        glFramebufferTexture2D(GL_FRAMEBUFFER, buffers[i], GL_TEXTURE_2D, textures_[i], 0);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    glDrawBuffers(Count, buffers);
    bool ready = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    BindLight();
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrColor, 0);
    ready = ready && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    BindOcclusion();
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Occlusion(), 0);
    ready = ready && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ready) {
        Release();
        return false;
    }
    width_ = width;
    height_ = height;
    hdrColor_ = hdrColor;
    depth_ = depth;
    return true;
}

void GBuffer::BindTextures(int firstUnit) const
{
    for (int i = 0; i <= Count; ++i) {
        glActiveTexture(GL_TEXTURE0 + firstUnit + i);
        glBindTexture(GL_TEXTURE_2D, i < Count ? textures_[i] : depth_);
    }
    glActiveTexture(GL_TEXTURE0);
}
