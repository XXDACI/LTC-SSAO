#include "ShadowMaps.h"

ShadowMaps::~ShadowMaps()
{
    Release();
    if (views_) glDeleteBuffers(1, &views_);
    if (reader_) glDeleteSamplers(1, &reader_);
}

void ShadowMaps::Release()
{
    if (framebuffer_) glDeleteFramebuffers(1, &framebuffer_);
    if (depth_) glDeleteTextures(1, &depth_);
    framebuffer_ = depth_ = 0;
    size_ = layers_ = 0;
}

bool ShadowMaps::Resize(int size, int layers)
{
    if (size == size_ && layers == layers_) return true;
    Release();
    glGenFramebuffers(1, &framebuffer_);
    glGenTextures(1, &depth_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depth_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F, size, size, layers, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    // Hardware depth comparison. Linear filtering blends four comparisons.
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    if (!reader_) {
        glGenSamplers(1, &reader_);
        glSamplerParameteri(reader_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glSamplerParameteri(reader_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glSamplerParameteri(reader_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(reader_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(reader_, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depth_, 0, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        Release();
        return false;
    }
    size_ = size;
    layers_ = layers;
    return true;
}

void ShadowMaps::Begin(int layer) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, depth_, 0, layer);
    glViewport(0, 0, size_, size_);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void ShadowMaps::Upload(const void* data, GLsizeiptr bytes)
{
    if (!views_) glGenBuffers(1, &views_);
    glBindBuffer(GL_UNIFORM_BUFFER, views_);
    glBufferData(GL_UNIFORM_BUFFER, bytes, data, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void ShadowMaps::BindTexture(int compareUnit, int depthUnit) const
{
    glActiveTexture(GL_TEXTURE0 + compareUnit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depth_);
    glActiveTexture(GL_TEXTURE0 + depthUnit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, depth_);
    glBindSampler(depthUnit, reader_);
    glActiveTexture(GL_TEXTURE0);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, views_);
}
